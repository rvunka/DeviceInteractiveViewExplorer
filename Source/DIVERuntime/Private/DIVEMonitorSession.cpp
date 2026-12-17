// Copyright (c) 2026. All Rights Reserved.

#include "DIVEMonitorSession.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVEResourceClaimsSubsystem.h"

#include "DIVEActionExecution.h"
#include "DIVEActionExecutor.h"
#include "DIVECameraRig.h"
#include "DIVEInspectableComponent.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Session/DIVESessionFocusOps.h"
#include "Session/DIVESessionIsolationOps.h"
#include "Session/DIVESessionPhysicalDriveOps.h"
#include "Session/DIVESessionPickOps.h"
#include "Session/DIVESessionWidgetPointerOps.h"
#include "Utils/DIVEPlayerQuery.h"

void UDIVEMonitorSession::Initialize(FSubsystemCollectionBase &Collection)
{
	Super::Initialize(Collection);

	// Ensure the session is terminated if the world tears down while a session is active (e.g.
	// during seamless level travel or PIE teardown started before EndPlay propagates).
	FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &UDIVEMonitorSession::HandleWorldBeginTearDown);
}

void UDIVEMonitorSession::Deinitialize()
{
	FWorldDelegates::OnWorldBeginTearDown.RemoveAll(this);
	EndSession(EDIVESessionEndReason::Forced);
	Super::Deinitialize();
}

APlayerController *UDIVEMonitorSession::GetSessionController() const
{
	return GetLocalPlayer() ? GetLocalPlayer()->GetPlayerController(GetWorld()) : nullptr;
}
UDIVEMonitorSession *UDIVEMonitorSession::ForController(APlayerController *Controller)
{
	return Controller && Controller->IsLocalController() && Controller->GetLocalPlayer()
	           ? Controller->GetLocalPlayer()->GetSubsystem<UDIVEMonitorSession>()
	           : nullptr;
}
UDIVEMonitorSession *UDIVEMonitorSession::ForUniqueLocalPlayer(const UWorld *World)
{
	UDIVEMonitorSession *Result = nullptr;
	if (!World)
		return nullptr;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		if (auto *Candidate = ForController(It->Get()))
		{
			if (Result && Result != Candidate)
				return nullptr;
			Result = Candidate;
		}
	return Result;
}

TArray<UDIVEMonitorSession *> UDIVEMonitorSession::ForDevice(const UDIVEInspectableComponent *Device)
{
	TArray<UDIVEMonitorSession *> Result;
	if (Device && Device->GetWorld())
		for (FConstPlayerControllerIterator It = Device->GetWorld()->GetPlayerControllerIterator(); It; ++It)
			if (auto *Session = ForController(It->Get()))
				if (Session->GetActiveInspectable() == Device)
					Result.AddUnique(Session);
	return Result;
}

void UDIVEMonitorSession::HandleWorldBeginTearDown(UWorld *InWorld)
{
	// Only end if the tearing-down world is the one that hosts the current session.
	if (IsSessionActive() && InWorld && InWorld == GetWorld())
	{
		EndSession(EDIVESessionEndReason::Forced);
	}
}

FDIVEActionResult UDIVEMonitorSession::RequestInspection(AActor *Host, UDIVEInspectableComponent *Device,
                                                         const FDIVESessionParams &Params)
{
	FDIVEActionResult R;
	if (!IsInGameThread())
	{
		R.Reason = EDIVEActionReason::WrongThread;
		return R;
	}
	if (!IsValid(Host) || !IsValid(Device) || Host->GetWorld() != GetWorld() || Device->GetOwner() != Host ||
	    !GetSessionController())
	{
		R.Reason = EDIVEActionReason::InvalidHost;
		return R;
	}
	FSessionCommand C;
	C.bBegin = true;
	C.Host = Host;
	C.Device = Device;
	C.Params = Params;
	SessionCommands.Add(C);
	if (bDrainingSession || bDispatchingPointer || bDispatchingAction)
	{
		R.Status = EDIVEActionStatus::Queued;
		R.Reason = EDIVEActionReason::None;
		return R;
	}
	DrainSessionCommands();
	R.Status = IsSessionActive() && GetActiveInspectable() == Device ? EDIVEActionStatus::Active
	                                                                 : EDIVEActionStatus::Cancelled;
	R.Reason = R.Status == EDIVEActionStatus::Active ? EDIVEActionReason::None : EDIVEActionReason::Cancelled;
	return R;
}
bool UDIVEMonitorSession::TryBeginSession(AActor *Host, UDIVEInspectableComponent *Device,
                                          const FDIVESessionParams &Params)
{
	// Legacy bool reports a committed start; callback callers use typed RequestInspection.
	if (bDrainingSession || bDispatchingPointer || bDispatchingAction)
		return false;
	return RequestInspection(Host, Device, Params).Status == EDIVEActionStatus::Active;
}
void UDIVEMonitorSession::EndSession(EDIVESessionEndReason Reason)
{
	if (!IsInGameThread())
		return;
	FSessionCommand C;
	C.Generation = SessionGeneration;
	C.Reason = Reason;
	SessionCommands.Add(C);
	DrainSessionCommands();
}
void UDIVEMonitorSession::DrainSessionCommands()
{
	if (bDrainingSession || bDispatchingPointer || bDispatchingAction)
		return;
	TGuardValue<bool> Guard(bDrainingSession, true);
	TSet<FString> Seen;
	int32 Count = 0;
	while (!SessionCommands.IsEmpty() && ++Count <= 256)
	{
		const auto C = SessionCommands[0];
		SessionCommands.RemoveAt(0);
		const FString Key = C.bBegin     ? TEXT("Begin:") + GetPathNameSafe(C.Device.Get())
		                    : C.bSetMode ? FString::Printf(TEXT("Mode:%llu:%d"), C.Generation, int32(C.Mode))
		                                 : FString::Printf(TEXT("End:%llu"), C.Generation);
		if (Seen.Contains(Key))
			continue;
		Seen.Add(Key);
		if (C.bBegin)
		{
			if (C.Host.IsValid() && C.Device.IsValid())
				ApplyBeginSession(C.Host.Get(), C.Device.Get(), C.Params);
		}
		else if (C.Generation == SessionGeneration)
		{
			if (C.bSetMode)
				ApplyInteractionMode(C.Mode);
			else
				ApplyEndSession(C.Reason);
		}
	}
	if (!SessionCommands.IsEmpty())
	{
		SessionCommands.Reset();
		ApplyEndSession(EDIVESessionEndReason::Forced);
		SessionCommands.Reset();
	}
}

bool UDIVEMonitorSession::ApplyBeginSession(AActor *DeviceHost, UDIVEInspectableComponent *Inspectable,
                                            const FDIVESessionParams &Params)
{
	if (!IsValid(DeviceHost) || !IsValid(Inspectable) || !GetWorld() || DeviceHost->GetWorld() != GetWorld() ||
	    Inspectable->GetOwner() != DeviceHost || bEndingSession)
	{
		return false;
	}

	UWorld *World = GetWorld();
	APlayerController *PlayerController = GetSessionController();
	if (!PlayerController)
	{
		return false;
	}

	if (SessionState == EDIVESessionState::Active)
	{
		ApplyEndSession(EDIVESessionEndReason::SessionRestart);
		if (IsSessionActive())
			return false;
	}
	const uint64 Generation = ++SessionGeneration;
	SessionState = EDIVESessionState::Starting;

	Inspectable->BuildSemanticRegistry();

	ActiveDeviceHost = DeviceHost;
	ActiveInspectable = Inspectable;
	FocusStack.Reset();
	FocusStack.Add(FDIVEFocusTarget::MakeDeviceRoot());
	FocusedTarget = FDIVEFocusTarget::MakeDeviceRoot();
	InteractionMode = EDIVESessionInteractionMode::Interact;

	if (AActor *CurrentViewTarget = PlayerController->GetViewTarget())
	{
		PreviousViewTarget = CurrentViewTarget;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags |= RF_Transient;
	SpawnParams.Owner = PlayerController;
	ADIVECameraRig *CameraRig =
	    World->SpawnActor<ADIVECameraRig>(ADIVECameraRig::StaticClass(), ViewLocation, ViewRotation, SpawnParams);
	if (!CameraRig)
	{
		SessionState = EDIVESessionState::Inactive;
		ActiveDeviceHost.Reset();
		ActiveInspectable.Reset();
		PreviousViewTarget.Reset();
		FocusStack.Reset();
		return false;
	}

	const FDIVECameraSettings CameraSettings = Inspectable->GetEffectiveCameraSettings();
	SessionDefaultOrbitDistance = CameraSettings.DefaultOrbitDistance;

	ActiveCameraRig = CameraRig;
	ApplyCameraInputFromInspectable();
	FDIVESessionWidgetPointerOps::EnsureOnCameraRig(*this);

	constexpr bool bRefreshTransform = false;
	CameraRig->SetOrbitDistance(SessionDefaultOrbitDistance, bRefreshTransform);
	CameraRig->SetOrbitTarget(FocusStack.Last().GetPivotLocation(DeviceHost), bRefreshTransform);
	CameraRig->SyncOrbitFromCurrentView();

	SessionState = EDIVESessionState::Active;

	Inspectable->PreloadPickHoverOverlays();

	PlayerController->SetViewTargetWithBlend(CameraRig, 0.f);
	Inspectable->NotifySessionLifecycle(true);
	if (SessionGeneration != Generation || !IsSessionActive())
		return false;

	if (!FDIVESessionFocusOps::ApplyInitialSessionFocus(*this, Params.InitialFocusId))
	{
		FDIVESessionFocusOps::ApplyFocusTarget(*this, FDIVEFocusTarget::MakeDeviceRoot(), false, true, false);
	}

	OnSessionStarted.Broadcast(DeviceHost, Inspectable);

	return SessionGeneration == Generation && IsSessionActive();
}

void UDIVEMonitorSession::ApplyEndSession(EDIVESessionEndReason Reason)
{
	if (SessionState == EDIVESessionState::Inactive || bEndingSession)
	{
		return;
	}
	bEndingSession = true;
	SessionState = EDIVESessionState::Ending;
	++SessionGeneration;

	AActor *EndedDeviceHost = ActiveDeviceHost.Get();

	CloseContextMenu();
	FDIVESessionPickOps::ClearPickHover(*this);
	FDIVESessionWidgetPointerOps::Teardown(*this);
	FDIVESessionPhysicalDriveOps::EndSessionGesture(*this, false);
	if (UDIVEInspectableComponent *Device = ActiveInspectable.Get())
	{
		UDIVEActionExecutor *Executor = Device->GetActionExecutor();
		Executor->ReleaseHost(Executor->RegisterHost(this));
	}
	FDIVESessionIsolationOps::ClearIsolation(*this);
	FocusStack.Reset();
	InteractionMode = EDIVESessionInteractionMode::Interact;

	if (UWorld *World = GetWorld())
	{
		if (APlayerController *PlayerController = GetSessionController())
		{
			AActor *RestoreTarget = PreviousViewTarget.Get();
			if (!RestoreTarget)
			{
				RestoreTarget = PlayerController->GetPawn();
			}

			if (RestoreTarget && PlayerController->GetViewTarget() == ActiveCameraRig.Get())
			{
				PlayerController->SetViewTarget(RestoreTarget);
			}
		}
	}

	if (UDIVEInspectableComponent *Inspectable = ActiveInspectable.Get())
	{
		Inspectable->NotifySessionLifecycle(false);
	}

	if (ADIVECameraRig *CameraRig = ActiveCameraRig.Get())
	{
		CameraRig->Destroy();
	}

	ActiveCameraRig.Reset();
	ActiveDeviceHost.Reset();
	ActiveInspectable.Reset();
	PreviousViewTarget.Reset();
	FocusedTarget = FDIVEFocusTarget::MakeDeviceRoot();
	SessionState = EDIVESessionState::Inactive;
	bEndingSession = false;

	OnSessionEnded.Broadcast(Reason, EndedDeviceHost);
}

void UDIVEMonitorSession::ApplyOrbitInput(const FVector2D &Delta)
{
	if (!IsSessionActive())
	{
		return;
	}

	if (ADIVECameraRig *CameraRig = ActiveCameraRig.Get())
	{
		CameraRig->ApplyOrbitDelta(Delta);
	}
}

void UDIVEMonitorSession::ApplyZoomInput(float Delta)
{
	if (!IsSessionActive())
	{
		return;
	}

	if (ADIVECameraRig *CameraRig = ActiveCameraRig.Get())
	{
		CameraRig->ApplyZoomDelta(Delta);
	}
}

void UDIVEMonitorSession::ConfigureActiveCameraInput(float OrbitSensitivity, float ZoomSensitivity)
{
	if (ADIVECameraRig *CameraRig = ActiveCameraRig.Get())
	{
		CameraRig->SetInputSensitivity(OrbitSensitivity, ZoomSensitivity);
	}
}

void UDIVEMonitorSession::ApplyCameraInputFromInspectable()
{
	if (UDIVEInspectableComponent *Inspectable = ActiveInspectable.Get())
	{
		const FDIVECameraSettings Settings = Inspectable->GetEffectiveCameraSettings();
		ConfigureActiveCameraInput(Settings.OrbitSensitivity, Settings.ZoomSensitivity);

		if (ADIVECameraRig *CameraRig = ActiveCameraRig.Get())
		{
			CameraRig->SetOrbitDistanceLimits(Settings.MinOrbitDistanceCm, Settings.MaxOrbitDistanceCm);
			CameraRig->SetZoomDistanceScaling(Settings.bScaleZoomWithOrbitDistance, Settings.ZoomDistanceReferenceCm);
			CameraRig->SetFocusClearanceRadius(Inspectable->ComputeFocusClearanceRadius(FocusedTarget));
		}
	}
}

bool UDIVEMonitorSession::FocusAtScreenPosition(const FVector2D &ScreenPosition, APlayerController *PlayerController)
{
	FDIVEFocusTarget SelectedTarget;
	if (!ResolvePickAtScreenPosition(ScreenPosition, PlayerController, SelectedTarget))
	{
		return false;
	}

	return FocusTarget(SelectedTarget, true);
}

void UDIVEMonitorSession::SetInteractionMode(EDIVESessionInteractionMode NewMode)
{
	if (NewMode != EDIVESessionInteractionMode::Interact && NewMode != EDIVESessionInteractionMode::Physical)
		return;
	if (!IsInGameThread())
		return;
	FSessionCommand C;
	C.bSetMode = true;
	C.Mode = NewMode;
	C.Generation = SessionGeneration;
	SessionCommands.Add(C);
	DrainSessionCommands();
}
void UDIVEMonitorSession::ApplyInteractionMode(EDIVESessionInteractionMode NewMode)
{
	if (InteractionMode == NewMode)
	{
		return;
	}

	CloseContextMenu();
	FDIVESessionPickOps::ClearPickHover(*this);
	FDIVESessionWidgetPointerOps::Release(*this);

	FDIVESessionPhysicalDriveOps::EndSessionGesture(*this, false);

	InteractionMode = NewMode;
	OnInteractionModeChanged.Broadcast(NewMode);
}

bool UDIVEMonitorSession::FocusTarget(const FDIVEFocusTarget &Target, bool bPushToStack)
{
	if (!IsSessionActive() || !Target.IsValidFocus())
	{
		return false;
	}

	const bool bFitOrbitDistance = Target.Kind == EDIVEFocusKind::Primitive;
	return FDIVESessionFocusOps::ApplyFocusTarget(*this, Target, bPushToStack, true, bFitOrbitDistance);
}

bool UDIVEMonitorSession::NavigateBack()
{
	if (!CanNavigateBack())
	{
		return false;
	}

	FocusStack.Pop();
	return FDIVESessionFocusOps::ApplyFocusTarget(*this, FocusStack.Last(), false, true, false);
}

bool UDIVEMonitorSession::BuildContextMenuEntries(const FVector2D &ScreenPosition, APlayerController *PlayerController,
                                                  TArray<FDIVEContextMenuEntry> &OutEntries,
                                                  FDIVEFocusTarget &OutPickTarget, FHitResult &OutPickHit) const
{
	OutEntries.Reset();
	OutPickTarget = FDIVEFocusTarget::MakeDeviceRoot();
	OutPickHit = FHitResult();

	if (!IsSessionActive() || !PlayerController)
	{
		return false;
	}

	const bool bHasValidPick =
	    ResolvePickAtScreenPositionWithHit(ScreenPosition, PlayerController, OutPickTarget, OutPickHit);
	if (!bHasValidPick)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable = ActiveInspectable.Get();
	OutEntries.Reset();
	if (Inspectable && OutPickTarget.Kind == EDIVEFocusKind::Primitive)
	{
		Inspectable->AppendConfiguredContextMenuEntries(OutPickTarget, OutEntries, EDIVEActionPresentation::Session,
		                                                GetActionHost(Inspectable));
	}

	return !OutEntries.IsEmpty();
}

bool UDIVEMonitorSession::OpenContextMenuAtScreenPosition(const FVector2D &ScreenPosition,
                                                          APlayerController *PlayerController)
{
	if (!IsSessionActive() || !PlayerController)
	{
		return false;
	}

	if (bContextMenuOpen)
	{
		CloseContextMenu();
		return false;
	}

	FDIVEFocusTarget PickTarget;
	FHitResult PickHit;
	if (!BuildContextMenuEntries(ScreenPosition, PlayerController, ContextMenuEntries, PickTarget, PickHit))
	{
		return false;
	}

	ContextMenuPickTarget = PickTarget;
	ContextMenuPickHit = PickHit;
	ContextMenuScreenPosition = ScreenPosition;
	bIgnoreNextPrimaryActionRelease = false;
	ContextMenuRevision = MAX_uint64;
	ContextMenuClaimsRevision = MAX_uint64;
	bContextMenuOpen = true;
	FDIVESessionPickOps::ClearPickHover(*this);
	OnContextMenuVisibilityChanged.Broadcast(true);
	return true;
}

bool UDIVEMonitorSession::OpenContextMenuForPick(const FDIVEFocusTarget &PickTarget, const FVector2D &ScreenPosition)
{
	if (!IsSessionActive())
	{
		return false;
	}

	if (bContextMenuOpen)
	{
		CloseContextMenu();
	}

	if (PickTarget.Kind != EDIVEFocusKind::Primitive || !PickTarget.Primitive)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable = ActiveInspectable.Get();
	if (!Inspectable)
	{
		return false;
	}

	ContextMenuEntries.Reset();
	Inspectable->AppendConfiguredContextMenuEntries(PickTarget, ContextMenuEntries, EDIVEActionPresentation::Session,
	                                                GetActionHost(Inspectable));
	if (ContextMenuEntries.IsEmpty())
	{
		return false;
	}

	ContextMenuPickTarget = PickTarget;
	ContextMenuPickHit = FHitResult();
	ContextMenuScreenPosition = ScreenPosition;
	bIgnoreNextPrimaryActionRelease = false;
	ContextMenuRevision = MAX_uint64;
	ContextMenuClaimsRevision = MAX_uint64;
	bContextMenuOpen = true;
	FDIVESessionPickOps::ClearPickHover(*this);
	OnContextMenuVisibilityChanged.Broadcast(true);
	return true;
}

bool UDIVEMonitorSession::ExecuteContextMenuAction(UDIVEDeviceAction *Action, FName TargetKey, FName BindingId)
{
	if (!IsSessionActive() || !bContextMenuOpen || !Action)
	{
		return false;
	}

	const uint64 MenuGeneration = SessionGeneration;
	const FDIVEFocusTarget PickTarget = ContextMenuPickTarget;
	const FVector2D ScreenPosition = ContextMenuScreenPosition;
	const FHitResult PickHit = ContextMenuPickHit;
	CloseContextMenu();
	if (MenuGeneration != SessionGeneration || !IsSessionActive())
		return false;

	UDIVEInspectableComponent *Inspectable = ActiveInspectable.Get();
	if (!Inspectable)
	{
		return false;
	}

	const FDIVEActionContext Context = Inspectable->MakeHostActionContext(
	    GetActionHost(Inspectable), PickTarget, TargetKey, ScreenPosition, PickHit, BindingId);

	return ExecuteResolvedAction(Action, Context, true);
}

bool UDIVEMonitorSession::ExecuteResolvedAction(UDIVEDeviceAction *Action, const FDIVEActionContext &Context,
                                                const bool bSetIgnoreNextReleaseIfContinuous)
{
	if (!IsSessionActive() || bEndingSession || bEndingGesture || !Action)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable = ActiveInspectable.Get();
	if (!Inspectable)
	{
		return false;
	}

	const uint64 Generation = SessionGeneration;
	if (UDIVEContinuousDeviceAction *Continuous = Cast<UDIVEContinuousDeviceAction>(Action))
	{
		FDIVEActionResult Result;
		Result.Reason = EDIVEActionReason::InvalidRequest;
		if (!TryBeginContinuousAction(Continuous, Context, &Result))
		{
			if (Generation == SessionGeneration && IsSessionActive())
				OnOperationResult.Broadcast(Result);
			return false;
		}

		if (bSetIgnoreNextReleaseIfContinuous)
		{
			bIgnoreNextPrimaryActionRelease = true;
			bGestureLatched = true;
		}

		if (Generation == SessionGeneration && IsSessionActive())
			OnOperationResult.Broadcast(Result);
		return true;
	}

	FDIVEActionResult Result;
	Result.Reason = EDIVEActionReason::InvalidRequest;
	auto *Executor = Inspectable->GetActionExecutor();
	{
		TGuardValue<bool> Dispatch(bDispatchingAction, true);
		Result = Executor->Submit(Inspectable->PrepareAction(GetActionHost(Inspectable), Action, Context));
	}
	DrainSessionCommands();
	const bool Accepted = Result.IsAccepted();
	if (Generation == SessionGeneration && IsSessionActive())
		OnOperationResult.Broadcast(Result);
	return Accepted;
}

void UDIVEMonitorSession::CloseContextMenu()
{
	if (!bContextMenuOpen)
	{
		return;
	}

	bContextMenuOpen = false;
	ContextMenuEntries.Reset();
	ContextMenuPickTarget = FDIVEFocusTarget::MakeDeviceRoot();
	ContextMenuScreenPosition = FVector2D::ZeroVector;
	ContextMenuPickHit = FHitResult();
	OnContextMenuVisibilityChanged.Broadcast(false);
}

bool UDIVEMonitorSession::ConsumeIgnoreNextPrimaryActionRelease()
{
	if (!bIgnoreNextPrimaryActionRelease)
	{
		return false;
	}

	bIgnoreNextPrimaryActionRelease = false;
	return true;
}

bool UDIVEMonitorSession::IsIsolationActiveForTarget(const FDIVEFocusTarget &Target) const
{
	return bIsolationActive && IsolationTarget.Equals(Target);
}

bool UDIVEMonitorSession::ToggleIsolateFocused()
{
	return ToggleIsolationForTarget(FocusedTarget);
}

bool UDIVEMonitorSession::ToggleIsolationForTarget(const FDIVEFocusTarget &Target)
{
	if (!IsSessionActive())
	{
		return false;
	}

	if (bIsolationActive && IsolationTarget.Equals(Target))
	{
		FDIVESessionIsolationOps::ClearIsolation(*this);
		return true;
	}

	return FDIVESessionIsolationOps::ApplyIsolationForTarget(*this, Target);
}

void UDIVEMonitorSession::ClearIsolation()
{
	FDIVESessionIsolationOps::ClearIsolation(*this);
}

bool UDIVEMonitorSession::IsSessionGestureActive() const
{
	return ActivePhysicalDriveKind != EDIVEActivePhysicalDriveKind::None;
}

bool UDIVEMonitorSession::IsPawnPhysicalDriveActive() const
{
	return ActivePhysicalDriveKind == EDIVEActivePhysicalDriveKind::PawnDrive;
}

bool UDIVEMonitorSession::TryBeginPawnGrabAtScreenPosition(const FVector2D &ScreenPosition,
                                                           APlayerController *PlayerController)
{
	return FDIVESessionPhysicalDriveOps::TryBeginPawnGrabAtScreenPosition(*this, ScreenPosition, PlayerController);
}

void UDIVEMonitorSession::UpdateActiveInteraction(const FDIVEInteractionUpdate &Update)
{
	FDIVESessionPhysicalDriveOps::UpdateActiveInteraction(*this, Update);
}

void UDIVEMonitorSession::EndSessionGesture(bool bCommit)
{
	FDIVESessionPhysicalDriveOps::EndSessionGesture(*this, bCommit);
}

bool UDIVEMonitorSession::TryBeginContinuousAction(UDIVEContinuousDeviceAction *Action,
                                                   const FDIVEActionContext &Context, FDIVEActionResult *OutResult)
{
	if (!IsSessionActive() || bEndingSession || bEndingGesture || IsSessionGestureActive() || !Action)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable = ActiveInspectable.Get();
	if (!Inspectable)
	{
		return false;
	}

	const uint64 Generation = SessionGeneration;
	auto *Executor = Inspectable->GetActionExecutor();
	GestureExecutor = Executor;
	GestureHost = GetActionHost(Inspectable);
	ActivePhysicalDriveKind = EDIVEActivePhysicalDriveKind::ContinuousAction;
	ActivePawnPhysicalDrive.Reset();
	Executor->OnActionEvent.AddUniqueDynamic(this, &UDIVEMonitorSession::HandleGestureEvent);
	FDIVEActionResult Result;
	{
		TGuardValue<bool> Dispatch(bDispatchingAction, true);
		Result = Executor->SubmitWithReceipt(Inspectable->PrepareAction(GestureHost, Action, Context),
		                                     [&](const FDIVEActionResult &Receipt) {
			                                     GestureHandle = Receipt.Handle;
			                                     GestureExecution = Executor->GetExecution(GestureHost, GestureHandle);
		                                     });
		if (ActivePhysicalDriveKind == EDIVEActivePhysicalDriveKind::ContinuousAction)
		{
			GestureHandle = Result.Handle;
			GestureExecution = Executor->GetExecution(GestureHost, GestureHandle);
		}
	}
	if (OutResult)
		*OutResult = Result;
	if (!Result.IsAccepted() || !GestureExecution.IsValid() || GestureExecution->IsTerminal())
	{
		Executor->OnActionEvent.RemoveDynamic(this, &UDIVEMonitorSession::HandleGestureEvent);
		GestureExecutor.Reset();
		GestureExecution.Reset();
		GestureHandle = {};
		GestureHost = {};
		ActivePhysicalDriveKind = EDIVEActivePhysicalDriveKind::None;
	}
	DrainSessionCommands();
	return Result.IsAccepted() && Generation == SessionGeneration && IsSessionActive();
}
void UDIVEMonitorSession::EndSessionGestureIfAction(const UDIVEDeviceAction *Action, const bool bCommit)
{
	const auto *Execution = GestureExecution.Get();
	const auto *Strategy = Execution ? Execution->GetAction() : nullptr;
	if (Action && Strategy && Strategy->GetDefinitionSource() == Action->GetDefinitionSource())
		EndSessionGesture(bCommit);
}
void UDIVEMonitorSession::HandleGestureEvent(const FDIVEActionEvent &Event)
{
	if (Event.Context.HostOwner.Get() != this ||
	    ActivePhysicalDriveKind != EDIVEActivePhysicalDriveKind::ContinuousAction)
		return;
	auto *Executor = GestureExecutor.Get();
	if (!Executor)
		return;
	if (GestureHandle.IsSet() && GestureHandle.Sequence != Event.Result.Handle.Sequence)
		return;
	GestureHandle = Event.Result.Handle;
	GestureExecution = Executor->GetExecution(GestureHost, GestureHandle);
	if (Event.Type == EDIVEActionEventType::ValueChanged)
	{
		if (auto *Execution = GestureExecution.Get())
			OnInteractionValueChanged.Broadcast(Execution->GetAction(), Event.Context, Event.Value);
	}
	else if (Event.Type == EDIVEActionEventType::GestureEnded || Event.Type == EDIVEActionEventType::Rejected)
	{
		ActivePhysicalDriveKind = EDIVEActivePhysicalDriveKind::None;
		bGestureLatched = false;
		GestureExecution.Reset();
		GestureHandle = {};
		Executor->OnActionEvent.RemoveDynamic(this, &UDIVEMonitorSession::HandleGestureEvent);
		GestureExecutor.Reset();
		GestureHost = {};
		OnInteractionValueChanged.Broadcast(nullptr, FDIVEActionContext(), FDIVEInteractionValue());
	}
}

void UDIVEMonitorSession::NotifyInteractionValueChanged(UDIVEDeviceAction *Action, const FDIVEActionContext &Context,
                                                        const FDIVEInteractionValue &Value)
{
	OnInteractionValueChanged.Broadcast(Action, Context, Value);

	if (Action)
	{
		if (UDIVEInspectableComponent *Inspectable = ActiveInspectable.Get())
		{
			Inspectable->NotifyActionValueChanged(Action, Context, Value);
		}
	}
}

void UDIVEMonitorSession::HandleActivePawnPhysicalManualRotatePressed()
{
	FDIVESessionPhysicalDriveOps::HandleActivePawnPhysicalManualRotatePressed(*this);
}

void UDIVEMonitorSession::HandleActivePawnPhysicalManualRotateReleased()
{
	FDIVESessionPhysicalDriveOps::HandleActivePawnPhysicalManualRotateReleased(*this);
}

bool UDIVEMonitorSession::ResolvePickAtScreenPositionWithHit(const FVector2D &ScreenPosition,
                                                             APlayerController *PlayerController,
                                                             FDIVEFocusTarget &OutPickTarget, FHitResult &OutHit) const
{
	return FDIVESessionPickOps::ResolvePickAtScreenPositionWithHit(*this, ScreenPosition, PlayerController,
	                                                               OutPickTarget, OutHit);
}

bool UDIVEMonitorSession::ResolvePickAtScreenPosition(const FVector2D &ScreenPosition,
                                                      APlayerController *PlayerController,
                                                      FDIVEFocusTarget &OutPickTarget) const
{
	FHitResult UnusedHit;
	return ResolvePickAtScreenPositionWithHit(ScreenPosition, PlayerController, OutPickTarget, UnusedHit);
}

bool UDIVEMonitorSession::ExecutePrimaryActionAtScreenPosition(const FVector2D &ScreenPosition,
                                                               APlayerController *PlayerController)
{
	return FDIVESessionPickOps::ExecutePrimaryActionAtScreenPosition(*this, ScreenPosition, PlayerController);
}

void UDIVEMonitorSession::UpdatePickHover(const FVector2D &ScreenPosition, APlayerController *PlayerController)
{
	FDIVESessionPickOps::UpdatePickHover(*this, ScreenPosition, PlayerController);
}

void UDIVEMonitorSession::ClearPickHover()
{
	FDIVESessionPickOps::ClearPickHover(*this);
}

void UDIVEMonitorSession::ReleaseWidgetPointer()
{
	FDIVESessionWidgetPointerOps::Release(*this);
}

FDIVEActionHostHandle UDIVEMonitorSession::GetActionHost(UDIVEInspectableComponent *Device) const
{
	if (!IsInGameThread() || !IsSessionActive() || Device != ActiveInspectable.Get())
		return {};
	FDIVEHostCapabilities Capabilities;
	Capabilities.Flags = int32(EDIVEHostCapability::Mutate) | int32(EDIVEHostCapability::Focus) |
	                     int32(EDIVEHostCapability::Isolate) | int32(EDIVEHostCapability::Admin);
	Capabilities.InputSource = EDIVEActionInputSource::Pointer;
	return Device->GetActionExecutor()->RegisterHostWithCapabilities(const_cast<UDIVEMonitorSession *>(this),
	                                                                 Capabilities);
}

void UDIVEMonitorSession::RefreshContextMenu()
{
	if (!bContextMenuOpen)
		return;
	auto *Device = ActiveInspectable.Get();
	if (!Device || !IsValid(ContextMenuPickTarget.Primitive.Get()))
	{
		CloseContextMenu();
		return;
	}
	const uint64 Revision = Device->GetRuntimeState()->GetPresentationRevision();
	auto *Claims = GetWorld()->GetSubsystem<UDIVEResourceClaimsSubsystem>();
	const uint64 ClaimsRevision = Claims ? Claims->GetRevision() : 0;
	if (ContextMenuRevision == Revision && ContextMenuClaimsRevision == ClaimsRevision)
		return;
	ContextMenuRevision = Revision;
	ContextMenuClaimsRevision = ClaimsRevision;
	const uint64 Generation = SessionGeneration;
	TArray<FDIVEContextMenuEntry> Updated;
	Device->AppendConfiguredContextMenuEntries(ContextMenuPickTarget, Updated, EDIVEActionPresentation::Session,
	                                           GetActionHost(Device));
	if (Generation != SessionGeneration || !IsSessionActive() || !bContextMenuOpen)
		return;
	bool Changed = Updated.Num() != ContextMenuEntries.Num();
	for (int32 I = 0; !Changed && I < Updated.Num(); ++I)
	{
		const auto &A = Updated[I];
		const auto &B = ContextMenuEntries[I];
		Changed = A.Action != B.Action || A.BindingId != B.BindingId || A.TargetKey != B.TargetKey ||
		          A.bEnabled != B.bEnabled || A.bChecked != B.bChecked || A.Reason != B.Reason ||
		          !A.DisplayName.EqualTo(B.DisplayName);
	}
	if (Changed)
	{
		ContextMenuEntries = MoveTemp(Updated);
		if (ContextMenuEntries.IsEmpty())
			CloseContextMenu();
		else
			OnContextMenuVisibilityChanged.Broadcast(true);
	}
}
