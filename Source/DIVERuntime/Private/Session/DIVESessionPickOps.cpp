// Copyright (c) 2026. All Rights Reserved.

#include "Session/DIVESessionPickOps.h"

#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/WidgetComponent.h"
#include "DIVECameraRig.h"
#include "DIVEDeviceAction.h"
#include "DIVEInspectableComponent.h"
#include "DIVEMonitorSession.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Session/DIVESessionWidgetPointerOps.h"
#include "Utils/DIVEPick.h"

void FDIVESessionPickOps::ClearHoverOverlay(UDIVEMonitorSession &Session)
{
	if (Session.HoverPresentation)
	{
		Session.HoverPresentation->DestroyComponent();
		Session.HoverPresentation = nullptr;
	}

	Session.PickHoverPrimitive.Reset();
}

bool FDIVESessionPickOps::ResolvePickAtScreenPositionWithHit(const UDIVEMonitorSession &Session,
                                                             const FVector2D &ScreenPosition,
                                                             APlayerController *PlayerController,
                                                             FDIVEFocusTarget &OutPickTarget, FHitResult &OutHit)
{
	OutPickTarget = FDIVEFocusTarget::MakeDeviceRoot();
	OutHit = FHitResult();

	if (!Session.IsSessionActive() || !PlayerController || PlayerController != Session.GetSessionController() ||
	    !Session.GetWorld())
	{
		return false;
	}

	AActor *DeviceHost = Session.ActiveDeviceHost.Get();
	UDIVEInspectableComponent *Inspectable = Session.ActiveInspectable.Get();
	if (!DeviceHost || !Inspectable)
	{
		return false;
	}

	DIVEPick::FSessionPickContext Context;
	Context.World = Session.GetWorld();
	Context.DeviceHost = DeviceHost;
	Context.Inspectable = Inspectable;
	Context.IgnoredActor = Cast<AActor>(Session.ActiveCameraRig.Get());
	Context.TraceChannel = Inspectable->PickTraceChannel;

	return DIVEPick::PickAtScreenPosition(Context, ScreenPosition, PlayerController, OutHit, OutPickTarget);
}

bool FDIVESessionPickOps::ExecutePrimaryActionAtScreenPosition(UDIVEMonitorSession &Session,
                                                               const FVector2D &ScreenPosition,
                                                               APlayerController *PlayerController)
{
	if (!Session.IsSessionActive() || Session.InteractionMode != EDIVESessionInteractionMode::Interact ||
	    !PlayerController)
	{
		return false;
	}

	if (FDIVESessionWidgetPointerOps::TryPress(Session, ScreenPosition, PlayerController))
	{
		return true;
	}

	FDIVEFocusTarget PickTarget;
	FHitResult PickHit;
	if (!ResolvePickAtScreenPositionWithHit(Session, ScreenPosition, PlayerController, PickTarget, PickHit) ||
	    PickTarget.Kind != EDIVEFocusKind::Primitive)
	{
		return false;
	}

	// Widget hits are consumed only by WidgetPointer; never run catalog primary on a panel.
	if (Cast<UWidgetComponent>(PickHit.GetComponent()))
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable = Session.ActiveInspectable.Get();
	if (!Inspectable)
	{
		return false;
	}

	UDIVEDeviceAction *PrimaryAction = nullptr;
	FName TargetKey = NAME_None;
	FName BindingId = NAME_None;
	EDIVEActionReason RefusalReason = EDIVEActionReason::InvalidAction;
	if (!Inspectable->TryResolvePrimaryAction(PickTarget, PrimaryAction, TargetKey, BindingId,
	                                          Session.GetActionHost(Inspectable), &RefusalReason) ||
	    !PrimaryAction)
	{
		FDIVEActionResult Refusal;
		Refusal.Reason = RefusalReason;
		Session.OnOperationResult.Broadcast(Refusal);
		return false;
	}

	const FDIVEActionContext Context = Inspectable->MakeHostActionContext(
	    Session.GetActionHost(Inspectable), PickTarget, TargetKey, ScreenPosition, PickHit, BindingId);

	return Session.ExecuteResolvedAction(PrimaryAction, Context, false);
}

void FDIVESessionPickOps::UpdatePickHover(UDIVEMonitorSession &Session, const FVector2D &ScreenPosition,
                                          APlayerController *PlayerController)
{
	if (!Session.IsSessionActive() || Session.InteractionMode != EDIVESessionInteractionMode::Interact ||
	    Session.bContextMenuOpen || Session.IsSessionGestureActive() || !PlayerController)
	{
		ClearPickHover(Session);
		return;
	}

	FDIVEFocusTarget PickTarget;
	FHitResult PickHit;
	const bool bHitPrimitive =
	    ResolvePickAtScreenPositionWithHit(Session, ScreenPosition, PlayerController, PickTarget, PickHit) &&
	    PickTarget.Kind == EDIVEFocusKind::Primitive;
	Session.CachedInteractPickHit = bHitPrimitive ? PickHit : FHitResult();
	Session.bHasCachedInteractPick = true;

	UDIVEInspectableComponent *Inspectable = Session.ActiveInspectable.Get();
	UPrimitiveComponent *Primitive = bHitPrimitive ? PickTarget.Primitive.Get() : nullptr;
	const bool bWidget = Primitive && Primitive->IsA(UWidgetComponent::StaticClass());
	UMaterialInterface *OverlayMaterial = nullptr;
	if (Inspectable && Primitive && Inspectable->IsPrimitiveInteractive(Primitive) && !bWidget)
	{
		OverlayMaterial = Inspectable->ResolvePickHoverOverlayMaterial(PickTarget);
	}

	if (!OverlayMaterial)
	{
		ClearHoverOverlay(Session);
		FDIVESessionWidgetPointerOps::ApplyCachedPick(Session);
		return;
	}

	if (Session.PickHoverPrimitive.Get() == Primitive)
	{
		if (Session.HoverPresentation)
			Session.HoverPresentation->SetWorldTransform(Primitive->GetComponentTransform());
		FDIVESessionWidgetPointerOps::ApplyCachedPick(Session);
		return;
	}

	ClearHoverOverlay(Session);

	if (auto *SourceMesh = Cast<UStaticMeshComponent>(Primitive))
		if (auto *Rig = Session.ActiveCameraRig.Get())
		{
			auto *Overlay = NewObject<UStaticMeshComponent>(Rig);
			Overlay->SetStaticMesh(SourceMesh->GetStaticMesh());
			Overlay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Overlay->SetOnlyOwnerSee(true);
			Overlay->SetCastShadow(false);
			Overlay->SetWorldTransform(SourceMesh->GetComponentTransform());
			for (int32 I = 0; I < SourceMesh->GetNumMaterials(); ++I)
				Overlay->SetMaterial(I, OverlayMaterial);
			Overlay->RegisterComponent();
			Session.HoverPresentation = Overlay;
		}
	Session.PickHoverPrimitive = Primitive;
	FDIVESessionWidgetPointerOps::ApplyCachedPick(Session);
}

void FDIVESessionPickOps::ClearPickHover(UDIVEMonitorSession &Session)
{
	ClearHoverOverlay(Session);
	Session.bHasCachedInteractPick = false;
	Session.CachedInteractPickHit = FHitResult();
	FDIVESessionWidgetPointerOps::ApplyCachedPick(Session);
}
