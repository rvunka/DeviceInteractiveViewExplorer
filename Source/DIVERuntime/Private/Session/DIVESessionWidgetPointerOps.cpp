// Copyright (c) 2026. All Rights Reserved.

#include "Session/DIVESessionWidgetPointerOps.h"
#include "Session/DIVEWidgetPointerComponent.h"

#include "Components/WidgetComponent.h"
#include "Components/WidgetInteractionComponent.h"
#include "DIVECameraRig.h"
#include "DIVEMonitorSession.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "UObject/StrongObjectPtr.h"
#include "Session/DIVESessionPickOps.h"

UWidgetInteractionComponent *FDIVESessionWidgetPointerOps::GetOrCreate(UDIVEMonitorSession &Session)
{
	if (UWidgetInteractionComponent *Existing = Session.WidgetPointer.Get())
	{
		return Existing;
	}

	ADIVECameraRig *CameraRig = Session.ActiveCameraRig.Get();
	if (!CameraRig)
	{
		return nullptr;
	}

	UWidgetInteractionComponent *Created = NewObject<UDIVEWidgetPointerComponent>(CameraRig);
	if (!Created)
	{
		return nullptr;
	}

	static int32 NextVirtualUser = 1;
	Created->VirtualUserIndex = NextVirtualUser++;
	Created->PointerIndex = 0;
	Created->InteractionSource = EWidgetInteractionSource::Custom;
	Created->bShowDebug = false;
	if (USceneComponent *Root = CameraRig->GetRootComponent())
	{
		Created->SetupAttachment(Root);
	}
	Created->RegisterComponent();

	Session.WidgetPointer = Created;
	return Created;
}

void FDIVESessionWidgetPointerOps::EnsureOnCameraRig(UDIVEMonitorSession &Session)
{
	GetOrCreate(Session);
}

void FDIVESessionWidgetPointerOps::Teardown(UDIVEMonitorSession &Session)
{
	Release(Session);

	if (UWidgetInteractionComponent *Pointer = Session.WidgetPointer.Get())
	{
		Pointer->DestroyComponent();
	}

	Session.WidgetPointer.Reset();
}

void FDIVESessionWidgetPointerOps::ApplyCachedPick(UDIVEMonitorSession &Session)
{
	if (Session.bWidgetPointerPressed && !Session.PressedWidget.IsValid())
		Release(Session);
	const UWidgetComponent *Widget =
	    Session.bHasCachedInteractPick ? Cast<UWidgetComponent>(Session.CachedInteractPickHit.GetComponent()) : nullptr;
	if (!Widget)
	{
		if (UWidgetInteractionComponent *Pointer = Session.WidgetPointer.Get())
		{
			Pointer->SetCustomHitResult(FHitResult());
		}
		return;
	}

	if (UWidgetInteractionComponent *Pointer = GetOrCreate(Session))
	{
		Pointer->SetCustomHitResult(Session.CachedInteractPickHit);
	}
}

bool FDIVESessionWidgetPointerOps::TryPress(UDIVEMonitorSession &Session, const FVector2D &ScreenPosition,
                                            APlayerController *PlayerController)
{
	if (Session.bDispatchingPointer || Session.bWidgetPointerPressed || !Session.IsSessionActive() ||
	    Session.GetInteractionMode() != EDIVESessionInteractionMode::Interact || Session.IsContextMenuOpen() ||
	    Session.IsSessionGestureActive() || !PlayerController || PlayerController != Session.GetSessionController())
	{
		return false;
	}

	FDIVEFocusTarget PickTarget;
	FHitResult PickHit;
	if (!FDIVESessionPickOps::ResolvePickAtScreenPositionWithHit(Session, ScreenPosition, PlayerController, PickTarget,
	                                                             PickHit) ||
	    !Cast<UWidgetComponent>(PickHit.GetComponent()))
	{
		return false;
	}

	UWidgetInteractionComponent *Pointer = GetOrCreate(Session);
	if (!Pointer)
	{
		return false;
	}

	TStrongObjectPtr<UWidgetInteractionComponent> PointerLifetime(Pointer);
	const auto Generation = Session.SessionGeneration;
	Pointer->SetCustomHitResult(PickHit);
	{
		// RefreshPath dispatches hover callbacks, which can close or replace the session.
		TGuardValue<bool> Dispatch(Session.bDispatchingPointer, true);
		CastChecked<UDIVEWidgetPointerComponent>(Pointer)->RefreshPath();
	}
	Session.DrainSessionCommands();
	if (Session.SessionGeneration != Generation || !Session.IsSessionActive() ||
	    Session.GetInteractionMode() != EDIVESessionInteractionMode::Interact ||
	    Session.WidgetPointer.Get() != Pointer || !IsValid(PickHit.GetComponent()) || Session.IsContextMenuOpen() ||
	    Session.IsSessionGestureActive())
		return true; // The widget consumed this input; do not fall through to a catalog action.
	Session.PressedWidget = Cast<UWidgetComponent>(PickHit.GetComponent());
	Session.bWidgetPointerPressed = true;
	{
		TGuardValue<bool> Dispatch(Session.bDispatchingPointer, true);
		Pointer->PressPointerKey(EKeys::LeftMouseButton);
	}
	Session.DrainSessionCommands();
	if (Session.bPendingPointerRelease || !Session.PressedWidget.IsValid() || Session.SessionGeneration != Generation ||
	    !Session.IsSessionActive())
		Release(Session);
	return true;
}

void FDIVESessionWidgetPointerOps::Release(UDIVEMonitorSession &Session)
{
	if (Session.bDispatchingPointer)
	{
		Session.bPendingPointerRelease = true;
		return;
	}
	Session.bPendingPointerRelease = false;
	if (!Session.bWidgetPointerPressed)
		return;
	Session.bWidgetPointerPressed = false;
	Session.PressedWidget.Reset();
	if (auto *Pointer = Session.WidgetPointer.Get())
	{
		TStrongObjectPtr<UWidgetInteractionComponent> KeepAlive(Pointer);
		TGuardValue<bool> Dispatch(Session.bDispatchingPointer, true);
		Pointer->ReleasePointerKey(EKeys::LeftMouseButton);
	}
	Session.DrainSessionCommands();
}
