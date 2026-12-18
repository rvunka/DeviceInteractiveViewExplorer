// Copyright (c) 2026. All Rights Reserved.

#include "DIVEPlayerComponent.h"
#include "UI/DIVEPresentationText.h"
#include "DIVEMonitorPresenter.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SViewport.h"
#include "Engine/LocalPlayer.h"
#include "Misc/CoreDelegates.h"

#include "DIVEInspectableComponent.h"
#include "DIVEWorldRegistrySubsystem.h"
#include "Components/PrimitiveComponent.h"
#include "DIVEPawnPhysicalDrive.h"
#include "UObject/StrongObjectPtr.h"
#include "DIVECameraRig.h"
#include "DIVEDeviceAction.h"
#include "DIVEMonitorSession.h"
#include "Blueprint/UserWidget.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/Layout/Anchors.h"
#include "UI/DIVEContextMenuWidget.h"
#include "UI/DIVEOutlinerWidget.h"
#include "UI/DIVESessionChromeWidget.h"
#include "UI/DIVEValueReadoutWidget.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

namespace
{
constexpr float IdleLocalControlTickInterval = 0.15f;

UObject *PhysicalDriveInterfaceObject(UDIVEPawnPhysicalDriveProvider *Provider)
{
	return (Provider && Provider->Implements<UDIVEPawnPhysicalDrive>()) ? Provider : nullptr;
}
} // namespace

UDIVEPlayerComponent::UDIVEPlayerComponent()
{
	Presenter = CreateDefaultSubobject<UDIVEMonitorPresenter>(TEXT("MonitorPresenter"));
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickInterval = IdleLocalControlTickInterval;
	ValueReadoutWidgetClass = UDIVEValueReadoutWidget::StaticClass();
}

void UDIVEPlayerComponent::BeginPlay()
{
	Super::BeginPlay();
	ApplicationDeactivateHandle = FCoreDelegates::ApplicationWillDeactivateDelegate.AddUObject(
	    this, &UDIVEPlayerComponent::HandlePrimaryActionCanceled);

	if (FSlateApplication::IsInitialized())
		FocusChangingHandle = FSlateApplication::Get().OnFocusChanging().AddUObject(
		    this, &UDIVEPlayerComponent::HandleSlateFocusChanging);
	SetComponentTickEnabled(true);
	bHasLocalControlSample = false;
	BindSessionDelegates();
	RefreshLocalControlState();

	if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		if (Subsystem->IsSessionActive() && IsLocallyControlledOwner() && !bSessionPresentationActive)
		{
			HandleSessionStarted(Subsystem->GetActiveDeviceHost(), Subsystem->GetActiveInspectable());
		}
	}
}

void UDIVEPlayerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FCoreDelegates::ApplicationWillDeactivateDelegate.Remove(ApplicationDeactivateHandle);
	ApplicationDeactivateHandle.Reset();
	if (FSlateApplication::IsInitialized())
		FSlateApplication::Get().OnFocusChanging().Remove(FocusChangingHandle);
	FocusChangingHandle.Reset();
	if (auto *Session = BoundSession.Get())
		Session->EndSession(EDIVESessionEndReason::Forced);
	ClearSessionPresentation(Presenter->SessionPresentationController.Get());
	UnbindSessionDelegates();

	if (IsLocallyControlledOwner())
	{
		if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
		{
			if (Subsystem->IsSessionActive())
			{
				Subsystem->EndSession(EDIVESessionEndReason::Forced);
			}
		}

		if (APlayerController *PlayerController = GetLocalPlayerController())
		{
			ClearSessionPresentation(PlayerController);
		}
	}

	Presenter->HideContextMenu();
	Presenter->HideValueReadout();
	ShutdownPhysicalDriveProviders();

	SetComponentTickEnabled(false);
	bOrbitKeyHeld = false;
	bHasLastOrbitMousePosition = false;
	bHasLocalControlSample = false;
	Super::EndPlay(EndPlayReason);
}

void UDIVEPlayerComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                         FActorComponentTickFunction *ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	RefreshLocalControlState();

	if (!IsLocallyControlledOwner())
	{
		return;
	}

	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();

	if (bOrbitKeyHeld)
	{
		if (Subsystem && Subsystem->IsSessionGestureActive() && !Subsystem->IsPawnPhysicalDriveActive())
		{
			// Same mouse delta drives the gesture; orbiting would steal/double-apply it and desync mapping.
			bHasLastOrbitMousePosition = false;
		}
		else
		{
			ApplyOrbitFromMouseDelta();
		}
	}

	if (Subsystem && Subsystem->IsSessionGestureActive() && !Subsystem->IsPawnPhysicalDriveActive())
	{
		ApplyPrimaryActionDragFromMouse();
	}

	if (Subsystem && Subsystem->IsSessionActive() &&
	    Subsystem->GetInteractionMode() == EDIVESessionInteractionMode::Interact && !ShouldSuppressSessionInput() &&
	    !Subsystem->IsSessionGestureActive())
	{
		FVector2D ScreenPosition;
		if (TryGetCursorScreenPosition(ScreenPosition))
		{
			Subsystem->UpdatePickHover(ScreenPosition, GetLocalPlayerController());
		}
		else
		{
			Subsystem->ClearPickHover();
		}
	}
	else if (Subsystem)
	{
		Subsystem->ClearPickHover();
	}

	TStrongObjectPtr<UDIVEPawnPhysicalDriveProvider> Provider(ActivePhysicalDriveProvider);
	if (Provider)
	{
		if (PhysicalDriveHandle.IsSet())
		{
			FDIVEInteractionUpdate Frame;
			Frame.DeltaTime = DeltaTime;
			if (auto *PC = GetLocalPlayerController())
			{
				PC->GetPlayerViewPoint(Frame.ViewLocation, Frame.ViewRotation);
				if (TryGetCursorScreenPosition(Frame.ScreenPosition))
					PC->DeprojectScreenPositionToWorld(Frame.ScreenPosition.X, Frame.ScreenPosition.Y,
					                                   Frame.ViewLocation, Frame.PickRayDir);
				Provider->UpdateDrive(PhysicalDriveHandle, Frame);
			}
		}
		Provider->TickDrive(DeltaTime);
	}
	if (PhysicalDriveProvider && PhysicalDriveProvider != Provider.Get())
		PhysicalDriveProvider->TickDrive(DeltaTime);

	if (Presenter->ValueReadoutWidget)
	{
		Presenter->ValueReadoutWidget->TickAnchor();
	}

	if (Presenter->OutlinerWidget && Subsystem && Subsystem->IsSessionActive())
	{
		Presenter->OutlinerWidget->RefreshRows();
		Subsystem->RefreshContextMenu();
	}
}

void UDIVEPlayerComponent::BindSessionDelegates()
{
	if (BoundSession.Get() != GetSessionSubsystem())
		UnbindSessionDelegates();
	if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		BoundSession = Subsystem;
		Subsystem->OnOperationResult.AddUniqueDynamic(this, &UDIVEPlayerComponent::HandleOperationResult);
		Subsystem->OnSessionStarted.AddUniqueDynamic(this, &UDIVEPlayerComponent::HandleSessionStarted);
		Subsystem->OnSessionEnded.AddUniqueDynamic(this, &UDIVEPlayerComponent::HandleSessionEnded);
		Subsystem->OnInteractionModeChanged.AddUniqueDynamic(this, &UDIVEPlayerComponent::HandleInteractionModeChanged);
		Subsystem->OnContextMenuVisibilityChanged.AddUniqueDynamic(
		    this, &UDIVEPlayerComponent::HandleContextMenuVisibilityChanged);
		Subsystem->OnInteractionValueChanged.AddUniqueDynamic(this,
		                                                      &UDIVEPlayerComponent::HandleInteractionValueChanged);

		if (Subsystem->IsContextMenuOpen())
		{
			HandleContextMenuVisibilityChanged(true);
		}
	}
}

void UDIVEPlayerComponent::UnbindSessionDelegates()
{
	if (UDIVEMonitorSession *Subsystem = BoundSession.Get())
	{
		Subsystem->OnOperationResult.RemoveDynamic(this, &UDIVEPlayerComponent::HandleOperationResult);
		Subsystem->OnSessionStarted.RemoveDynamic(this, &UDIVEPlayerComponent::HandleSessionStarted);
		Subsystem->OnSessionEnded.RemoveDynamic(this, &UDIVEPlayerComponent::HandleSessionEnded);
		Subsystem->OnInteractionModeChanged.RemoveDynamic(this, &UDIVEPlayerComponent::HandleInteractionModeChanged);
		Subsystem->OnContextMenuVisibilityChanged.RemoveDynamic(
		    this, &UDIVEPlayerComponent::HandleContextMenuVisibilityChanged);
		Subsystem->OnInteractionValueChanged.RemoveDynamic(this, &UDIVEPlayerComponent::HandleInteractionValueChanged);
	}
	BoundSession.Reset();
}

void UDIVEPlayerComponent::HandleSessionStarted(AActor * /*DeviceHost*/, UDIVEInspectableComponent * /*Inspectable*/)
{
	if (!IsLocallyControlledOwner())
	{
		return;
	}

	BeginSessionPresentation();
}

void UDIVEPlayerComponent::HandleSessionEnded(EDIVESessionEndReason /*Reason*/, AActor * /*DeviceHost*/)
{
	APlayerController *PlayerController = Presenter->SessionPresentationController.Get();
	if (!PlayerController)
	{
		PlayerController = GetLocalPlayerController();
	}

	ClearSessionPresentation(PlayerController);
	bOrbitKeyHeld = false;
	bHasLastOrbitMousePosition = false;
	Presenter->HideContextMenu();
	Presenter->HideValueReadout();
}

void UDIVEPlayerComponent::RefreshLocalControlState()
{
	const bool bNowLocal = IsLocallyControlledOwner();
	if (bSessionPresentationActive && Presenter->SessionPresentationController.Get() != GetLocalPlayerController())
	{
		if (auto *Previous = UDIVEMonitorSession::ForController(Presenter->SessionPresentationController.Get()))
			Previous->EndSession(EDIVESessionEndReason::Forced);
		ClearSessionPresentation(Presenter->SessionPresentationController.Get());
		UnbindSessionDelegates();
		BindSessionDelegates();
	}
	if (!bHasLocalControlSample)
	{
		bHasLocalControlSample = true;
		bWasLocallyControlled = bNowLocal;
		if (bNowLocal)
		{
			HandleGainedLocalControl();
		}
		return;
	}

	if (bNowLocal == bWasLocallyControlled)
	{
		return;
	}

	bWasLocallyControlled = bNowLocal;
	if (bNowLocal)
	{
		HandleGainedLocalControl();
	}
	else
	{
		HandleLostLocalControl();
	}
}

void UDIVEPlayerComponent::HandleGainedLocalControl()
{
	BindSessionDelegates();
	if (PhysicalDriveProvider)
	{
		PhysicalDriveProvider->OnDriveEnded.AddUniqueDynamic(this, &UDIVEPlayerComponent::HandlePhysicalDriveEnded);
		PhysicalDriveProvider->InitializeOnPawn(GetOwner());
	}
	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	if (Subsystem && Subsystem->IsSessionActive() && !bSessionPresentationActive)
	{
		BeginSessionPresentation();
	}
}

void UDIVEPlayerComponent::HandleLostLocalControl()
{
	APlayerController *PlayerController = Presenter->SessionPresentationController.Get();
	if (!PlayerController)
	{
		PlayerController = GetLocalPlayerController();
	}

	ClearSessionPresentation(PlayerController);

	if (UDIVEMonitorSession *Subsystem = BoundSession.Get())
	{
		if (Subsystem->IsSessionActive())
		{
			Subsystem->EndSession(EDIVESessionEndReason::Forced);
		}
	}
	ShutdownPhysicalDriveProviders();
	UnbindSessionDelegates();
}

void UDIVEPlayerComponent::BeginSessionPresentation()
{
	if (bSessionPresentationActive)
	{
		return;
	}

	APlayerController *PlayerController = GetLocalPlayerController();
	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	if (!PlayerController || !Subsystem || !Subsystem->IsSessionActive())
	{
		return;
	}

	Presenter->CapturePreSessionInputState(PlayerController);
	Presenter->ApplySessionInputMode(PlayerController);
	if (Presenter->bInputLeaseRevoked || !Subsystem->IsSessionActive())
	{
		Presenter->RestorePreSessionInputState(PlayerController);
		Subsystem->EndSession(EDIVESessionEndReason::Forced);
		return;
	}

	Subsystem->ApplyCameraInputFromInspectable();
	if (bOverrideCameraSensitivity)
	{
		Subsystem->ConfigureActiveCameraInput(OrbitSensitivity, ZoomSensitivity);
	}

	bSessionPresentationActive = true;
	Presenter->SessionPresentationController = PlayerController;
	PrimaryComponentTick.TickInterval = 0.f;
	Presenter->ShowSessionChrome();
	Presenter->ShowOutliner();
}

UDIVEMonitorSession *UDIVEPlayerComponent::GetSessionSubsystem() const
{
	return UDIVEMonitorSession::ForController(GetLocalPlayerController());
}

APlayerController *UDIVEPlayerComponent::GetLocalPlayerController() const
{
	const APawn *OwnerPawn = Cast<APawn>(GetOwner());
	APlayerController *Controller = OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr;
	return Controller && Controller->IsLocalController() ? Controller : nullptr;
}

bool UDIVEPlayerComponent::IsLocallyControlledOwner() const
{
	const APawn *OwnerPawn = Cast<APawn>(GetOwner());
	return OwnerPawn && OwnerPawn->IsLocallyControlled();
}

void UDIVEPlayerComponent::RebasePrimaryCursor()
{
	bHasPrimaryCursorSample = TryGetCursorScreenPosition(PrimaryActionLastPosition);
}

void UDIVEPlayerComponent::ApplyPrimaryActionDragFromMouse()
{
	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	if (!Subsystem || !Subsystem->IsSessionGestureActive())
	{
		return;
	}

	APlayerController *PlayerController = GetLocalPlayerController();
	if (!PlayerController)
	{
		return;
	}

	FVector2D CurrentPosition;
	if (!TryGetCursorScreenPosition(CurrentPosition))
	{
		bHasPrimaryCursorSample = false;
		return;
	}

	const FVector2D Delta =
	    bHasPrimaryCursorSample ? CurrentPosition - PrimaryActionLastPosition : FVector2D::ZeroVector;
	bHasPrimaryCursorSample = true;
	PrimaryActionLastPosition = CurrentPosition;

	// Polar rotary/threaded seed from the live ray, including a still cursor after a menu start.
	FDIVEInteractionUpdate Update;
	Update.ScreenPosition = CurrentPosition;
	Update.ScreenDelta = Delta;
	Update.bHasScreenSample = true;
	Update.DeltaTime = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;

	if (const ADIVECameraRig *CameraRig = Subsystem->GetActiveCameraRig())
	{
		Update.ViewLocation = CameraRig->GetActorLocation();
		Update.ViewRotation = CameraRig->GetActorRotation();
	}

	FVector RayOrigin = FVector::ZeroVector;
	FVector RayDir = FVector::ZeroVector;
	if (PlayerController->DeprojectScreenPositionToWorld(CurrentPosition.X, CurrentPosition.Y, RayOrigin, RayDir))
	{
		Update.ViewLocation = RayOrigin;
		Update.PickRayDir = RayDir.GetSafeNormal();
	}
	else
	{
		Update.PickRayDir = Update.ViewRotation.Vector();
	}

	Subsystem->UpdateActiveInteraction(Update);
}

bool UDIVEPlayerComponent::TryGetCursorScreenPosition(FVector2D &OutScreenPosition) const
{
	if (const APlayerController *PlayerController = GetLocalPlayerController())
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

void UDIVEPlayerComponent::RoutePrimaryActionPressed(const FVector2D &ScreenPosition)
{
	if (ShouldSuppressSessionInput())
	{
		return;
	}

	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	APlayerController *PlayerController = GetLocalPlayerController();
	if (!Subsystem || !PlayerController)
	{
		return;
	}

	PrimaryActionLastPosition = ScreenPosition;

	// Gesture already active (Interact hold or Physical GRIP): click commits/ends.
	if (Presenter->SessionChromeWidget)
		Presenter->SessionChromeWidget->SetFeedback(FText::GetEmpty());
	if (Subsystem->IsSessionGestureActive())
	{
		Subsystem->HandleActivePawnPhysicalManualRotateReleased();
		Subsystem->EndSessionGesture(true);
		if (bSessionPresentationActive)
		{
			Presenter->ApplySessionInputMode(PlayerController);
		}
		return;
	}

	if (Subsystem->GetInteractionMode() == EDIVESessionInteractionMode::Physical)
	{
		if (Subsystem->TryBeginPawnGrabAtScreenPosition(ScreenPosition, PlayerController))
		{
			if (UGameViewportClient *ViewportClient = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
			{
				ViewportClient->SetMouseCaptureMode(EMouseCaptureMode::CaptureDuringMouseDown);
			}
			RebasePrimaryCursor();
		}
		return;
	}

	if (Subsystem->GetInteractionMode() == EDIVESessionInteractionMode::Interact)
	{
		Subsystem->ExecutePrimaryActionAtScreenPosition(ScreenPosition, PlayerController);
		RebasePrimaryCursor();
		return;
	}
}

void UDIVEPlayerComponent::RoutePrimaryActionReleased()
{
	if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		Subsystem->ReleaseWidgetPointer();

		if (Subsystem->ConsumeIgnoreNextPrimaryActionRelease())
		{
			RebasePrimaryCursor();
			return;
		}

		const bool bWasSessionGesture = Subsystem->IsSessionGestureActive();
		if (bWasSessionGesture)
		{
			Subsystem->HandleActivePawnPhysicalManualRotateReleased();
			Subsystem->EndSessionGesture(true);
		}

		if (bWasSessionGesture && bSessionPresentationActive)
		{
			if (APlayerController *PlayerController = GetLocalPlayerController())
			{
				Presenter->ApplySessionInputMode(PlayerController);
			}
		}
	}
}

void UDIVEPlayerComponent::RevokeInputLease(FGuid Token)
{
	if (!Token.IsValid() || Token != Presenter->InputLeaseToken)
		return;
	Presenter->bInputLeaseRevoked = true;
	if (auto *Session = GetSessionSubsystem())
		Session->EndSession(EDIVESessionEndReason::Forced);
}

void UDIVEPlayerComponent::ClearSessionPresentation(APlayerController *PlayerController)
{
	if (!bSessionPresentationActive)
	{
		return;
	}

	if (PlayerController)
	{
		if (Presenter->bHasPreservedInputState)
		{
			Presenter->RestorePreSessionInputState(PlayerController);
		}
		else
		{
			if (Presenter->bSessionAppliedInputFlags)
			{
				PlayerController->SetIgnoreLookInput(false);
				if (bIgnoreMoveInputInSession)
				{
					PlayerController->SetIgnoreMoveInput(false);
				}

				Presenter->bSessionAppliedInputFlags = false;
			}
		}
	}

	bOrbitKeyHeld = false;
	bHasLastOrbitMousePosition = false;
	Presenter->HideSessionChrome();
	Presenter->HideOutliner();
	bSessionPresentationActive = false;
	Presenter->bSessionAppliedInputFlags = false;
	Presenter->SessionPresentationController.Reset();
	PrimaryComponentTick.TickInterval = IdleLocalControlTickInterval;
}

void UDIVEPlayerComponent::ApplyOrbitFromMouseDelta()
{
	if (ShouldSuppressSessionInput())
	{
		return;
	}

	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	if (!Subsystem || !Subsystem->IsSessionActive())
	{
		return;
	}

	APlayerController *PlayerController = GetLocalPlayerController();
	if (!PlayerController)
	{
		return;
	}

	float MouseDeltaX = 0.f;
	float MouseDeltaY = 0.f;
	PlayerController->GetInputMouseDelta(MouseDeltaX, MouseDeltaY);
	if (!FMath::IsNearlyZero(MouseDeltaX) || !FMath::IsNearlyZero(MouseDeltaY))
	{
		bHasLastOrbitMousePosition = false;
		Subsystem->ApplyOrbitInput(FVector2D(MouseDeltaX, MouseDeltaY));
		return;
	}

	float MouseX = 0.f;
	float MouseY = 0.f;
	if (!PlayerController->GetMousePosition(MouseX, MouseY))
	{
		return;
	}

	const FVector2D CurrentPosition(MouseX, MouseY);
	if (!bHasLastOrbitMousePosition)
	{
		LastOrbitMousePosition = CurrentPosition;
		bHasLastOrbitMousePosition = true;
		return;
	}

	const FVector2D Delta = CurrentPosition - LastOrbitMousePosition;
	LastOrbitMousePosition = CurrentPosition;
	if (!Delta.IsNearlyZero())
	{
		Subsystem->ApplyOrbitInput(Delta);
	}
}

void UDIVEPlayerComponent::HandleOrbitPressed()
{
	if (!IsLocallyControlledOwner() || ShouldSuppressSessionInput())
	{
		return;
	}

	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	if (!Subsystem || !Subsystem->IsSessionActive())
	{
		return;
	}

	bOrbitKeyHeld = true;
	bHasLastOrbitMousePosition = false;
}

void UDIVEPlayerComponent::HandleOrbitReleased()
{
	if (!IsLocallyControlledOwner())
	{
		return;
	}

	bOrbitKeyHeld = false;
	bHasLastOrbitMousePosition = false;

	APlayerController *PlayerController = GetLocalPlayerController();
	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	if (PlayerController && Subsystem && Subsystem->IsSessionActive())
	{
		Presenter->ApplySessionInputMode(PlayerController);
	}
}

void UDIVEPlayerComponent::HandleOrbitDelta(FVector2D Delta)
{
	if (!IsLocallyControlledOwner() || bOrbitKeyHeld || ShouldSuppressSessionInput())
	{
		return;
	}

	if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		if (Subsystem->IsSessionGestureActive() && !Subsystem->IsPawnPhysicalDriveActive())
		{
			return;
		}

		if (Subsystem->IsSessionActive() && !Delta.IsNearlyZero())
		{
			Subsystem->ApplyOrbitInput(Delta);
		}
	}
}

void UDIVEPlayerComponent::HandleZoomIn()
{
	if (!IsLocallyControlledOwner() || ShouldSuppressSessionInput())
	{
		return;
	}

	if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		if (Subsystem->IsPawnPhysicalDriveActive())
		{
			AdjustPhysicalHoldDistance(1.f);
			return;
		}

		if (Subsystem->IsSessionActive() && !Subsystem->IsSessionGestureActive())
		{
			Subsystem->ApplyZoomInput(1.f);
		}
	}
}

void UDIVEPlayerComponent::HandleZoomOut()
{
	if (!IsLocallyControlledOwner() || ShouldSuppressSessionInput())
	{
		return;
	}

	if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		if (Subsystem->IsPawnPhysicalDriveActive())
		{
			AdjustPhysicalHoldDistance(-1.f);
			return;
		}

		if (Subsystem->IsSessionActive() && !Subsystem->IsSessionGestureActive())
		{
			Subsystem->ApplyZoomInput(-1.f);
		}
	}
}

void UDIVEPlayerComponent::HandlePrimaryActionPressed()
{
	if (!IsLocallyControlledOwner())
	{
		return;
	}

	if (ShouldSuppressSessionInput())
	{
		return;
	}

	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	if (!Subsystem || !Subsystem->IsSessionActive())
	{
		return;
	}

	FVector2D ScreenPosition;
	if (!TryGetCursorScreenPosition(ScreenPosition))
	{
		return;
	}

	RoutePrimaryActionPressed(ScreenPosition);
}

void UDIVEPlayerComponent::HandlePrimaryActionReleased()
{
	if (!IsLocallyControlledOwner())
	{
		return;
	}

	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	if (Subsystem && Subsystem->IsContextMenuOpen())
	{
		Subsystem->ConsumeIgnoreNextPrimaryActionRelease();
		return;
	}

	const bool bGestureActive = Subsystem && Subsystem->IsSessionGestureActive();
	if (!bGestureActive && ShouldSuppressSessionInput())
	{
		return;
	}

	RoutePrimaryActionReleased();
}

void UDIVEPlayerComponent::HandlePrimaryActionCanceled()
{
	bHasPrimaryCursorSample = false;
	if (auto *Session = GetSessionSubsystem())
	{
		Session->ReleaseWidgetPointer();
		Session->ConsumeIgnoreNextPrimaryActionRelease();
		Session->HandleActivePawnPhysicalManualRotateReleased();
		Session->EndSessionGesture(false);
	}
	bOrbitKeyHeld = false;
	bHasLastOrbitMousePosition = false;
}

void UDIVEPlayerComponent::HandleManualRotatePressed()
{
	if (!IsLocallyControlledOwner() || ShouldSuppressSessionInput())
	{
		return;
	}

	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	if (!Subsystem || !Subsystem->IsPawnPhysicalDriveActive())
	{
		return;
	}

	Subsystem->HandleActivePawnPhysicalManualRotatePressed();
}

void UDIVEPlayerComponent::HandleManualRotateReleased()
{
	if (!IsLocallyControlledOwner())
	{
		return;
	}

	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	if (!Subsystem)
	{
		return;
	}

	if (Subsystem->IsPawnPhysicalDriveActive())
	{
		Subsystem->HandleActivePawnPhysicalManualRotateReleased();
	}
}

void UDIVEPlayerComponent::HandleFocusUnderCursor()
{
	if (!IsLocallyControlledOwner() || ShouldSuppressSessionInput())
	{
		return;
	}

	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	APlayerController *PlayerController = GetLocalPlayerController();
	if (!Subsystem || !Subsystem->IsSessionActive() || !PlayerController)
	{
		return;
	}

	FVector2D ScreenPosition;
	if (!TryGetCursorScreenPosition(ScreenPosition))
	{
		return;
	}

	if (Subsystem->FocusAtScreenPosition(ScreenPosition, PlayerController))
	{
		Presenter->ApplySessionInputMode(PlayerController);
	}
}

EDIVESessionInteractionMode UDIVEPlayerComponent::GetInteractionMode() const
{
	if (const UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		return Subsystem->GetInteractionMode();
	}

	return EDIVESessionInteractionMode::Interact;
}

void UDIVEPlayerComponent::ReapplySessionInputMode()
{
	if (!IsLocallyControlledOwner() || !bSessionPresentationActive)
	{
		return;
	}

	if (APlayerController *PlayerController = GetLocalPlayerController())
	{
		Presenter->ApplySessionInputMode(PlayerController);
	}
}

void UDIVEPlayerComponent::HandleInteractionModeChanged(EDIVESessionInteractionMode NewMode)
{
	if (!IsLocallyControlledOwner())
	{
		return;
	}

	Presenter->UpdateSessionChromeMode(NewMode);
}

void UDIVEPlayerComponent::SetInteractionMode(EDIVESessionInteractionMode NewMode)
{
	if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		Subsystem->SetInteractionMode(NewMode);
	}
}

void UDIVEPlayerComponent::HandleCycleInteractionMode()
{
	if (!IsLocallyControlledOwner() || ShouldSuppressSessionInput())
	{
		return;
	}

	const EDIVESessionInteractionMode CurrentMode = GetInteractionMode();
	SetInteractionMode(CurrentMode == EDIVESessionInteractionMode::Interact ? EDIVESessionInteractionMode::Physical
	                                                                        : EDIVESessionInteractionMode::Interact);
}

void UDIVEPlayerComponent::HandleNavigateBack()
{
	if (!IsLocallyControlledOwner() || ShouldSuppressSessionInput())
	{
		return;
	}

	if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		if (Subsystem->IsSessionActive())
		{
			Subsystem->NavigateBack();
		}
	}
}

void UDIVEPlayerComponent::HandleExitSession()
{
	if (!IsLocallyControlledOwner() || IsTextInputFocused())
	{
		return;
	}

	if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		if (Subsystem->IsSessionActive())
		{
			Subsystem->EndSession();
		}
	}
}

void UDIVEPlayerComponent::HandleToggleIsolate()
{
	if (!IsLocallyControlledOwner() || ShouldSuppressSessionInput())
	{
		return;
	}

	if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		if (Subsystem->IsSessionActive())
		{
			Subsystem->ToggleIsolateFocused();
		}
	}
}

void UDIVEPlayerComponent::HandleSlateFocusChanging(const FFocusEvent &Event, const FWeakWidgetPath &,
                                                    const TSharedPtr<SWidget> &, const FWidgetPath &,
                                                    const TSharedPtr<SWidget> &NewWidget)
{
	auto *PC = GetLocalPlayerController();
	auto *Local = PC ? PC->GetLocalPlayer() : nullptr;
	const auto User = Local ? Local->GetSlateUser() : nullptr;
	if (!User || User->GetUserIndex() != Event.GetUser())
		return;
	auto *Session = GetSessionSubsystem();
	if (!Session || (!Session->IsSessionGestureActive() && !Session->HasWidgetPointerCapture() && !bOrbitKeyHeld))
		return;
	auto *Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	auto Widget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
	if (!Widget.IsValid() || NewWidget.Get() != Widget.Get())
		HandlePrimaryActionCanceled();
}

bool UDIVEPlayerComponent::IsTextInputFocused() const
{
	if (FSlateApplication::IsInitialized())
		if (auto *PC = GetLocalPlayerController())
			if (auto *Local = PC->GetLocalPlayer())
				if (auto User = Local->GetSlateUser())
					if (auto Focused = FSlateApplication::Get().GetUserFocusedWidget(User->GetUserIndex()))
						if (Focused->GetTypeAsString().Contains(TEXT("EditableText")))
							return true;
	return false;
}

bool UDIVEPlayerComponent::ShouldSuppressSessionInput() const
{
	if (Presenter->bInputLeaseRevoked)
		return true;
	if (IsTextInputFocused())
		return true;
	const UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	if (Subsystem && Subsystem->IsContextMenuOpen())
	{
		return true;
	}

	return (Presenter->OutlinerWidget && Presenter->OutlinerWidget->IsCursorOverPanel()) ||
	       (Presenter->SessionChromeWidget && Presenter->SessionChromeWidget->IsCursorOverPanel());
}

void UDIVEPlayerComponent::HandleContextMenuRequested()
{
	if (!IsLocallyControlledOwner())
	{
		return;
	}

	if (Presenter->OutlinerWidget && Presenter->OutlinerWidget->IsCursorOverPanel())
	{
		return;
	}

	UDIVEMonitorSession *Subsystem = GetSessionSubsystem();
	APlayerController *PlayerController = GetLocalPlayerController();
	if (!Subsystem || !Subsystem->IsSessionActive() || !PlayerController)
	{
		return;
	}

	FVector2D ScreenPosition;
	if (!TryGetCursorScreenPosition(ScreenPosition))
	{
		return;
	}

	if (!Subsystem->OpenContextMenuAtScreenPosition(ScreenPosition, PlayerController))
	{
		return;
	}

	bOrbitKeyHeld = false;
	bHasLastOrbitMousePosition = false;

	if (Subsystem->IsSessionGestureActive())
	{
		Subsystem->HandleActivePawnPhysicalManualRotateReleased();
		Subsystem->EndSessionGesture(false);
	}
}

#if WITH_EDITOR
EDataValidationResult UDIVEPlayerComponent::IsDataValid(FDataValidationContext &Context) const
{
	EDataValidationResult Result = EDataValidationResult::Valid;

	AActor *Owner = GetOwner();
	if (!Owner)
	{
		return Result;
	}

	if (!Owner->IsA<APawn>())
	{
		Context.AddError(
		    FText::FromString(TEXT("DIVE Player must be owned by an APawn (locally controlled player character).")));
		Result = EDataValidationResult::Invalid;
	}

	TArray<UDIVEPlayerComponent *> Roots;
	Owner->GetComponents<UDIVEPlayerComponent>(Roots);
	if (Roots.Num() > 1)
	{
		Context.AddError(
		    FText::FromString(TEXT("Multiple DIVE Player components on the same actor — keep a single DIVE Player.")));
		Result = EDataValidationResult::Invalid;
	}

	if (AcquireInputLease.IsBound() != ReleaseInputLease.IsBound())
	{
		Context.AddError(
		    FText::FromString(TEXT("DIVE InputPolicy: bind both AcquireInputLease and ReleaseInputLease")));
		Result = EDataValidationResult::Invalid;
	}
	if (PhysicalDriveProvider)
	{
		FString Error;
		const auto Reason = PhysicalDriveProvider->ValidateSetup(Owner, Error);
		if (Reason != EDIVEActionReason::None)
		{
			const auto Message = FText::FromString(
			    StaticEnum<EDIVEActionReason>()->GetNameStringByValue(int64(Reason)) + TEXT(": ") + Error);
			if (Reason == EDIVEActionReason::MissingBackend)
				Context.AddWarning(Message);
			else
			{
				Context.AddError(Message);
				Result = EDataValidationResult::Invalid;
			}
		}
	}

	return Result;
}
#endif

void UDIVEPlayerComponent::HandleContextMenuVisibilityChanged(const bool bIsOpen)
{
	if (!IsLocallyControlledOwner())
	{
		return;
	}

	if (bIsOpen)
	{
		Presenter->ShowContextMenu();
	}
	else
	{
		Presenter->HideContextMenu();
	}
}

void UDIVEPlayerComponent::HandleContextMenuEntrySelected(UDIVEDeviceAction *Action, FName TargetKey, FName BindingId)
{
	if (Presenter->SessionChromeWidget)
		Presenter->SessionChromeWidget->SetFeedback(FText::GetEmpty());
	if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		if (Subsystem->ExecuteContextMenuAction(Action, TargetKey, BindingId) && Subsystem->IsSessionGestureActive() &&
		    !Presenter->bInputLeaseRevoked)
		{
			RebasePrimaryCursor();
			if (auto *PC = GetLocalPlayerController())
				if (auto *Local = PC->GetLocalPlayer())
					if (auto User = Local->GetSlateUser(); User && FSlateApplication::IsInitialized())
						FSlateApplication::Get().SetUserFocusToGameViewport(User->GetUserIndex());
		}
	}
}

void UDIVEPlayerComponent::HandleContextMenuDismissed()
{
	if (UDIVEMonitorSession *Subsystem = GetSessionSubsystem())
	{
		Subsystem->CloseContextMenu();
	}
}

void UDIVEPlayerComponent::HandleInteractionValueChanged(UDIVEDeviceAction *Action, const FDIVEActionContext &Context,
                                                         const FDIVEInteractionValue &Value)
{
	if (!IsLocallyControlledOwner())
	{
		return;
	}

	if (!Action)
	{
		if (Presenter->ValueReadoutWidget)
		{
			Presenter->ValueReadoutWidget->ClearReadout();
		}
		return;
	}

	Presenter->EnsureValueReadoutWidget();
	if (Presenter->ValueReadoutWidget)
	{
		Presenter->ValueReadoutWidget->SetWorldAnchor(Context.Target.Get());
		Presenter->ValueReadoutWidget->SetReadout(Action->GetResolvedDisplayName(), Value);
	}
}

void UDIVEPlayerComponent::ShutdownPhysicalDriveProviders()
{
	TGuardValue<bool> ShuttingDown(bBeginningPhysicalDrive, true);
	TStrongObjectPtr<UDIVEPawnPhysicalDriveProvider> Provider(ActivePhysicalDriveProvider);
	EndPhysicalDrive(false);
	if (Provider)
		Provider->ShutdownOnPawn();
	if (PhysicalDriveProvider && PhysicalDriveProvider != Provider.Get())
		PhysicalDriveProvider->ShutdownOnPawn();
}

FDIVEDriveResult UDIVEPlayerComponent::BeginPhysicalDrive(const FDIVEPawnPhysicalDriveContext &Context)
{
	FDIVEDriveResult Result;
	if (bBeginningPhysicalDrive || PhysicalDriveHandle.IsSet())
		Result.Reason = bBeginningPhysicalDrive ? EDIVEActionReason::ReentrantCommand : EDIVEActionReason::Busy;
	else if (PhysicalDriveProvider)
	{
		TGuardValue<bool> Beginning(bBeginningPhysicalDrive, true);
		ActivePhysicalDriveProvider = PhysicalDriveProvider;
		ActivePhysicalDriveProvider->OnDriveEnded.AddUniqueDynamic(this,
		                                                           &UDIVEPlayerComponent::HandlePhysicalDriveEnded);
		Result = ActivePhysicalDriveProvider->BeginDrive(Context);
		if (Result.Status == EDIVEActionStatus::Active)
			PhysicalDriveHandle = Result.Handle;
		else
			ActivePhysicalDriveProvider = nullptr;
	}
	FDIVEActionResult Feedback;
	Feedback.Status = Result.Status;
	Feedback.Reason = Result.Reason;
	if (auto *Session = GetSessionSubsystem())
		Session->OnOperationResult.Broadcast(Feedback);
	return Result;
}
FDIVEDriveResult UDIVEPlayerComponent::EndPhysicalDrive(const bool bCommit)
{
	const auto Handle = PhysicalDriveHandle;
	FDIVEDriveResult Result;
	if (ActivePhysicalDriveProvider)
		Result = ActivePhysicalDriveProvider->EndDrive(Handle, bCommit);
	// An End callback may already have installed a successor drive.
	if (PhysicalDriveHandle.Matches(Handle))
	{
		PhysicalDriveHandle = {};
		ActivePhysicalDriveProvider = nullptr;
	}
	return Result;
}
void UDIVEPlayerComponent::SetPhysicalManualRotate(const bool bPressed)
{
	if (UObject *DriveObject = PhysicalDriveInterfaceObject(ActivePhysicalDriveProvider))
	{
		if (bPressed)
			IDIVEPawnPhysicalDrive::Execute_HandlePawnPhysicalManualRotatePressed(DriveObject);
		else
			IDIVEPawnPhysicalDrive::Execute_HandlePawnPhysicalManualRotateReleased(DriveObject);
	}
}
void UDIVEPlayerComponent::AdjustPhysicalHoldDistance(const float WheelDelta)
{
	if (UObject *DriveObject = PhysicalDriveInterfaceObject(ActivePhysicalDriveProvider))
		IDIVEPawnPhysicalDrive::Execute_HandlePawnPhysicalGrabHoldDistanceScroll(DriveObject, WheelDelta);
}
FGuid UDIVEPlayerComponent::GetInputLeaseToken() const
{
	return Presenter->InputLeaseToken;
}

void UDIVEPlayerComponent::HandlePhysicalDriveEnded(const FDIVEDriveResult &Result)
{
	if (!PhysicalDriveHandle.Matches(Result.Handle))
		return;
	PhysicalDriveHandle = {};
	ActivePhysicalDriveProvider = nullptr;
	if (auto *Session = BoundSession.Get())
		if (Session->IsPawnPhysicalDriveActive())
			Session->EndSessionGesture(false);
}

APlayerController *UDIVEPlayerComponent::GetOwningPlayerController() const
{
	return GetLocalPlayerController();
}

bool UDIVEPlayerComponent::HandleInspectUnderCursor()
{
	auto *PC = GetLocalPlayerController();
	auto *World = GetWorld();
	if (!PC || !World || !IsLocallyControlledOwner())
		return false;
	FHitResult Hit;
	if (PC->bShowMouseCursor)
		PC->GetHitResultUnderCursor(ECC_Visibility, true, Hit);
	else
	{
		FVector Location;
		FRotator Rotation;
		PC->GetPlayerViewPoint(Location, Rotation);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(DIVEInspect), true, GetOwner());
		World->LineTraceSingleByChannel(Hit, Location, Location + Rotation.Vector() * 10000.f, ECC_Visibility, Query);
	}
	auto *Primitive = Hit.GetComponent();
	if (!Primitive)
		return false;
	FDIVERegisteredPart Part;
	UDIVEInspectableComponent *Device = nullptr;
	if (auto *Registry = World->GetSubsystem<UDIVEWorldRegistrySubsystem>();
	    Registry && Registry->Find(Primitive, Part))
		Device = Part.Device.Get();
	if (!Device && Hit.GetActor())
		Device = Hit.GetActor()->FindComponentByClass<UDIVEInspectableComponent>();
	return Device && Device->RequestInspection(PC, FDIVESessionParams());
}

void UDIVEPlayerComponent::HandleOperationResult(const FDIVEActionResult &Result)
{
	if (IsLocallyControlledOwner() && bSessionPresentationActive && Presenter->SessionChromeWidget)
		Presenter->SessionChromeWidget->SetFeedback(DIVEPresentationText::Reason(Result.Reason));
}
