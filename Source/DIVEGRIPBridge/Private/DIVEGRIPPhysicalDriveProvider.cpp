// Copyright (c) 2026. All Rights Reserved.

#include "DIVEGRIPPhysicalDriveProvider.h"

#if DIVE_GRIP_BRIDGE_WITH_GRIP

#include "Components/PrimitiveComponent.h"
#include "DIVEInspectableComponent.h"
#include "DIVEActionExecutor.h"
#include "DIVEWorldRegistrySubsystem.h"
#include "DIVELog.h"
#include "DIVEMonitorSession.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "DIVEPlayerComponent.h"
#include "GRIPLog.h"
#include "Hand/GRIPDriveLease.h"
#include "Hand/GRIPHandComponent.h"
#include "Hand/GRIPRigComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Physics/GRIPGrabResult.h"
#include "Utils/GRIPComponentResolve.h"
#include "Utils/GRIPGrabDiagnostics.h"

namespace
{
// Above a slot's own aim so the cursor hold is the only transform written while grabbing.
constexpr int32 DiveAimSuppressPriority = 100;
struct FProxyVisibilityLease
{
	bool bAuthoredVisible = false;
	TSet<TWeakObjectPtr<UObject>> Owners;
};
TMap<TWeakObjectPtr<UGRIPHandComponent>, FProxyVisibilityLease> ProxyVisibilityLeases;
void ReleaseProxyVisibility(TWeakObjectPtr<UGRIPHandComponent> Key, UObject *Owner, bool Refresh)
{
	auto *Hand = Key.Get();
	auto *Lease = ProxyVisibilityLeases.Find(Key);
	if (!Lease)
		return;
	Lease->Owners.Remove(Owner);
	for (auto It = Lease->Owners.CreateIterator(); It; ++It)
		if (!It->IsValid())
			It.RemoveCurrent();
	const bool Visible = Lease->Owners.IsEmpty() ? Lease->bAuthoredVisible : false;
	if (Lease->Owners.IsEmpty())
		ProxyVisibilityLeases.Remove(Key);
	if (IsValid(Hand) && Hand->bShowHandProxyVisuals != Visible)
	{
		Hand->bShowHandProxyVisuals = Visible;
		if (Refresh)
			Hand->RefreshHandProxyVisuals();
	}
}

} // namespace

struct FDIVEGRIPProviderState
{
	TWeakObjectPtr<UGRIPRigComponent> CachedRigComponent;
	TWeakObjectPtr<UGRIPHandComponent> DriveHand;
	TWeakObjectPtr<UPrimitiveComponent> DriveTarget;
	TWeakObjectPtr<UDIVEActionExecutor> Executor;
	FDIVEActionHostHandle Host;
	FDIVEExecutionHandle Reservation;
	uint64 GrabGeneration = 0;
	bool bEnding = false;
	bool bAwaitingPhysicalRelease = false;
	FDIVEInteractionUpdate HostFrame;
	bool bHasHostFrame = false;
	FGuid RotateInputToken;
	TWeakObjectPtr<UGRIPRigComponent> TickRig;
	TWeakObjectPtr<UGRIPHandComponent> TickHand;
	TSet<TWeakObjectPtr<UGRIPHandComponent>> HiddenHandProxies;
};

UDIVEGRIPPhysicalDriveProvider::UDIVEGRIPPhysicalDriveProvider() : BackendState(new FDIVEGRIPProviderState)
{
}

void FDIVEGRIPProviderStateDeleter::operator()(FDIVEGRIPProviderState *State) const
{
	delete State;
}

UDIVEGRIPPhysicalDriveProvider::~UDIVEGRIPPhysicalDriveProvider() = default;

EDIVEActionReason UDIVEGRIPPhysicalDriveProvider::ValidateSetup(AActor *Owner, FString &Error) const
{
	if (Owner != GetPawnOwner())
	{
		Error = TEXT("Provider.Owner: different Pawn");
		return EDIVEActionReason::InvalidHost;
	}
	const auto *Rig = Cast<UGRIPRigComponent>(GripRigComponent.GetComponent(Owner));
	if (!Rig || Rig->GetOwner() != Owner)
	{
		Error = TEXT("Provider.GripRigComponent: explicit Rig on this Pawn required");
		return EDIVEActionReason::InvalidHost;
	}
	if (GripRigSlotId.IsNone())
	{
		Error = TEXT("Provider.GripRigSlotId: explicit slot required");
		return EDIVEActionReason::InvalidRequest;
	}
	return EDIVEActionReason::None;
}
bool UDIVEGRIPPhysicalDriveProvider::HasPhysicalBackend() const
{
	return true;
}
void UDIVEGRIPPhysicalDriveProvider::ApplyDriveFrame(const FDIVEInteractionUpdate &Frame)
{
	BackendState->HostFrame = Frame;
	BackendState->bHasHostFrame = true;
}
void UDIVEGRIPPhysicalDriveProvider::InitializeOnPawn(AActor * /*Owner*/)
{
	EnsureDiveHand();
	ConfigureHandDriveTickOrder();
	BindDiveSessionDelegates();

	if (const UDIVEMonitorSession *Subsystem = ResolveDiveSessionSubsystem())
	{
		bDiveSessionActive = Subsystem->IsSessionActive();
		if (bDiveSessionActive)
		{
			SyncGripHandProxyVisibilityToDiveSession();
		}
	}
}

void UDIVEGRIPPhysicalDriveProvider::TickDrive(float /*DeltaTime*/)
{
	if (bDiveSessionActive && bHideGripHandProxiesDuringDiveSession)
	{
		SyncGripHandProxyVisibilityToDiveSession();
	}

	if (BackendState->bAwaitingPhysicalRelease)
	{
		auto *Hand = BackendState->DriveHand.Get();
		if (!Hand || !Hand->IsGrabbing() || Hand->GetGrabbedPrimitive() != BackendState->DriveTarget.Get())
		{
			BackendState->bAwaitingPhysicalRelease = false;
			EndPawnPhysicalDrive_Implementation(false);
		}
		return;
	}
	if (!bDriving)
		return;

	UGRIPHandComponent *Hand = BackendState->DriveHand.Get();
	if (!IsLocallyControlledOwner() || !Hand || !Hand->IsGrabbing() ||
	    Hand->GetGrabbedPrimitive() != BackendState->DriveTarget.Get() || !BackendState->DriveTarget.IsValid() ||
	    !BackendState->DriveTarget->IsSimulatingPhysics())
	{
		EndPawnPhysicalDrive_Implementation(false);
		return;
	}

	ApplyHandWorldTransform(Hand->GetHandWorldTransform());
	if (!bDriving)
		return;

	if (Hand->IsManualRotateActive())
	{
		bSawManualRotate = true;
		if (bManualRotateMouseCaptureActive)
		{
			ApplyManualRotationFromMouse();
		}
		return;
	}

	if (bSawManualRotate)
	{
		bSawManualRotate = false;
		bRestoreHoldCursor = bHasLastHoldScreen;
	}

	UpdateHandTargetFromCursor();
}

void UDIVEGRIPPhysicalDriveProvider::ClearHandDriveTickOrder()
{
	if (auto *Player = ResolveDivePlayer())
	{
		if (auto *Hand = BackendState->TickHand.Get())
			Hand->PrimaryComponentTick.RemovePrerequisite(Player, Player->PrimaryComponentTick);
		if (auto *Rig = BackendState->TickRig.Get())
			Player->PrimaryComponentTick.RemovePrerequisite(Rig, Rig->PrimaryComponentTick);
	}
	BackendState->TickHand.Reset();
	BackendState->TickRig.Reset();
}
void UDIVEGRIPPhysicalDriveProvider::ConfigureHandDriveTickOrder()
{
	ClearHandDriveTickOrder();
	AActor *Owner = GetPawnOwner();
	UDIVEPlayerComponent *Player = ResolveDivePlayer();
	UGRIPHandComponent *Hand = ResolveGripHand();
	if (!Owner || !Player || !Hand)
	{
		return;
	}

	if (UGRIPRigComponent *Rig = Cast<UGRIPRigComponent>(GripRigComponent.GetComponent(Owner)))
	{
		Player->PrimaryComponentTick.AddPrerequisite(Rig, Rig->PrimaryComponentTick);
		BackendState->TickRig = Rig;
	}

	Hand->PrimaryComponentTick.AddPrerequisite(Player, Player->PrimaryComponentTick);
	BackendState->TickHand = Hand;
}

void UDIVEGRIPPhysicalDriveProvider::ShutdownOnPawn()
{
	if (bDriving)
	{
		IDIVEPawnPhysicalDrive::Execute_EndPawnPhysicalDrive(this, false);
	}

	UnbindDiveSessionDelegates();

	for (const auto &Hand : BackendState->HiddenHandProxies)
		ReleaseProxyVisibility(Hand, this, false);
	BackendState->HiddenHandProxies.Reset();

	ClearHandDriveTickOrder();
	bDiveSessionActive = false;
}

UDIVEMonitorSession *UDIVEGRIPPhysicalDriveProvider::ResolveDiveSessionSubsystem() const
{
	const APawn *Pawn = Cast<APawn>(GetPawnOwner());
	return UDIVEMonitorSession::ForController(Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr);
}

void UDIVEGRIPPhysicalDriveProvider::BindDiveSessionDelegates()
{
	if (UDIVEMonitorSession *Subsystem = ResolveDiveSessionSubsystem())
	{
		Subsystem->OnSessionStarted.AddUniqueDynamic(this, &UDIVEGRIPPhysicalDriveProvider::HandleDiveSessionStarted);
		Subsystem->OnSessionEnded.AddUniqueDynamic(this, &UDIVEGRIPPhysicalDriveProvider::HandleDiveSessionEnded);
	}
}

void UDIVEGRIPPhysicalDriveProvider::UnbindDiveSessionDelegates()
{
	if (UDIVEMonitorSession *Subsystem = ResolveDiveSessionSubsystem())
	{
		Subsystem->OnSessionStarted.RemoveDynamic(this, &UDIVEGRIPPhysicalDriveProvider::HandleDiveSessionStarted);
		Subsystem->OnSessionEnded.RemoveDynamic(this, &UDIVEGRIPPhysicalDriveProvider::HandleDiveSessionEnded);
	}
}

void UDIVEGRIPPhysicalDriveProvider::HandleDiveSessionStarted(AActor * /*DeviceHost*/,
                                                              UDIVEInspectableComponent * /*Inspectable*/)
{
	bDiveSessionActive = true;
	EnsureDiveHand();
	ConfigureHandDriveTickOrder();
	SyncGripHandProxyVisibilityToDiveSession();
}

void UDIVEGRIPPhysicalDriveProvider::HandleDiveSessionEnded(EDIVESessionEndReason /*Reason*/, AActor * /*DeviceHost*/)
{
	bDiveSessionActive = false;
	SyncGripHandProxyVisibilityToDiveSession();
}

void UDIVEGRIPPhysicalDriveProvider::CollectGripHands(TArray<UGRIPHandComponent *> &OutHands) const
{
	OutHands.Reset();
	auto *Owner = GetPawnOwner();
	auto *Rig = Owner ? Cast<UGRIPRigComponent>(GripRigComponent.GetComponent(Owner)) : nullptr;
	if (Rig && Rig->GetOwner() == Owner)
		for (const auto &Slot : Rig->Slots)
			if (auto *Hand = Rig->GetHand(Slot.SlotId))
				OutHands.AddUnique(Hand);
}
void UDIVEGRIPPhysicalDriveProvider::SyncGripHandProxyVisibilityToDiveSession()
{
	const bool Hide = bDiveSessionActive && bHideGripHandProxiesDuringDiveSession;
	TArray<UGRIPHandComponent *> Hands;
	if (Hide)
		CollectGripHands(Hands);
	for (auto It = BackendState->HiddenHandProxies.CreateIterator(); It; ++It)
		if (!Hide || !Hands.Contains((*It).Get()))
		{
			ReleaseProxyVisibility(*It, this, GetPawnOwner() && !GetPawnOwner()->IsActorBeingDestroyed());
			It.RemoveCurrent();
		}
	for (auto *Hand : Hands)
	{
		auto &Lease = ProxyVisibilityLeases.FindOrAdd(Hand);
		if (Lease.Owners.IsEmpty())
			Lease.bAuthoredVisible = Hand->bShowHandProxyVisuals;
		Lease.Owners.Add(this);
		BackendState->HiddenHandProxies.Add(Hand);
		if (Hand->bShowHandProxyVisuals)
		{
			Hand->bShowHandProxyVisuals = false;
			Hand->RefreshHandProxyVisuals();
		}
	}
}

AActor *UDIVEGRIPPhysicalDriveProvider::GetPawnOwner() const
{
	if (const UDIVEPlayerComponent *Player = GetTypedOuter<UDIVEPlayerComponent>())
	{
		return Player->GetOwner();
	}

	return nullptr;
}

bool UDIVEGRIPPhysicalDriveProvider::IsLocallyControlledOwner() const
{
	const APawn *OwnerPawn = Cast<APawn>(GetPawnOwner());
	return OwnerPawn && OwnerPawn->IsLocallyControlled();
}

bool UDIVEGRIPPhysicalDriveProvider::CanBeginPawnPhysicalDrive_Implementation(
    const FDIVEPawnPhysicalDriveContext &Context) const
{
	if (!IsLocallyControlledOwner() || bDriving || BackendState->bEnding || BackendState->bAwaitingPhysicalRelease)
		return false;
	const UPrimitiveComponent *HitComponent = Context.HitComponent;
	if (!HitComponent || !HitComponent->IsSimulatingPhysics())
	{
		return false;
	}

	const UGRIPHandComponent *Hand = ResolveGripHand();
	auto *Owner = GetPawnOwner();
	const auto *Rig = Owner ? Cast<UGRIPRigComponent>(GripRigComponent.GetComponent(Owner)) : nullptr;
	return Rig && Rig->GetOwner() == Owner && Hand && Hand->GetOwner() == Owner &&
	       Rig->GetHand(GripRigSlotId) == Hand && !Hand->IsGrabbing() && Hand->CanGripPrimitive(HitComponent);
}

UGRIPHandComponent *UDIVEGRIPPhysicalDriveProvider::ResolveGripHand() const
{
	if (bDriving)
		return BackendState->DriveHand.Get();
	AActor *Owner = GetPawnOwner();
	if (!Owner)
	{
		return nullptr;
	}

	if (UActorComponent *Picked = GripHandComponent.GetComponent(Owner))
	{
		if (UGRIPHandComponent *Hand = Cast<UGRIPHandComponent>(Picked))
		{
			return Hand;
		}
	}

	if (!GripRigSlotId.IsNone())
	{
		if (UGRIPRigComponent *Rig = Cast<UGRIPRigComponent>(GripRigComponent.GetComponent(Owner)))
		{
			if (UGRIPHandComponent *SlotHand = Rig->GetHand(GripRigSlotId))
			{
				return SlotHand;
			}
		}
	}

	TArray<UGRIPHandComponent *> Hands;
	Owner->GetComponents<UGRIPHandComponent>(Hands);

	if (!GripHandComponentName.IsNone())
	{
		if (UGRIPHandComponent *Named =
		        GRIPComponentResolve::FindComponentByName<UGRIPHandComponent>(Owner, GripHandComponentName))
		{
			return Named;
		}
	}

	if (!bLoggedUnresolvedHand)
	{
		bLoggedUnresolvedHand = true;
		UE_LOG(LogDIVE, Warning,
		       TEXT("DIVE GRIP Physical Drive: Dive Hand unresolved on '%s' (%d Hand(s)). Set picker, Rig slot '%s', "
		            "or name — no sole-Hand fallback."),
		       *GetNameSafe(Owner), Hands.Num(), *GripRigSlotId.ToString());
	}

	return nullptr;
}

UDIVEPlayerComponent *UDIVEGRIPPhysicalDriveProvider::ResolveDivePlayer() const
{
	return GetTypedOuter<UDIVEPlayerComponent>();
}

APlayerController *UDIVEGRIPPhysicalDriveProvider::ResolvePlayerController() const
{
	const APawn *OwnerPawn = Cast<APawn>(GetPawnOwner());
	return OwnerPawn ? OwnerPawn->GetController<APlayerController>() : nullptr;
}

bool UDIVEGRIPPhysicalDriveProvider::TryGetCursorScreenPosition(FVector2D &OutScreenPosition) const
{
	if (const APlayerController *PlayerController = ResolvePlayerController())
	{
		float MouseX = 0.f;
		float MouseY = 0.f;
		if (PlayerController->GetMousePosition(MouseX, MouseY))
		{
			OutScreenPosition = FVector2D(MouseX, MouseY);
			return true;
		}
	}

	if (const UWorld *World = GetWorld())
	{
		if (const UGameViewportClient *ViewportClient = World->GetGameViewport())
		{
			FVector2D ViewportPosition;
			if (ViewportClient->GetMousePosition(ViewportPosition))
			{
				OutScreenPosition = ViewportPosition;
				return true;
			}
		}
	}

	return false;
}

bool UDIVEGRIPPhysicalDriveProvider::ResolveHandTargetFromScreen(const FVector2D &ScreenPosition,
                                                                 FVector &OutWorldLocation) const
{
	APlayerController *PlayerController = ResolvePlayerController();
	if (!PlayerController || GrabHoldDistance <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	FVector WorldOrigin = FVector::ZeroVector;
	FVector WorldDirection = FVector::ZeroVector;
	if (!UGameplayStatics::DeprojectScreenToWorld(PlayerController, ScreenPosition, WorldOrigin, WorldDirection))
	{
		return false;
	}

	const float RayLength = WorldDirection.Size();
	if (RayLength <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	WorldDirection /= RayLength;
	OutWorldLocation = WorldOrigin + WorldDirection * GrabHoldDistance;
	return true;
}

void UDIVEGRIPPhysicalDriveProvider::UpdateHandTargetFromCursor()
{
	UGRIPHandComponent *Hand = ResolveGripHand();
	APlayerController *PlayerController = ResolvePlayerController();
	if (!Hand || !PlayerController || !Hand->IsGrabbing())
	{
		return;
	}

	if (BackendState->bHasHostFrame)
	{
		const auto &Frame = BackendState->HostFrame;
		if (!Frame.PickRayDir.IsNearlyZero())
			ApplyHandWorldTransform(FTransform(
			    Frame.ViewRotation, Frame.ViewLocation + Frame.PickRayDir.GetSafeNormal() * GrabHoldDistance));
		return;
	}
	FVector2D ScreenPosition;
	if (bRestoreHoldCursor && bHasLastHoldScreen)
	{
		ScreenPosition = LastHoldScreen;
		PlayerController->SetMouseLocation(FMath::RoundToInt(LastHoldScreen.X), FMath::RoundToInt(LastHoldScreen.Y));
		bRestoreHoldCursor = false;
	}
	else if (!TryGetCursorScreenPosition(ScreenPosition))
	{
		return;
	}

	FVector HandLocation = FVector::ZeroVector;
	if (!ResolveHandTargetFromScreen(ScreenPosition, HandLocation))
	{
		return;
	}

	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);
	ApplyHandWorldTransform(FTransform(ViewRotation, HandLocation));
	LastHoldScreen = ScreenPosition;
	bHasLastHoldScreen = true;
}

void UDIVEGRIPPhysicalDriveProvider::ApplyManualRotationFromMouse()
{
	UGRIPHandComponent *Hand = ResolveGripHand();
	APlayerController *PlayerController = ResolvePlayerController();
	if (!Hand || !PlayerController || !Hand->IsManualRotateActive())
	{
		return;
	}

	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);

	float MouseDeltaX = 0.f;
	float MouseDeltaY = 0.f;
	PlayerController->GetInputMouseDelta(MouseDeltaX, MouseDeltaY);
	if (!FMath::IsNearlyZero(MouseDeltaX) || !FMath::IsNearlyZero(MouseDeltaY))
	{
		Hand->AddManualRotationInput(MouseDeltaX, MouseDeltaY, ViewRotation);
	}
}

bool UDIVEGRIPPhysicalDriveProvider::TryEnterManualRotateMouseCapture()
{
	if (bManualRotateMouseCaptureActive)
	{
		return true;
	}

	APlayerController *PlayerController = ResolvePlayerController();
	UGameViewportClient *ViewportClient = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!PlayerController || !ViewportClient)
	{
		return false;
	}

	bPreservedShowMouseCursorDuringRotate = PlayerController->bShowMouseCursor;
	PreservedMouseCaptureModeDuringRotate = ViewportClient->GetMouseCaptureMode();

	if (auto *Player = ResolveDivePlayer())
		BackendState->RotateInputToken = Player->GetInputLeaseToken();
	PlayerController->bShowMouseCursor = false;
	ViewportClient->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently);

	bManualRotateMouseCaptureActive = true;
	return true;
}

void UDIVEGRIPPhysicalDriveProvider::ExitManualRotateMouseCapture()
{
	if (!bManualRotateMouseCaptureActive)
	{
		return;
	}

	if (auto *Player = ResolveDivePlayer())
		if (Player->GetInputLeaseToken() != BackendState->RotateInputToken)
		{
			bManualRotateMouseCaptureActive = false;
			return;
		}
	const bool bResumeDrag = bDriving;

	APlayerController *PlayerController = ResolvePlayerController();
	UGameViewportClient *ViewportClient = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (PlayerController && ViewportClient)
	{
		PlayerController->bShowMouseCursor = bPreservedShowMouseCursorDuringRotate;
		ViewportClient->SetMouseCaptureMode(PreservedMouseCaptureModeDuringRotate);
		if (bResumeDrag && bHasLastHoldScreen)
			PlayerController->SetMouseLocation(FMath::RoundToInt(LastHoldScreen.X),
			                                   FMath::RoundToInt(LastHoldScreen.Y));
	}

	bManualRotateMouseCaptureActive = false;
}

void UDIVEGRIPPhysicalDriveProvider::SuspendGripAimUpdates()
{
	if (bSuspendedAimUpdates)
	{
		return;
	}

	if (AActor *Owner = GetPawnOwner())
	{
		if (UGRIPRigComponent *Rig = Cast<UGRIPRigComponent>(GripRigComponent.GetComponent(Owner)))
		{
			auto *Hand = ResolveGripHand();
			if (!Hand || Rig->GetOwner() != Owner || Hand->GetOwner() != Owner)
				return;
			const FName SlotId = Rig->FindSlotIdForHand(ResolveGripHand());
			FGRIPDriveLease Lease;
			const EGRIPDriveLeaseResult AcquireResult =
			    SlotId.IsNone() ? EGRIPDriveLeaseResult::UnknownSlot
			                    : Rig->AcquireSlotDrive(SlotId, this, DiveAimSuppressPriority, Lease);
			if (AcquireResult == EGRIPDriveLeaseResult::Success)
			{
				BackendState->CachedRigComponent = Rig;
				CachedDriveSlotId = Lease.SlotId;
				CachedDriveToken = Lease.Token;
			}
			else
			{
				UE_LOG(LogDIVE, Verbose,
				       TEXT("DIVE GRIP Physical Drive: AcquireSlotDrive failed (%d) on '%s' slot '%s'; Rig aim is not "
				            "suppressed."),
				       static_cast<int32>(AcquireResult), *GetNameSafe(Owner), *SlotId.ToString());
			}
		}
	}

	bSuspendedAimUpdates = CachedDriveToken > 0;
}

void UDIVEGRIPPhysicalDriveProvider::RestoreGripAimUpdates()
{
	if (!bSuspendedAimUpdates)
	{
		return;
	}

	if (BackendState->CachedRigComponent.IsValid() && CachedDriveToken > 0)
	{
		FGRIPDriveLease Lease;
		Lease.SlotId = CachedDriveSlotId;
		Lease.Token = CachedDriveToken;
		BackendState->CachedRigComponent->ReleaseSlotDrive(Lease);
	}

	BackendState->CachedRigComponent = nullptr;
	CachedDriveSlotId = NAME_None;
	CachedDriveToken = 0;
	bSuspendedAimUpdates = false;
}

void UDIVEGRIPPhysicalDriveProvider::EnsureDiveHand()
{
	if (GripRigSlotId.IsNone())
	{
		return;
	}

	AActor *Owner = GetPawnOwner();
	UGRIPRigComponent *Rig = Owner ? Cast<UGRIPRigComponent>(GripRigComponent.GetComponent(Owner)) : nullptr;
	if (!Rig || Rig->GetOwner() != Owner || Rig->GetHand(GripRigSlotId))
	{
		return;
	}

	// Not a camera hand: no aim and no debug sphere. Grab and scroll stay off this slot.
	// R and rotation lock follow whichever hand is already holding the body.
	if (Rig->FindSlotIndex(GripRigSlotId) == INDEX_NONE)
	{
		FGRIPRigSlot DiveSlot;
		DiveSlot.SlotId = GripRigSlotId;
		DiveSlot.bEnableAim = false;
		DiveSlot.bEnableSemanticInput = false;
		DiveSlot.Visuals.bShowHandProxyVisuals = false;
		DiveSlot.Tuning.bGrabRotationLockEnabled = true;
		if (Rig->AddSlot(DiveSlot) == EGRIPSlotOpResult::Success)
		{
			UE_LOG(LogDIVE, Log, TEXT("DIVE GRIP Physical Drive: added Rig slot '%s' on '%s'."),
			       *GripRigSlotId.ToString(), *GetNameSafe(Owner));
		}
	}

	if (!Rig->GetHand(GripRigSlotId))
	{
		Rig->EnsureSlots();
	}
}

void UDIVEGRIPPhysicalDriveProvider::ApplyHandWorldTransform(const FTransform &WorldTransform)
{
	FGRIPDriveLease Lease;
	Lease.SlotId = CachedDriveSlotId;
	Lease.Token = CachedDriveToken;
	if (!BackendState->CachedRigComponent.IsValid() || !Lease.IsValid() ||
	    BackendState->CachedRigComponent->FeedSlotDrive(Lease, WorldTransform) != EGRIPDriveLeaseResult::Success)
	{
		if (bDriving)
			EndPawnPhysicalDrive_Implementation(false);
		else
			RestoreGripAimUpdates();
	}
}

void UDIVEGRIPPhysicalDriveProvider::HandleGrabStateChanged(UPrimitiveComponent *Primitive, bool bIsGrabbing)
{
	++BackendState->GrabGeneration;
	if ((bDriving || BackendState->bAwaitingPhysicalRelease) && !BackendState->bEnding)
	{
		// An observed external transition revokes this grab generation before a successor runs.
		BackendState->DriveTarget.Reset();
		EndPawnPhysicalDrive_Implementation(false);
	}
}

bool UDIVEGRIPPhysicalDriveProvider::BeginPawnPhysicalDrive_Implementation(const FDIVEPawnPhysicalDriveContext &Context)
{
	if (bDriving || BackendState->bAwaitingPhysicalRelease || BackendState->bEnding || !IsLocallyControlledOwner())
		return false;
	SyncGripHandProxyVisibilityToDiveSession();

	UGRIPHandComponent *Hand = ResolveGripHand();
	if (!Hand || !Context.HitComponent || Context.PickHit.GetComponent() != Context.HitComponent)
	{
		return false;
	}

	APlayerController *PlayerController = ResolvePlayerController();
	if (!PlayerController)
	{
		return false;
	}

	FRotator ViewRotation = FRotator::ZeroRotator;
	FVector ViewLocation = FVector::ZeroVector;
	ViewLocation = Context.ViewLocation;
	ViewRotation = Context.ViewRotation;

	const FHitResult &Hit = Context.PickHit;
	const FVector GrabPoint = Hit.bBlockingHit ? Hit.ImpactPoint : Hit.Location;

	auto SeedHoldDistanceAlongRay = [Hand, &GrabPoint](const FVector &RayOrigin, const FVector &RayDirection,
	                                                   FVector &OutHandLocation) {
		float Distance = FVector::DotProduct(GrabPoint - RayOrigin, RayDirection);
		if (Distance <= KINDA_SMALL_NUMBER)
		{
			Distance = FVector::Distance(RayOrigin, GrabPoint);
		}
		const FGRIPHandTuning ActiveTuning = Hand->GetActiveTuning();
		Distance = FMath::Clamp(Distance, ActiveTuning.MinGrabHoldDistance, ActiveTuning.MaxGrabHoldDistance);
		OutHandLocation = RayOrigin + RayDirection * Distance;
		return Distance;
	};

	FVector HandLocation = GrabPoint;
	FVector2D ScreenPosition = FVector2D::ZeroVector;
	FVector WorldOrigin = ViewLocation;
	FVector WorldDirection = ViewRotation.Vector().GetSafeNormal();
	WorldDirection = Context.PickRayDir.GetSafeNormal();
	if (WorldDirection.IsNearlyZero())
		return false;

	GrabHoldDistance = SeedHoldDistanceAlongRay(WorldOrigin, WorldDirection, HandLocation);

	SuspendGripAimUpdates();
	if (!bSuspendedAimUpdates)
	{
		LastDriveFailure = EDIVEActionReason::LeaseDenied;
		return false;
	}
	FDIVERegisteredPart Registered;
	if (auto *Registry = GetWorld()->GetSubsystem<UDIVEWorldRegistrySubsystem>())
		if (Registry->Find(Context.HitComponent, Registered))
		{
			auto *Executor = Registered.Device->GetActionExecutor();
			FDIVEHostCapabilities Caps;
			Caps.Flags |= int32(EDIVEHostCapability::Physical);
			Caps.bPhysicalBackendAvailable = true;
			Caps.InputSource = EDIVEActionInputSource::Pointer;
			BackendState->Executor = Executor;
			BackendState->Host = Executor->RegisterHostWithCapabilities(this, Caps);
			const auto Reserved = Executor->ReservePart(BackendState->Host, Registered.PartId);
			if (Reserved.Status != EDIVEActionStatus::Active)
			{
				LastDriveFailure = Reserved.Reason;
				Executor->ReleaseHost(BackendState->Host);
				BackendState->Executor.Reset();
				RestoreGripAimUpdates();
				return false;
			}
			BackendState->Reservation = Reserved.Handle;
		}
	BackendState->DriveHand = Hand;
	BackendState->DriveTarget = Context.HitComponent;
	ApplyHandWorldTransform(FTransform(ViewRotation, HandLocation));
	if (!bSuspendedAimUpdates)
	{
		EndPawnPhysicalDrive_Implementation(false);
		return false;
	}

	const EGRIPGrabResult Result =
	    Hand->TryGrabFromHit(Hit, EGRIPGrabHoldDistanceInit::FromSpecifiedView, WorldOrigin, WorldDirection);
	if (Result != EGRIPGrabResult::Success || !Hand->IsGrabbing() ||
	    Hand->GetGrabbedPrimitive() != Context.HitComponent)
	{
		EndPawnPhysicalDrive_Implementation(false);
		GrabHoldDistance = 0.f;
		UE_LOG(LogGRIP, Warning, TEXT("DIVE GRIP Physical Drive: BeginPawnPhysicalDrive failed: %s"),
		       *UGRIPGrabDiagnostics::GetGrabResultLogString(Result));
		return false;
	}

	Hand->OnGrabStateChanged.AddUniqueDynamic(this, &UDIVEGRIPPhysicalDriveProvider::HandleGrabStateChanged);
	++BackendState->GrabGeneration;
	ConfigureHandDriveTickOrder();
	bDriving = true;
	return true;
}

void UDIVEGRIPPhysicalDriveProvider::HandlePawnPhysicalGrabHoldDistanceScroll_Implementation(const float WheelDelta)
{
	if (!bDriving || FMath::IsNearlyZero(WheelDelta))
	{
		return;
	}

	UGRIPHandComponent *Hand = ResolveGripHand();
	if (!Hand || !Hand->IsGrabbing() || Hand->IsManualRotateActive())
	{
		return;
	}

	const FGRIPHandTuning ActiveTuning = Hand->GetActiveTuning();
	const float DeltaCm = WheelDelta * Hand->GetGrabHoldDistanceScrollStepCm();
	GrabHoldDistance =
	    FMath::Clamp(GrabHoldDistance + DeltaCm, ActiveTuning.MinGrabHoldDistance, ActiveTuning.MaxGrabHoldDistance);
	UpdateHandTargetFromCursor();
}

void UDIVEGRIPPhysicalDriveProvider::HandlePawnPhysicalManualRotatePressed_Implementation()
{
	if (!bDriving)
	{
		return;
	}

	UGRIPHandComponent *Hand = ResolveGripHand();
	if (!Hand || !Hand->IsGrabbing() || Hand->IsManualRotateActive())
	{
		return;
	}

	if (Hand->BeginManualRotate())
	{
		if (!bHasLastHoldScreen)
		{
			bHasLastHoldScreen = TryGetCursorScreenPosition(LastHoldScreen);
		}

		if (!TryEnterManualRotateMouseCapture())
		{
			Hand->EndManualRotate();
		}
	}
}

void UDIVEGRIPPhysicalDriveProvider::HandlePawnPhysicalManualRotateReleased_Implementation()
{
	ExitManualRotateMouseCapture();

	if (UGRIPHandComponent *Hand = ResolveGripHand())
	{
		if (Hand->IsManualRotateActive())
		{
			Hand->EndManualRotate();
		}
	}
}

bool UDIVEGRIPPhysicalDriveProvider::TransferDriveBackend(UDIVEPawnPhysicalDriveProvider *Successor)
{
	return TransferDriveTo(Cast<UDIVEGRIPPhysicalDriveProvider>(Successor));
}
bool UDIVEGRIPPhysicalDriveProvider::TransferDriveTo(UDIVEGRIPPhysicalDriveProvider *Successor)
{
	if (!IsInGameThread() || !IsValid(Successor) || Successor == this || !bDriving || BackendState->bEnding ||
	    Successor->bDriving || Successor->BackendState->bAwaitingPhysicalRelease ||
	    !Successor->IsLocallyControlledOwner())
		return false;
	auto *Rig = BackendState->CachedRigComponent.Get();
	auto *Hand = BackendState->DriveHand.Get();
	if (!Rig || !Hand || Hand->GetGrabbedPrimitive() != BackendState->DriveTarget.Get() ||
	    Rig != Cast<UGRIPRigComponent>(Successor->GripRigComponent.GetComponent(Successor->GetPawnOwner())) ||
	    Successor->ResolveGripHand() != Hand)
		return false;
	FGRIPDriveLease OldLease;
	OldLease.SlotId = CachedDriveSlotId;
	OldLease.Token = CachedDriveToken;
	if (Rig->FeedSlotDrive(OldLease, Hand->GetHandWorldTransform()) != EGRIPDriveLeaseResult::Success)
		return false;
	FDIVEActionHostHandle NextHost;
	FDIVEExecutionHandle NextReservation;
	auto *Executor = BackendState->Executor.Get();
	if (Executor)
	{
		FDIVEHostCapabilities Caps;
		Caps.Flags |= int32(EDIVEHostCapability::Physical);
		Caps.bPhysicalBackendAvailable = true;
		Caps.InputSource = EDIVEActionInputSource::Pointer;
		NextHost = Executor->RegisterHostWithCapabilities(Successor, Caps);
		auto Transfer = Executor->TransferReservation(BackendState->Host, BackendState->Reservation, NextHost);
		if (Transfer.Status != EDIVEActionStatus::Active)
		{
			Executor->ReleaseHost(NextHost);
			return false;
		}
		NextReservation = Transfer.Handle;
	}
	Rig->ReleaseSlotDrive(OldLease);
	FGRIPDriveLease NextLease;
	if (Rig->AcquireSlotDrive(OldLease.SlotId, Successor, DiveAimSuppressPriority, NextLease) !=
	    EGRIPDriveLeaseResult::Success)
	{
		if (Executor)
		{
			auto Back = Executor->TransferReservation(NextHost, NextReservation, BackendState->Host);
			BackendState->Reservation = Back.Handle;
			Executor->ReleaseHost(NextHost);
		}
		bSuspendedAimUpdates = false;
		CachedDriveToken = 0;
		EndPawnPhysicalDrive_Implementation(false);
		return false;
	}
	Hand->OnGrabStateChanged.RemoveDynamic(this, &UDIVEGRIPPhysicalDriveProvider::HandleGrabStateChanged);
	bDriving = false;
	ExitManualRotateMouseCapture();
	Successor->BackendState->CachedRigComponent = Rig;
	Successor->BackendState->DriveHand = Hand;
	Successor->BackendState->DriveTarget = BackendState->DriveTarget;
	Successor->BackendState->Executor = Executor;
	Successor->BackendState->Host = NextHost;
	Successor->BackendState->Reservation = NextReservation;
	Successor->CachedDriveSlotId = NextLease.SlotId;
	Successor->CachedDriveToken = NextLease.Token;
	Successor->bSuspendedAimUpdates = Successor->bDriving = true;
	ClearHandDriveTickOrder();
	Successor->ConfigureHandDriveTickOrder();
	Successor->GrabHoldDistance = GrabHoldDistance;
	Successor->LastHoldScreen = LastHoldScreen;
	Successor->bHasLastHoldScreen = bHasLastHoldScreen;
	Hand->OnGrabStateChanged.AddUniqueDynamic(Successor, &UDIVEGRIPPhysicalDriveProvider::HandleGrabStateChanged);
	if (Executor)
		Executor->ReleaseHost(BackendState->Host);
	BackendState->Executor.Reset();
	BackendState->Host = {};
	BackendState->Reservation = {};
	BackendState->DriveHand.Reset();
	BackendState->DriveTarget.Reset();
	BackendState->CachedRigComponent.Reset();
	CachedDriveToken = 0;
	CachedDriveSlotId = NAME_None;
	bSuspendedAimUpdates = false;
	return true;
}

void UDIVEGRIPPhysicalDriveProvider::EndPawnPhysicalDrive_Implementation(bool bCommit)
{
	if (BackendState->bEnding)
		return;
	BackendState->bEnding = true;
	const bool bOwned = bDriving;
	RevokeDriveHandle();
	bDriving = false;
	UGRIPHandComponent *Hand = BackendState->DriveHand.Get();
	if (Hand)
		Hand->OnGrabStateChanged.RemoveDynamic(this, &UDIVEGRIPPhysicalDriveProvider::HandleGrabStateChanged);
	ExitManualRotateMouseCapture();
	// Validate the exact lease before touching the physical grab. A preempted owner
	// must not Release a successor, even on the same Hand and target.
	bool bLeaseOwned = false;
	if (Hand && BackendState->CachedRigComponent.IsValid())
	{
		FGRIPDriveLease Lease;
		Lease.SlotId = CachedDriveSlotId;
		Lease.Token = CachedDriveToken;
		bLeaseOwned = BackendState->CachedRigComponent->GetHand(Lease.SlotId) == Hand &&
		              BackendState->CachedRigComponent->FeedSlotDrive(Lease, Hand->GetHandWorldTransform()) ==
		                  EGRIPDriveLeaseResult::Success;
	}
	if (bOwned && bLeaseOwned && Hand && Hand->GetGrabbedPrimitive() == BackendState->DriveTarget.Get())
	{
		if (Hand->IsManualRotateActive())
			Hand->EndManualRotate();
		if (Hand->IsGrabbing())
			Hand->ReleaseGrab(bCommit ? EGRIPReleasePolicy::AddDriverVelocity
			                          : EGRIPReleasePolicy::PreserveBodyVelocity);
	}
	if (bOwned && !bLeaseOwned && Hand && Hand->IsGrabbing() &&
	    Hand->GetGrabbedPrimitive() == BackendState->DriveTarget.Get())
	{
		// Lease preemption does not prove that physical ownership ended. Keep the
		// Part reserved until the public grab-state event confirms actual Release.
		ClearHandDriveTickOrder();
		BackendState->bAwaitingPhysicalRelease = true;
		Hand->OnGrabStateChanged.AddUniqueDynamic(this, &UDIVEGRIPPhysicalDriveProvider::HandleGrabStateChanged);
		RestoreGripAimUpdates();
		BackendState->bEnding = false;
		return;
	}
	BackendState->bAwaitingPhysicalRelease = false;
	ClearHandDriveTickOrder();
	RestoreGripAimUpdates();
	if (auto *Executor = BackendState->Executor.Get())
	{
		Executor->EndAction(BackendState->Host, BackendState->Reservation, bCommit,
		                    bLeaseOwned ? EDIVEActionReason::None : EDIVEActionReason::LeaseLost);
		Executor->ReleaseHost(BackendState->Host);
	}
	BackendState->Executor.Reset();
	BackendState->Reservation = {};
	BackendState->Host = {};
	BackendState->DriveHand.Reset();
	BackendState->DriveTarget.Reset();
	bSawManualRotate = bRestoreHoldCursor = bHasLastHoldScreen = false;
	GrabHoldDistance = 0.f;
	BackendState->bEnding = false;
}

#else // !DIVE_GRIP_BRIDGE_WITH_GRIP — GRIP disabled / missing: no-op stub keeps DIVE buildable.

#include "DIVELog.h"
#include "DIVEPlayerComponent.h"

struct FDIVEGRIPProviderState
{
};
EDIVEActionReason UDIVEGRIPPhysicalDriveProvider::ValidateSetup(AActor *Owner, FString &Error) const
{
	return Super::ValidateSetup(Owner, Error);
}
bool UDIVEGRIPPhysicalDriveProvider::HasPhysicalBackend() const
{
	return false;
}
void UDIVEGRIPPhysicalDriveProvider::ApplyDriveFrame(const FDIVEInteractionUpdate &)
{
}
bool UDIVEGRIPPhysicalDriveProvider::TransferDriveTo(UDIVEGRIPPhysicalDriveProvider *)
{
	return false;
}
bool UDIVEGRIPPhysicalDriveProvider::TransferDriveBackend(UDIVEPawnPhysicalDriveProvider *)
{
	return false;
}
void UDIVEGRIPPhysicalDriveProvider::HandleGrabStateChanged(UPrimitiveComponent *, bool)
{
}

UDIVEGRIPPhysicalDriveProvider::UDIVEGRIPPhysicalDriveProvider() : BackendState(new FDIVEGRIPProviderState)
{
}

void FDIVEGRIPProviderStateDeleter::operator()(FDIVEGRIPProviderState *State) const
{
	delete State;
}

UDIVEGRIPPhysicalDriveProvider::~UDIVEGRIPPhysicalDriveProvider() = default;

void UDIVEGRIPPhysicalDriveProvider::InitializeOnPawn(AActor * /*Owner*/)
{
	UE_LOG(
	    LogDIVE, Warning,
	    TEXT("DIVE GRIP Physical Drive: GraspRigidbodyInertialPhysics is disabled; pawn physical drive is a no-op."));
}

void UDIVEGRIPPhysicalDriveProvider::ShutdownOnPawn()
{
}

void UDIVEGRIPPhysicalDriveProvider::TickDrive(float /*DeltaTime*/)
{
}

void UDIVEGRIPPhysicalDriveProvider::HandleDiveSessionStarted(AActor * /*DeviceHost*/,
                                                              UDIVEInspectableComponent * /*Inspectable*/)
{
}

void UDIVEGRIPPhysicalDriveProvider::HandleDiveSessionEnded(EDIVESessionEndReason /*Reason*/, AActor * /*DeviceHost*/)
{
}

UGRIPHandComponent *UDIVEGRIPPhysicalDriveProvider::ResolveGripHand() const
{
	return nullptr;
}

UDIVEPlayerComponent *UDIVEGRIPPhysicalDriveProvider::ResolveDivePlayer() const
{
	return GetTypedOuter<UDIVEPlayerComponent>();
}

APlayerController *UDIVEGRIPPhysicalDriveProvider::ResolvePlayerController() const
{
	return nullptr;
}

AActor *UDIVEGRIPPhysicalDriveProvider::GetPawnOwner() const
{
	if (const UDIVEPlayerComponent *Player = GetTypedOuter<UDIVEPlayerComponent>())
	{
		return Player->GetOwner();
	}

	return nullptr;
}

bool UDIVEGRIPPhysicalDriveProvider::IsLocallyControlledOwner() const
{
	return false;
}

bool UDIVEGRIPPhysicalDriveProvider::TryGetCursorScreenPosition(FVector2D & /*OutScreenPosition*/) const
{
	return false;
}

bool UDIVEGRIPPhysicalDriveProvider::ResolveHandTargetFromScreen(const FVector2D & /*ScreenPosition*/,
                                                                 FVector & /*OutWorldLocation*/) const
{
	return false;
}

void UDIVEGRIPPhysicalDriveProvider::UpdateHandTargetFromCursor()
{
}

void UDIVEGRIPPhysicalDriveProvider::ApplyManualRotationFromMouse()
{
}

bool UDIVEGRIPPhysicalDriveProvider::TryEnterManualRotateMouseCapture()
{
	return false;
}

void UDIVEGRIPPhysicalDriveProvider::ExitManualRotateMouseCapture()
{
}

void UDIVEGRIPPhysicalDriveProvider::ConfigureHandDriveTickOrder()
{
}
void UDIVEGRIPPhysicalDriveProvider::ClearHandDriveTickOrder()
{
}

void UDIVEGRIPPhysicalDriveProvider::SuspendGripAimUpdates()
{
}

void UDIVEGRIPPhysicalDriveProvider::RestoreGripAimUpdates()
{
}

void UDIVEGRIPPhysicalDriveProvider::ApplyHandWorldTransform(const FTransform & /*WorldTransform*/)
{
}

void UDIVEGRIPPhysicalDriveProvider::EnsureDiveHand()
{
}

void UDIVEGRIPPhysicalDriveProvider::BindDiveSessionDelegates()
{
}

void UDIVEGRIPPhysicalDriveProvider::UnbindDiveSessionDelegates()
{
}

void UDIVEGRIPPhysicalDriveProvider::CollectGripHands(TArray<UGRIPHandComponent *> &OutHands) const
{
	OutHands.Reset();
}

void UDIVEGRIPPhysicalDriveProvider::SyncGripHandProxyVisibilityToDiveSession()
{
}

UDIVEMonitorSession *UDIVEGRIPPhysicalDriveProvider::ResolveDiveSessionSubsystem() const
{
	return nullptr;
}

bool UDIVEGRIPPhysicalDriveProvider::CanBeginPawnPhysicalDrive_Implementation(
    const FDIVEPawnPhysicalDriveContext & /*Context*/) const
{
	return false;
}

bool UDIVEGRIPPhysicalDriveProvider::BeginPawnPhysicalDrive_Implementation(
    const FDIVEPawnPhysicalDriveContext & /*Context*/)
{
	return false;
}

void UDIVEGRIPPhysicalDriveProvider::HandlePawnPhysicalGrabHoldDistanceScroll_Implementation(const float /*WheelDelta*/)
{
}

void UDIVEGRIPPhysicalDriveProvider::HandlePawnPhysicalManualRotatePressed_Implementation()
{
}

void UDIVEGRIPPhysicalDriveProvider::HandlePawnPhysicalManualRotateReleased_Implementation()
{
}

void UDIVEGRIPPhysicalDriveProvider::EndPawnPhysicalDrive_Implementation(bool /*bCommit*/)
{
}

#endif // DIVE_GRIP_BRIDGE_WITH_GRIP
