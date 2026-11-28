// Copyright (c) 2026. All Rights Reserved.

#include "Session/DIVESessionPhysicalDriveOps.h"

#include "DIVEActionExecution.h"
#include "DIVEDeviceAction.h"
#include "DIVELog.h"
#include "DIVEPawnPhysicalDrive.h"
#include "DIVEPawnPhysicalDriveResolve.h"
#include "Components/PrimitiveComponent.h"
#include "DIVECameraRig.h"
#include "DIVEInspectableComponent.h"
#include "DIVEMonitorSession.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

void FDIVESessionPhysicalDriveOps::EndActivePhysicalDrive(UDIVEMonitorSession &Session, const bool bCommit)
{
	const auto Kind = Session.ActivePhysicalDriveKind;
	UObject *PawnDriveObject = Session.ActivePawnPhysicalDrive.GetObject();
	Session.ActivePhysicalDriveKind = UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::None;
	Session.ActivePawnPhysicalDrive.Reset();
	switch (Kind)
	{
	case UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::PawnDrive:
		if (PawnDriveObject)
		{
			IDIVEPawnPhysicalDrive::Execute_EndPawnPhysicalDrive(PawnDriveObject, bCommit);
		}
		break;
	case UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::ContinuousAction: {
		UDIVEInspectableComponent *Device = Session.ActiveInspectable.Get();
		DIVEActionExecution::EndContinuousAction(Session.GetWorld(), Session.ActiveInspectable.Get(),
		                                         Session.ContinuousSlot, bCommit);
		if (Device)
		{
			Device->OnActionValueChanged.RemoveDynamic(&Session,
			                                           &UDIVEMonitorSession::HandleContinuousActionValueChanged);
		}
		break;
	}
	default:
		break;
	}
}

void FDIVESessionPhysicalDriveOps::ResetPhysicalDriveState(UDIVEMonitorSession &Session)
{
	Session.ActivePhysicalDriveKind = UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::None;
	Session.ActivePawnPhysicalDrive.Reset();
	// A Begin/Update callback can request EndSession. The executor consumes the queued
	// termination after that hook returns; resetting here would discard its ownership.
	if (!Session.ContinuousSlot.IsDispatching() && !Session.ContinuousSlot.IsEnding())
	{
		Session.ContinuousSlot.Reset();
	}
	Session.bIgnoreNextPrimaryActionRelease = false;
}

namespace
{
bool PickFirstSimulatingBody(UDIVEMonitorSession &Session, const FVector2D &ScreenPosition,
                             APlayerController *PlayerController, FHitResult &OutHit)
{
	UWorld *World = Session.GetWorld();
	if (!World || !PlayerController)
	{
		return false;
	}

	FVector Origin = FVector::ZeroVector;
	FVector Direction = FVector::ZeroVector;
	if (!UGameplayStatics::DeprojectScreenToWorld(PlayerController, ScreenPosition, Origin, Direction) ||
	    Direction.IsNearlyZero())
	{
		return false;
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(DIVEPhysicalGrab), false);
	if (AActor *CameraRig = Session.GetActiveCameraRig())
	{
		QueryParams.AddIgnoredActor(CameraRig);
	}

	const FVector TraceEnd = Origin + Direction * 100000.f;
	const UDIVEInspectableComponent *Inspectable = Session.GetActiveInspectable();
	const ECollisionChannel Channel = Inspectable ? Inspectable->PickTraceChannel.GetValue() : ECC_Visibility;

	auto FindSimulating = [](const TArray<FHitResult> &Hits, FHitResult &SimulatingHit) -> bool {
		for (const FHitResult &Hit : Hits)
		{
			UPrimitiveComponent *Primitive = Hit.GetComponent();
			if (Primitive && Primitive->IsSimulatingPhysics())
			{
				SimulatingHit = Hit;
				return true;
			}
		}
		return false;
	};

	TArray<FHitResult> Hits;
	if (World->LineTraceMultiByChannel(Hits, Origin, TraceEnd, Channel, QueryParams) && FindSimulating(Hits, OutHit))
	{
		return true;
	}

	if (Hits.ContainsByPredicate([](const FHitResult &Hit) { return Hit.bBlockingHit; }))
		return false;
	// PhysicsActor and similar presets ignore Visibility. Grab those bodies too.
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_PhysicsBody);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	Hits.Reset();
	return World->LineTraceMultiByObjectType(Hits, Origin, TraceEnd, ObjectParams, QueryParams) &&
	       FindSimulating(Hits, OutHit);
}
} // namespace

bool FDIVESessionPhysicalDriveOps::TryBeginPawnGrabAtScreenPosition(UDIVEMonitorSession &Session,
                                                                    const FVector2D &ScreenPosition,
                                                                    APlayerController *PlayerController)
{
	if (!Session.IsSessionActive() || Session.bEndingSession || Session.bEndingGesture ||
	    Session.IsSessionGestureActive() || !PlayerController || PlayerController != Session.GetSessionController())
	{
		return false;
	}

	if (Session.InteractionMode != EDIVESessionInteractionMode::Physical)
	{
		return false;
	}

	FHitResult HitResult;
	if (!PickFirstSimulatingBody(Session, ScreenPosition, PlayerController, HitResult))
	{
		return false;
	}

	UPrimitiveComponent *HitComponent = HitResult.GetComponent();
	if (!HitComponent)
	{
		return false;
	}

	FDIVEPawnPhysicalDriveContext DriveContext;
	DriveContext.ScreenPosition = ScreenPosition;
	DriveContext.FocusTarget = FDIVEFocusTarget::FromPrimitive(HitComponent);
	DriveContext.HitComponent = HitComponent;
	DriveContext.PickHit = HitResult;
	if (const ADIVECameraRig *CameraRig = Session.ActiveCameraRig.Get())
	{
		DriveContext.ViewLocation = CameraRig->GetActorLocation();
		DriveContext.ViewRotation = CameraRig->GetActorRotation();
	}
	if (HitResult.bBlockingHit || !HitResult.TraceStart.Equals(HitResult.TraceEnd))
	{
		DriveContext.PickRayDir = (HitResult.TraceEnd - HitResult.TraceStart).GetSafeNormal();
	}
	if (DriveContext.PickRayDir.IsNearlyZero())
	{
		DriveContext.PickRayDir = DriveContext.ViewRotation.Vector();
	}

	if (IDIVEPawnPhysicalDrive *PawnDrive = DIVEPawnPhysicalDriveResolve::FindOnPlayerController(PlayerController))
	{
		if (UObject *PawnDriveObject = Cast<UObject>(PawnDrive))
		{
			if (IDIVEPawnPhysicalDrive::Execute_CanBeginPawnPhysicalDrive(PawnDriveObject, DriveContext) &&
			    IDIVEPawnPhysicalDrive::Execute_BeginPawnPhysicalDrive(PawnDriveObject, DriveContext))
			{
				Session.ActivePhysicalDriveKind = UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::PawnDrive;
				Session.ActivePawnPhysicalDrive = PawnDriveObject;
				return true;
			}
		}
	}

	UE_LOG(LogDIVE, Warning, TEXT("DIVE: Physical grab refused '%s'."), *GetNameSafe(HitComponent));

	return false;
}

void FDIVESessionPhysicalDriveOps::UpdateActiveInteraction(UDIVEMonitorSession &Session,
                                                           const FDIVEInteractionUpdate &Update)
{
	if (!Session.IsSessionGestureActive() || Session.bEndingGesture)
	{
		return;
	}

	switch (Session.ActivePhysicalDriveKind)
	{
	case UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::PawnDrive:
		if (!Session.ActivePawnPhysicalDrive.GetObject())
		{
			EndSessionGesture(Session, false);
		}
		break;
	case UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::ContinuousAction:
		if (UDIVEContinuousDeviceAction *Continuous = Session.ContinuousSlot.ActiveAction.Get())
		{
			DIVEActionExecution::UpdateContinuousAction(Session.GetWorld(), Session.ContinuousSlot, Update);
			if (!Continuous->IsInteractionActive())
			{
				EndSessionGesture(Session, true);
			}
		}
		else
		{
			EndSessionGesture(Session, false);
		}
		break;
	default:
		EndSessionGesture(Session, false);
		break;
	}
}

void FDIVESessionPhysicalDriveOps::EndSessionGesture(UDIVEMonitorSession &Session, const bool bCommit)
{
	if (!Session.IsSessionGestureActive() || Session.bEndingGesture)
	{
		return;
	}

	TGuardValue<bool> EndingGuard(Session.bEndingGesture, true);
	EndActivePhysicalDrive(Session, bCommit);
	ResetPhysicalDriveState(Session);
	Session.NotifyInteractionValueChanged(nullptr, FDIVEActionContext(), FDIVEInteractionValue());
}

void FDIVESessionPhysicalDriveOps::HandleActivePawnPhysicalManualRotatePressed(UDIVEMonitorSession &Session)
{
	if (!Session.IsSessionGestureActive() ||
	    Session.ActivePhysicalDriveKind != UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::PawnDrive)
	{
		return;
	}

	if (UObject *PawnDriveObject = Session.ActivePawnPhysicalDrive.GetObject())
	{
		IDIVEPawnPhysicalDrive::Execute_HandlePawnPhysicalManualRotatePressed(PawnDriveObject);
	}
}

void FDIVESessionPhysicalDriveOps::HandleActivePawnPhysicalManualRotateReleased(UDIVEMonitorSession &Session)
{
	if (!Session.IsSessionGestureActive() ||
	    Session.ActivePhysicalDriveKind != UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::PawnDrive)
	{
		return;
	}

	if (UObject *PawnDriveObject = Session.ActivePawnPhysicalDrive.GetObject())
	{
		IDIVEPawnPhysicalDrive::Execute_HandlePawnPhysicalManualRotateReleased(PawnDriveObject);
	}
}
