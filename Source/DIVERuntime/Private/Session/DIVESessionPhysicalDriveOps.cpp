// Copyright (c) 2026. All Rights Reserved.

#include "Session/DIVESessionPhysicalDriveOps.h"

#include "DIVEActionExecution.h"
#include "DIVEActionExecutor.h"
#include "DIVEDeviceAction.h"
#include "DIVELog.h"
#include "DIVEPlayerComponent.h"
#include "GameFramework/Pawn.h"
#include "DIVEPawnPhysicalDrive.h"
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
	UDIVEPlayerComponent *PawnDrive = Session.ActivePawnPhysicalDrive.Get();
	Session.ActivePhysicalDriveKind = UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::None;
	Session.ActivePawnPhysicalDrive.Reset();
	switch (Kind)
	{
	case UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::PawnDrive:
		if (PawnDrive)
		{
			PawnDrive->EndPhysicalDrive(bCommit);
		}
		break;
	case UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::ContinuousAction: {
		auto *Executor = Session.GestureExecutor.Get();
		const auto Host = Session.GestureHost;
		const auto Handle = Session.GestureHandle;
		Session.GestureExecution.Reset();
		Session.GestureHandle = {};
		Session.GestureHost = {};
		Session.GestureExecutor.Reset();
		if (Executor)
		{
			Executor->OnActionEvent.RemoveDynamic(&Session, &UDIVEMonitorSession::HandleGestureEvent);
			Executor->EndAction(Host, Handle, bCommit);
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
	Session.GestureExecution.Reset();
	Session.GestureHandle = {};
	Session.GestureHost = {};
	if (auto *Executor = Session.GestureExecutor.Get())
		Executor->OnActionEvent.RemoveDynamic(&Session, &UDIVEMonitorSession::HandleGestureEvent);
	Session.GestureExecutor.Reset();
	Session.bIgnoreNextPrimaryActionRelease = false;
	Session.bGestureLatched = false;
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

	// Monitor has one explicit feature root; do not rediscover arbitrary bool implementors.
	APawn *Pawn = PlayerController->GetPawn();
	auto *Player = Pawn ? Pawn->FindComponentByClass<UDIVEPlayerComponent>() : nullptr;
	const uint64 Generation = Session.GetSessionGeneration();
	if (Player)
	{
		const auto Result = Player->BeginPhysicalDrive(DriveContext);
		if (Result.Status == EDIVEActionStatus::Active)
		{
			if (Session.GetSessionGeneration() != Generation || !Session.IsSessionActive())
			{
				Player->EndPhysicalDrive(false);
				return false;
			}
			Session.ActivePhysicalDriveKind = UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::PawnDrive;
			Session.ActivePawnPhysicalDrive = Player;
			return true;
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
		if (!Session.ActivePawnPhysicalDrive.Get())
		{
			EndSessionGesture(Session, false);
		}
		break;
	case UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::ContinuousAction:
		if (auto *Executor = Session.GestureExecutor.Get())
		{
			{
				TGuardValue<bool> Dispatch(Session.bDispatchingAction, true);
				Executor->UpdateAction(Session.GestureHost, Session.GestureHandle, Update);
			}
			Session.DrainSessionCommands();
		}
		else
			EndSessionGesture(Session, false);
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

	if (auto *PawnDrive = Session.ActivePawnPhysicalDrive.Get())
	{
		PawnDrive->SetPhysicalManualRotate(true);
	}
}

void FDIVESessionPhysicalDriveOps::HandleActivePawnPhysicalManualRotateReleased(UDIVEMonitorSession &Session)
{
	if (!Session.IsSessionGestureActive() ||
	    Session.ActivePhysicalDriveKind != UDIVEMonitorSession::EDIVEActivePhysicalDriveKind::PawnDrive)
	{
		return;
	}

	if (auto *PawnDrive = Session.ActivePawnPhysicalDrive.Get())
	{
		PawnDrive->SetPhysicalManualRotate(false);
	}
}
