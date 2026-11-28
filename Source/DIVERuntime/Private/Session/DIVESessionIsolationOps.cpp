// Copyright (c) 2026. All Rights Reserved.

#include "Session/DIVESessionIsolationOps.h"

#include "Components/MeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DIVEConvention.h"
#include "DIVEHierarchy.h"
#include "DIVEInspectableComponent.h"
#include "DIVEMonitorSession.h"
#include "GameFramework/PlayerController.h"
#include "Session/DIVESessionPickOps.h"

namespace
{
bool IsStashedPrimitive(const UPrimitiveComponent *Primitive)
{
	return Primitive && !DIVE::kStashComponentTag.IsNone() && Primitive->ComponentHasTag(DIVE::kStashComponentTag);
}

} // namespace

void FDIVESessionIsolationOps::ClearIsolation(UDIVEMonitorSession &Session)
{
	if (!Session.bIsolationActive)
	{
		return;
	}

	FDIVESessionPickOps::ClearPickHover(Session);

	if (APlayerController *Controller = Session.GetSessionController())
		for (const auto &Record : Session.IsolatedHiddenPrimitives)
			if (!Record.bWasHiddenInView)
				Controller->HiddenPrimitiveComponents.Remove(Record.Primitive);

	Session.IsolatedHiddenPrimitives.Reset();
	Session.bIsolationActive = false;
	Session.IsolationTarget = FDIVEFocusTarget::MakeDeviceRoot();
}

bool FDIVESessionIsolationOps::ApplyIsolationForTarget(UDIVEMonitorSession &Session, const FDIVEFocusTarget &Target)
{
	if (!Session.IsSessionActive() || Target.Kind == EDIVEFocusKind::DeviceRoot || !Target.IsValidFocus())
	{
		return false;
	}

	FDIVESessionPickOps::ClearPickHover(Session);

	TArray<UPrimitiveComponent *> VisiblePrimitives;
	CollectIsolationVisiblePrimitives(Session, Target, VisiblePrimitives);
	if (VisiblePrimitives.IsEmpty())
	{
		return false;
	}

	TArray<UPrimitiveComponent *> DevicePrimitives;
	DIVE::CollectDevicePrimitives(Session.ActiveDeviceHost.Get(), DevicePrimitives);

	TSet<UPrimitiveComponent *> VisibleSet(VisiblePrimitives);
	TSet<UPrimitiveComponent *> ShouldHide;
	for (UPrimitiveComponent *Primitive : DevicePrimitives)
	{
		if (Primitive && !VisibleSet.Contains(Primitive) && !IsStashedPrimitive(Primitive))
		{
			ShouldHide.Add(Primitive);
		}
	}

	APlayerController *Controller = Session.GetSessionController();
	if (!Controller)
		return false;
	TMap<UPrimitiveComponent *, bool> PreviouslyHiddenWasState;
	for (const auto &Record : Session.IsolatedHiddenPrimitives)
		if (auto *Primitive = Record.Primitive.Get())
		{
			PreviouslyHiddenWasState.Add(Primitive, Record.bWasHiddenInView);
			if (!ShouldHide.Contains(Primitive) && !Record.bWasHiddenInView)
				Controller->HiddenPrimitiveComponents.Remove(Primitive);
		}
	Session.IsolatedHiddenPrimitives.Reset();
	for (UPrimitiveComponent *Primitive : ShouldHide)
	{
		const bool *Previous = PreviouslyHiddenWasState.Find(Primitive);
		UDIVEMonitorSession::FIsolatedPrimitiveRecord Record;
		Record.Primitive = Primitive;
		Record.bWasHiddenInView = Previous ? *Previous : Controller->HiddenPrimitiveComponents.Contains(Primitive);
		Controller->HiddenPrimitiveComponents.AddUnique(Primitive);
		Session.IsolatedHiddenPrimitives.Add(Record);
	}

	Session.bIsolationActive = !Session.IsolatedHiddenPrimitives.IsEmpty();
	if (Session.bIsolationActive)
	{
		Session.IsolationTarget = Target;
	}
	else
	{
		Session.IsolationTarget = FDIVEFocusTarget::MakeDeviceRoot();
	}

	return Session.bIsolationActive;
}

void FDIVESessionIsolationOps::CollectIsolationVisiblePrimitives(const UDIVEMonitorSession &Session,
                                                                 const FDIVEFocusTarget &Target,
                                                                 TArray<UPrimitiveComponent *> &OutVisible)
{
	AActor *DeviceHost = Session.ActiveDeviceHost.Get();
	if (!DeviceHost)
	{
		return;
	}

	auto AddAncestorPrimitives = [DeviceHost, &OutVisible](USceneComponent *StartComponent) {
		for (USceneComponent *Current = StartComponent; Current; Current = Current->GetAttachParent())
		{
			if (UPrimitiveComponent *Primitive = Cast<UPrimitiveComponent>(Current))
			{
				OutVisible.AddUnique(Primitive);
			}

			if (Current->GetOwner() == DeviceHost && Current == DeviceHost->GetRootComponent())
			{
				break;
			}
		}
	};

	if (Target.Kind == EDIVEFocusKind::Primitive && Target.Primitive)
	{
		UPrimitiveComponent *Primitive = Target.Primitive.Get();
		AddAncestorPrimitives(Primitive);
		DIVE::CollectAttachedPrimitives(Primitive, OutVisible);

		const UDIVEInspectableComponent *Inspectable = Session.ActiveInspectable.Get();
		if (Inspectable && Inspectable->IsPickProxyPrimitive(Primitive))
		{
			TArray<UPrimitiveComponent *> DevicePrimitives;
			DIVE::CollectDevicePrimitives(DeviceHost, DevicePrimitives);
			for (UPrimitiveComponent *DevicePrimitive : DevicePrimitives)
			{
				if (Cast<UMeshComponent>(DevicePrimitive))
				{
					OutVisible.AddUnique(DevicePrimitive);
				}
			}
		}
	}
	else if (Target.Kind == EDIVEFocusKind::Anchor && Target.Anchor)
	{
		DIVE::CollectAttachedPrimitives(Target.Anchor.Get(), OutVisible);
		AddAncestorPrimitives(Target.Anchor.Get());
	}
}
