// Copyright (c) 2026. All Rights Reserved.

#include "DIVEDisassembly.h"

#include "Actions/DIVEBuiltInActions.h"
#include "DIVEConvention.h"
#include "DIVEHierarchy.h"
#include "DIVEInspectableComponent.h"
#include "DIVEDeviceRuntimeState.h"
#include "Components/MeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "Templates/Function.h"

namespace DIVEDisassembly
{
namespace
{
void AddQueryMatches(const UDIVEInspectableComponent *Inspectable, const FDIVETargetQuery &Query,
                     TArray<UPrimitiveComponent *> &OutMatches)
{
	if (!Inspectable)
	{
		return;
	}

	TArray<UPrimitiveComponent *> Matches;
	Inspectable->CollectPrimitivesMatchingQueryUnfiltered(Query, Matches);
	for (UPrimitiveComponent *Primitive : Matches)
	{
		OutMatches.AddUnique(Primitive);
	}
}

UPrimitiveComponent *ResolveBindingRoot(const UDIVEInspectableComponent *Inspectable, AActor *DeviceHost,
                                        const FDIVEActionBinding *Binding, const TArray<UPrimitiveComponent *> &Matches)
{
	if (const auto *State = Inspectable->FindRuntimeState())
		if (const auto *Topology = State->GetTopology())
		{
			const auto *Root = Topology->DemountRoots.Find(Binding->BindingId);
			return Root ? Root->Get() : nullptr;
		}
	if (Binding->Root.IsEmpty())
		return Matches.Num() == 1 ? Matches[0] : nullptr;
	TArray<UPrimitiveComponent *> Roots;
	Inspectable->CollectPrimitivesMatchingQueryUnfiltered(Binding->Root, Roots);
	return Roots.Num() == 1 && Matches.Contains(Roots[0]) ? Roots[0] : nullptr;
}

void ReparentLeftoverIndependent(UPrimitiveComponent *Root, AActor *DeviceHost,
                                 const TSet<UPrimitiveComponent *> &Independent)
{
	if (!Root || !DeviceHost)
	{
		return;
	}

	USceneComponent *NewParent = Root->GetAttachParent();
	if (!NewParent)
	{
		NewParent = DeviceHost->GetRootComponent();
	}
	if (!NewParent)
	{
		return;
	}

	TArray<UPrimitiveComponent *> Subtree;
	DIVE::CollectAttachedPrimitives(Root, Subtree);

	for (UPrimitiveComponent *Primitive : Subtree)
	{
		if (!Primitive || Primitive == Root || !Independent.Contains(Primitive))
		{
			continue;
		}

		// Only reparent leftover that are still children of Root (or deeper).
		bool bUnderRoot = false;
		for (USceneComponent *Walk = Primitive->GetAttachParent(); Walk; Walk = Walk->GetAttachParent())
		{
			if (Walk == Root)
			{
				bUnderRoot = true;
				break;
			}
		}
		if (!bUnderRoot)
		{
			continue;
		}

		Primitive->AttachToComponent(NewParent, FAttachmentTransformRules::KeepWorldTransform);
	}
}
} // namespace

const FDIVEActionBinding *FindOwningBinding(const UDIVEInspectableComponent *Inspectable,
                                            const UDIVEDeviceAction *Action)
{
	if (!Inspectable || !Action)
	{
		return nullptr;
	}
	Action = Action->GetDefinitionSource();
	if (!IsValid(Action))
		return nullptr;

	TArray<const FDIVEActionBinding *> Authored;
	Inspectable->GatherAuthoredBindings(Authored);
	for (const FDIVEActionBinding *Binding : Authored)
	{
		if (!Binding)
		{
			continue;
		}

		for (const TObjectPtr<UDIVEDeviceAction> &Candidate : Binding->Actions)
		{
			if (Candidate.Get() == Action)
			{
				return Binding;
			}
		}
	}

	return nullptr;
}

void CollectIndependentPrimitives(const UDIVEInspectableComponent *Inspectable, AActor *DeviceHost,
                                  TSet<UPrimitiveComponent *> &OutIndependent)
{
	OutIndependent.Reset();
	if (!Inspectable || !DeviceHost)
	{
		return;
	}

	if (const auto *State = Inspectable->FindRuntimeState())
		if (const auto *Topology = State->GetTopology())
		{
			for (const auto &Weak : Topology->Independent)
				if (auto *Primitive = Weak.Get())
					OutIndependent.Add(Primitive);
			return;
		}
	TArray<const FDIVEActionBinding *> Authored;
	Inspectable->GatherAuthoredBindings(Authored);

	for (const FDIVEActionBinding *Binding : Authored)
	{
		if (!Binding)
		{
			continue;
		}

		bool bHasThreaded = false;
		bool bHasDemount = false;
		TArray<FDIVETargetQuery> HolderQueries;

		for (const TObjectPtr<UDIVEDeviceAction> &ActionPtr : Binding->Actions)
		{
			UDIVEDeviceAction *Action = ActionPtr.Get();
			if (!Action)
			{
				continue;
			}

			if (Action->IsA<UDIVEThreadedDriveAction>())
			{
				bHasThreaded = true;
			}
			if (Action->IsA<UDIVEDemountPartAction>())
			{
				bHasDemount = true;
			}
			if (const UDIVEPartsUnblockedCondition *Unblocked = Cast<UDIVEPartsUnblockedCondition>(Action->Condition))
			{
				HolderQueries.Add(Unblocked->Holders);
			}
		}

		if (bHasThreaded)
		{
			TArray<UPrimitiveComponent *> Matches;
			AddQueryMatches(Inspectable, Binding->Targets, Matches);
			for (UPrimitiveComponent *Primitive : Matches)
			{
				OutIndependent.Add(Primitive);
			}
		}

		for (const FDIVETargetQuery &Holders : HolderQueries)
		{
			TArray<UPrimitiveComponent *> Matches;
			AddQueryMatches(Inspectable, Holders, Matches);
			for (UPrimitiveComponent *Primitive : Matches)
			{
				OutIndependent.Add(Primitive);
			}
		}

		if (bHasDemount)
		{
			TArray<UPrimitiveComponent *> Matches;
			AddQueryMatches(Inspectable, Binding->Targets, Matches);
			if (UPrimitiveComponent *Root = ResolveBindingRoot(Inspectable, DeviceHost, Binding, Matches))
			{
				OutIndependent.Add(Root);
			}
		}
	}
}

UPrimitiveComponent *ResolveDemountRoot(const UDIVEInspectableComponent *Inspectable,
                                        const UDIVEDeviceAction *DemountAction, UPrimitiveComponent *PickPrimitive)
{
	if (!Inspectable || !DemountAction || !PickPrimitive)
	{
		return nullptr;
	}

	const FDIVEActionBinding *Binding = FindOwningBinding(Inspectable, DemountAction);
	if (!Binding)
	{
		return nullptr;
	}

	AActor *DeviceHost = Inspectable->GetOwner();
	TArray<UPrimitiveComponent *> Matches;
	AddQueryMatches(Inspectable, Binding->Targets, Matches);
	if (Matches.IsEmpty() || !Matches.Contains(PickPrimitive))
	{
		return nullptr;
	}

	return ResolveBindingRoot(Inspectable, DeviceHost, Binding, Matches);
}

void BuildDemountAggregate(const UDIVEInspectableComponent *Inspectable, const UDIVEDeviceAction *DemountAction,
                           UPrimitiveComponent *Root, TArray<UPrimitiveComponent *> &OutAggregate)
{
	OutAggregate.Reset();
	if (!Inspectable || !DemountAction || !Root)
	{
		return;
	}

	AActor *DeviceHost = Inspectable->GetOwner();
	if (const auto *State = Inspectable ? Inspectable->FindRuntimeState() : nullptr)
		if (const auto *Topology = State->GetTopology())
		{
			const auto *Part = Topology->FindPart(Root);
			if (Part && Part->Root.Get() == Root)
				for (const auto &Member : Part->Members)
					if (auto *Component = Member.Get())
						OutAggregate.Add(Component);
			return;
		}
	TSet<UPrimitiveComponent *> Independent;
	CollectIndependentPrimitives(Inspectable, DeviceHost, Independent);

	ReparentLeftoverIndependent(Root, DeviceHost, Independent);

	TArray<UPrimitiveComponent *> Subtree;
	DIVE::CollectAttachedPrimitives(Root, Subtree);
	for (UPrimitiveComponent *Primitive : Subtree)
	{
		if (!Primitive)
		{
			continue;
		}
		if (Primitive != Root && Independent.Contains(Primitive))
		{
			continue;
		}
		OutAggregate.AddUnique(Primitive);
	}

	if (const FDIVEActionBinding *Binding = FindOwningBinding(Inspectable, DemountAction))
	{
		TArray<UPrimitiveComponent *> Matches;
		AddQueryMatches(Inspectable, Binding->Targets, Matches);
		for (UPrimitiveComponent *Primitive : Matches)
		{
			if (Primitive && Primitive != Root)
			{
				OutAggregate.AddUnique(Primitive);
			}
		}
	}
}

void BuildThreadedReleaseAggregate(const UDIVEInspectableComponent *Inspectable, AActor *DeviceHost,
                                   UPrimitiveComponent *Target, TArray<UPrimitiveComponent *> &OutAggregate)
{
	OutAggregate.Reset();
	if (!Target)
	{
		return;
	}

	if (const auto *State = Inspectable ? Inspectable->FindRuntimeState() : nullptr)
		if (const auto *Topology = State->GetTopology())
		{
			const auto *Part = Topology->FindPart(Target);
			if (Part && Part->Root.Get() == Target)
				for (const auto &Member : Part->Members)
					if (auto *Component = Member.Get())
						OutAggregate.Add(Component);
			return;
		}
	TSet<UPrimitiveComponent *> Independent;
	CollectIndependentPrimitives(Inspectable, DeviceHost, Independent);

	TArray<UPrimitiveComponent *> Subtree;
	DIVE::CollectAttachedPrimitives(Target, Subtree);
	for (UPrimitiveComponent *Primitive : Subtree)
	{
		if (!Primitive)
		{
			continue;
		}
		if (Primitive != Target && Independent.Contains(Primitive))
		{
			continue;
		}
		OutAggregate.AddUnique(Primitive);
	}
}

void NotifyOutlinerRevision(TArrayView<UPrimitiveComponent *const> Aggregate)
{
	for (UPrimitiveComponent *Primitive : Aggregate)
	{
		AActor *Owner = Primitive ? Primitive->GetOwner() : nullptr;
		if (!Owner)
		{
			continue;
		}

		if (UDIVEInspectableComponent *Inspectable = Owner->FindComponentByClass<UDIVEInspectableComponent>())
		{
			Inspectable->GetRuntimeState()->NotifyPresentationChanged(Primitive, true);
			return;
		}
	}
}

void ApplyDisposition(TArrayView<UPrimitiveComponent *const> Aggregate, const EDIVEPartDisposition Disposition,
                      const FVector &KinematicOffset,
                      TMap<TWeakObjectPtr<UPrimitiveComponent>, uint8> *OutSavedCollision)
{
	if (Aggregate.IsEmpty())
	{
		return;
	}

	for (UPrimitiveComponent *Primitive : Aggregate)
	{
		if (!Primitive)
		{
			continue;
		}

		if (Primitive->Mobility != EComponentMobility::Movable)
		{
			Primitive->SetMobility(EComponentMobility::Movable);
		}

		if (Primitive->IsWelded())
		{
			Primitive->UnWeldFromParent();
		}

		if (Primitive->IsSimulatingPhysics())
		{
			Primitive->SetSimulatePhysics(false);
		}

		if (!Aggregate.Contains(Cast<UPrimitiveComponent>(Primitive->GetAttachParent())))
			Primitive->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	}

	if (Disposition == EDIVEPartDisposition::Kinematic && !KinematicOffset.IsNearlyZero())
	{
		for (UPrimitiveComponent *Primitive : Aggregate)
		{
			if (Primitive && !Aggregate.Contains(Cast<UPrimitiveComponent>(Primitive->GetAttachParent())))
			{
				Primitive->AddWorldOffset(KinematicOffset, false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
	}

	for (UPrimitiveComponent *Primitive : Aggregate)
	{
		if (!Primitive)
		{
			continue;
		}

		switch (Disposition)
		{
		case EDIVEPartDisposition::Release:
			// One physical root owns the assembly; children retain their local transforms.
			if (!Aggregate.Contains(Cast<UPrimitiveComponent>(Primitive->GetAttachParent())))
			{
				Primitive->SetSimulatePhysics(true);
				Primitive->WakeAllRigidBodies();
			}
			else if (UPrimitiveComponent *Parent = Cast<UPrimitiveComponent>(Primitive->GetAttachParent()))
			{
				Primitive->WeldTo(Parent, Primitive->GetAttachSocketName(), true);
			}
			break;

		case EDIVEPartDisposition::Kinematic:
			Primitive->SetSimulatePhysics(false);
			break;

		case EDIVEPartDisposition::Stash:
			if (OutSavedCollision)
			{
				OutSavedCollision->Add(Primitive, static_cast<uint8>(Primitive->GetCollisionEnabled()));
			}
			Primitive->SetSimulatePhysics(false);
			Primitive->SetHiddenInGame(true);
			Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Primitive->ComponentTags.AddUnique(DIVE::kStashComponentTag);
			break;
		}
	}

	NotifyOutlinerRevision(Aggregate);
}

void CaptureInstallRest(TArrayView<UPrimitiveComponent *const> Aggregate,
                        TMap<TWeakObjectPtr<UPrimitiveComponent>, FDIVEPartInstallRest> &OutRest)
{
	OutRest.Reset();
	for (UPrimitiveComponent *Primitive : Aggregate)
	{
		if (!Primitive)
		{
			continue;
		}

		FDIVEPartInstallRest Rest;
		Rest.FormerParent = Primitive->GetAttachParent();
		Rest.RelativeToParent = Primitive->GetRelativeTransform();
		Rest.SocketName = Primitive->GetAttachSocketName();
		Rest.Collision = Primitive->GetCollisionEnabled();
		Rest.bHiddenInGame = Primitive->bHiddenInGame;
		Rest.CollisionProfile = Primitive->GetCollisionProfileName();
		Rest.CollisionResponses = Primitive->GetCollisionResponseToChannels();
		Rest.ObjectType = Primitive->GetCollisionObjectType();
		Rest.Mobility = Primitive->Mobility;
		Rest.bAutoWeld = Primitive->BodyInstance.bAutoWeld;
		Rest.bSimulating = Primitive->IsSimulatingPhysics();
		Rest.bEnableGravity = Primitive->IsGravityEnabled();
		OutRest.Add(Primitive, Rest);
	}
}

bool ApplyInstall(TMap<TWeakObjectPtr<UPrimitiveComponent>, FDIVEPartInstallRest> &RestByPrimitive,
                  TMap<TWeakObjectPtr<UPrimitiveComponent>, uint8> *CollisionByPrimitive)
{
	if (!IsInGameThread() || RestByPrimitive.IsEmpty())
		return false;
	TArray<UPrimitiveComponent *> Pending;
	for (const auto &Pair : RestByPrimitive)
	{
		UPrimitiveComponent *Primitive = Pair.Key.Get();
		USceneComponent *Parent = Pair.Value.FormerParent.Get();
		if (!IsValid(Primitive) || !IsValid(Parent) || Primitive == Parent)
			return false;
		Pending.Add(Primitive);
	}
	// Plan the entire parent-before-child order before touching any component.
	TSet<UPrimitiveComponent *> Members(Pending);
	TArray<UPrimitiveComponent *> Order;
	while (!Pending.IsEmpty())
	{
		const int32 Before = Pending.Num();
		for (int32 Index = Pending.Num() - 1; Index >= 0; --Index)
		{
			UPrimitiveComponent *Primitive = Pending[Index];
			USceneComponent *Parent = RestByPrimitive.FindChecked(Primitive).FormerParent.Get();
			UPrimitiveComponent *ParentPrimitive = Cast<UPrimitiveComponent>(Parent);
			if (ParentPrimitive && Members.Contains(ParentPrimitive) && !Order.Contains(ParentPrimitive))
				continue;
			if (!Members.Contains(ParentPrimitive) && Parent->IsAttachedTo(Primitive))
				return false;
			Order.Add(Primitive);
			Pending.RemoveAtSwap(Index);
		}
		if (Before == Pending.Num())
			return false; // Invalid authored attachment cycle.
	}
	struct FBeforeInstall
	{
		TWeakObjectPtr<USceneComponent> Parent;
		FTransform Relative, World;
		FName Socket;
		ECollisionEnabled::Type Collision;
		EComponentMobility::Type Mobility;
		bool bHidden, bSimulating, bAutoWeld, bStashed;
		FVector LinearVelocity, AngularVelocity;
		FName Profile;
		FCollisionResponseContainer Responses;
		ECollisionChannel ObjectType;
		bool bGravity;
		TWeakObjectPtr<UPrimitiveComponent> WeldParent;
	};
	TMap<UPrimitiveComponent *, FBeforeInstall> Before;
	for (UPrimitiveComponent *Primitive : Order)
	{
		Before.Add(Primitive,
		           {Primitive->GetAttachParent(), Primitive->GetRelativeTransform(), Primitive->GetComponentTransform(),
		            Primitive->GetAttachSocketName(), Primitive->GetCollisionEnabled(), Primitive->Mobility,
		            Primitive->bHiddenInGame != 0, Primitive->BodyInstance.bSimulatePhysics != 0,
		            Primitive->BodyInstance.bAutoWeld != 0, Primitive->ComponentHasTag(DIVE::kStashComponentTag),
		            Primitive->GetPhysicsLinearVelocity(), Primitive->GetPhysicsAngularVelocityInRadians(),
		            Primitive->GetCollisionProfileName(), Primitive->GetCollisionResponseToChannels(),
		            Primitive->GetCollisionObjectType(), Primitive->IsGravityEnabled(),
		            Primitive->BodyInstance.WeldParent ? Primitive->BodyInstance.WeldParent->OwnerComponent
		                                               : TWeakObjectPtr<UPrimitiveComponent>()});
	}
	auto Rollback = [&] {
		for (auto *Primitive : Order)
			if (IsValid(Primitive))
			{
				Primitive->SetSimulatePhysics(false);
				if (Primitive->IsWelded())
					Primitive->UnWeldFromParent();
			}
		for (UPrimitiveComponent *Primitive : Order)
		{
			if (!IsValid(Primitive))
				continue;
			const FBeforeInstall &Saved = Before.FindChecked(Primitive);
			Primitive->SetSimulatePhysics(false);
			Primitive->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
			if (USceneComponent *Parent = Saved.Parent.Get())
			{
				Primitive->AttachToComponent(Parent, FAttachmentTransformRules::KeepWorldTransform, Saved.Socket);
				Primitive->SetRelativeTransform(Saved.Relative, false, nullptr, ETeleportType::TeleportPhysics);
			}
			else
				Primitive->SetWorldTransform(Saved.World, false, nullptr, ETeleportType::TeleportPhysics);
			Primitive->SetCollisionProfileName(Saved.Profile);
			Primitive->SetCollisionObjectType(Saved.ObjectType);
			Primitive->SetCollisionResponseToChannels(Saved.Responses);
			Primitive->SetEnableGravity(Saved.bGravity);
			Primitive->SetCollisionEnabled(Saved.Collision);
			Primitive->SetHiddenInGame(Saved.bHidden);
			Primitive->BodyInstance.bAutoWeld = Saved.bAutoWeld;
			if (Saved.bStashed)
				Primitive->ComponentTags.AddUnique(DIVE::kStashComponentTag);
			else
				Primitive->ComponentTags.Remove(DIVE::kStashComponentTag);
			Primitive->SetMobility(Saved.Mobility);
		}
		for (auto *Primitive : Order)
			if (IsValid(Primitive))
				Primitive->SetSimulatePhysics(Before.FindChecked(Primitive).bSimulating);
		for (auto *Primitive : Order)
			if (IsValid(Primitive))
			{
				const auto &Saved = Before.FindChecked(Primitive);
				if (auto *Parent = Saved.WeldParent.Get())
					Primitive->WeldTo(Parent, Saved.Socket, true);
			}
		for (auto *Primitive : Order)
			if (IsValid(Primitive))
			{
				const auto &Saved = Before.FindChecked(Primitive);
				if (Saved.bSimulating && !Saved.WeldParent.IsValid())
				{
					Primitive->SetPhysicsLinearVelocity(Saved.LinearVelocity);
					Primitive->SetPhysicsAngularVelocityInRadians(Saved.AngularVelocity);
				}
			}
	};
	for (UPrimitiveComponent *Primitive : Order)
	{
		const FDIVEPartInstallRest &Rest = RestByPrimitive.FindChecked(Primitive);
		USceneComponent *Parent = Rest.FormerParent.Get();
		if (!IsValid(Primitive) || !IsValid(Parent))
		{
			Rollback();
			return false;
		}
		Primitive->SetMobility(EComponentMobility::Movable);
		Primitive->SetSimulatePhysics(false);
		if (Primitive->IsWelded())
			Primitive->UnWeldFromParent();
		Primitive->BodyInstance.bAutoWeld = false;
		if (!Primitive->AttachToComponent(Parent, FAttachmentTransformRules::KeepWorldTransform, Rest.SocketName))
		{
			Rollback();
			return false;
		}
		Primitive->SetRelativeTransform(Rest.RelativeToParent, false, nullptr, ETeleportType::TeleportPhysics);
		const uint8 *SavedCollision = CollisionByPrimitive ? CollisionByPrimitive->Find(Primitive) : nullptr;
		Primitive->SetCollisionProfileName(Rest.CollisionProfile);
		Primitive->SetCollisionObjectType(Rest.ObjectType);
		Primitive->SetCollisionResponseToChannels(Rest.CollisionResponses);
		Primitive->SetCollisionEnabled(SavedCollision ? static_cast<ECollisionEnabled::Type>(*SavedCollision)
		                                              : Rest.Collision);
		Primitive->SetEnableGravity(Rest.bEnableGravity);
		Primitive->BodyInstance.bAutoWeld = Rest.bAutoWeld;
		Primitive->SetHiddenInGame(Rest.bHiddenInGame);
		Primitive->ComponentTags.Remove(DIVE::kStashComponentTag);
		Primitive->SetMobility(Rest.Mobility);
		Primitive->SetSimulatePhysics(Rest.bSimulating);
	}
	for (auto *Primitive : Order)
	{
		const auto &Rest = RestByPrimitive.FindChecked(Primitive);
		if (!IsValid(Primitive) || Primitive->GetAttachParent() != Rest.FormerParent.Get() ||
		    Primitive->GetAttachSocketName() != Rest.SocketName ||
		    !Primitive->GetRelativeTransform().Equals(Rest.RelativeToParent))
		{
			Rollback();
			return false;
		}
	}
	if (CollisionByPrimitive)
	{
		for (UPrimitiveComponent *Primitive : Order)
			CollisionByPrimitive->Remove(Primitive);
	}
	RestByPrimitive.Reset();
	NotifyOutlinerRevision(Order);
	return true;
}

UPrimitiveComponent *ResolveDriveTarget(const UDIVEInspectableComponent *Inspectable,
                                        const FDIVETargetQuery &DriveTarget, UPrimitiveComponent *PickPrimitive)
{
	if (!Inspectable || !PickPrimitive)
		return nullptr;
	if (DriveTarget.IsEmpty())
		return PickPrimitive;
	TArray<UPrimitiveComponent *> Matches;
	Inspectable->CollectPrimitivesMatchingQueryUnfiltered(DriveTarget, Matches);
	return Matches.Num() == 1 ? Matches[0] : nullptr;
}

namespace
{
bool IsStashedPrimitive(const UPrimitiveComponent *Primitive)
{
	return Primitive && Primitive->ComponentHasTag(DIVE::kStashComponentTag);
}

void SortPrimitivesByName(TArray<UPrimitiveComponent *> &Primitives)
{
	Primitives.Sort([](const UPrimitiveComponent &A, const UPrimitiveComponent &B) {
		return A.GetFName().LexicalLess(B.GetFName());
	});
}

const UDIVEPartsUnblockedCondition *FindUnblockedOnBinding(const FDIVEActionBinding *Binding)
{
	if (!Binding)
	{
		return nullptr;
	}

	for (const TObjectPtr<UDIVEDeviceAction> &ActionPtr : Binding->Actions)
	{
		if (const UDIVEDemountPartAction *Demount = Cast<UDIVEDemountPartAction>(ActionPtr.Get()))
		{
			if (const UDIVEPartsUnblockedCondition *Unblocked = Cast<UDIVEPartsUnblockedCondition>(Demount->Condition))
			{
				return Unblocked;
			}
		}
	}

	return nullptr;
}

FDIVEOutlinerRow MakePrimitiveRow(UPrimitiveComponent *Primitive, const int32 Indent, AActor *DeviceHost,
                                  const UDIVEPartsUnblockedCondition *Unblocked,
                                  const UDIVEInspectableComponent *Inspectable)
{
	FDIVEOutlinerRow Row;
	Row.Kind = EDIVEOutlinerRowKind::Primitive;
	Row.Primitive = Primitive;
	Row.DisplayName = Inspectable ? Inspectable->ResolvePresentationName(Primitive ? Primitive->GetFName() : NAME_None)
	                              : FText::FromName(Primitive ? Primitive->GetFName() : NAME_None);
	Row.Indent = Indent;
	Row.bStashed = IsStashedPrimitive(Primitive);

	if (!DIVE::IsPrimitiveSeatedOnDevice(Primitive, DeviceHost))
	{
		Row.Status = EDIVEOutlinerPartStatus::Demounted;
		return Row;
	}

	Row.Status = EDIVEOutlinerPartStatus::Seated;
	if (!Unblocked || !Inspectable)
	{
		return Row;
	}

	TArray<UPrimitiveComponent *> Holders;
	Inspectable->CollectPrimitivesMatchingQueryUnfiltered(Unblocked->Holders, Holders);
	for (UPrimitiveComponent *Holder : Holders)
	{
		if (DIVE::IsPrimitiveSeatedOnDevice(Holder, DeviceHost))
		{
			Row.Status = EDIVEOutlinerPartStatus::Blocked;
			if (Holder)
			{
				Row.BlockedHolderNames.AddUnique(Holder->GetFName());
			}
		}
	}

	return Row;
}
} // namespace

bool RefreshOutlinerRow(const UDIVEInspectableComponent *Inspectable, FDIVEOutlinerRow &Row)
{
	const auto *State = Inspectable ? Inspectable->FindRuntimeState() : nullptr;
	const auto *Topology = State ? State->GetTopology() : nullptr;
	const auto *Index = Topology ? Topology->PartById.Find(Row.PartId) : nullptr;
	if (!Index)
		return false;
	const auto &Part = Topology->Parts[*Index];
	if (!Part.Root.IsValid())
		return false;
	Row.Primitive = Part.Root.Get();
	Row.DisplayName = Inspectable->ResolvePresentationName(Part.Root->GetFName());
	Row.bStashed = IsStashedPrimitive(Part.Root.Get());
	Row.Status =
	    State->IsPartSeated(Part.Root.Get()) ? EDIVEOutlinerPartStatus::Seated : EDIVEOutlinerPartStatus::Demounted;
	Row.BlockedHolderNames.Reset();
	if (Row.Status == EDIVEOutlinerPartStatus::Seated)
		for (FGuid Holder : Part.Holders)
		{
			const auto &Child = Topology->Parts[Topology->PartById.FindChecked(Holder)];
			if (Child.Root.IsValid() && State->IsPartSeated(Child.Root.Get()))
			{
				Row.Status = EDIVEOutlinerPartStatus::Blocked;
				Row.BlockedHolderNames.Add(Child.Root->GetFName());
			}
		}
	return true;
}

void BuildOutlinerRows(const UDIVEInspectableComponent *Inspectable, AActor *DeviceHost,
                       TArray<FDIVEOutlinerRow> &OutRows)
{
	OutRows.Reset();
	if (!Inspectable || !DeviceHost)
	{
		return;
	}

	if (const auto *State = Inspectable->FindRuntimeState())
		if (const auto *Topology = State->GetTopology())
		{
			TSet<FGuid> Added;
			auto IsSeated = [&](const FDIVECompiledPart &Part) { return State->IsPartSeated(Part.Root.Get()); };
			TFunction<void(const FDIVECompiledPart &, int32)> AddNode = [&](const FDIVECompiledPart &Part,
			                                                                int32 Indent) {
				if (!Part.Root.IsValid() || Added.Contains(Part.Id))
					return;
				Added.Add(Part.Id);
				FDIVEOutlinerRow Row;
				Row.PartId = Part.Id;
				Row.Primitive = Part.Root.Get();
				Row.DisplayName = Inspectable->ResolvePresentationName(Part.Root->GetFName());
				Row.Indent = Indent;
				Row.bStashed = IsStashedPrimitive(Part.Root.Get());
				Row.Status = IsSeated(Part) ? EDIVEOutlinerPartStatus::Seated : EDIVEOutlinerPartStatus::Demounted;
				if (IsSeated(Part))
					for (FGuid Holder : Part.Holders)
					{
						const auto &Child = Topology->Parts[Topology->PartById.FindChecked(Holder)];
						if (IsSeated(Child) && Child.Root.IsValid())
						{
							Row.Status = EDIVEOutlinerPartStatus::Blocked;
							Row.BlockedHolderNames.Add(Child.Root->GetFName());
						}
					}
				OutRows.Add(Row);
				if (IsSeated(Part))
					for (FGuid Holder : Part.Holders)
					{
						const auto &Child = Topology->Parts[Topology->PartById.FindChecked(Holder)];
						if (IsSeated(Child))
							AddNode(Child, Indent + 1);
					}
			};
			for (const auto &Part : Topology->Parts)
			{
				if (Part.Holders.IsEmpty() || !IsSeated(Part))
					continue;
				bool bNested = false;
				for (FGuid HeldId : Part.HeldBy)
					if (IsSeated(Topology->Parts[Topology->PartById.FindChecked(HeldId)]))
						bNested = true;
				if (!bNested)
					AddNode(Part, 0);
			}
			TArray<const FDIVECompiledPart *> Free;
			for (const auto &Part : Topology->Parts)
				if (!Added.Contains(Part.Id) && Part.Root.IsValid() &&
				    (Part.bStructural || Topology->Independent.Contains(Part.Root)))
					Free.Add(&Part);
			if (!Free.IsEmpty())
			{
				FDIVEOutlinerRow Header;
				Header.Kind = EDIVEOutlinerRowKind::SectionHeader;
				Header.DisplayName = NSLOCTEXT("DIVE", "OutlinerFreeSection", "Свободные");
				OutRows.Add(Header);
				for (const auto *Part : Free)
					AddNode(*Part, 0);
			}
			return;
		}
	TSet<UPrimitiveComponent *> Independent;
	CollectIndependentPrimitives(Inspectable, DeviceHost, Independent);

	TSet<UPrimitiveComponent *> Candidates = Independent;
	TArray<UMeshComponent *> Meshes;
	DIVE::CollectDeviceComponents<UMeshComponent>(DeviceHost, Meshes);
	for (UMeshComponent *Mesh : Meshes)
	{
		if (Mesh)
		{
			Candidates.Add(Mesh);
		}
	}
	if (Candidates.IsEmpty())
	{
		return;
	}

	TMap<UPrimitiveComponent *, const FDIVEActionBinding *> DemountBindingByRoot;
	TArray<const FDIVEActionBinding *> Authored;
	Inspectable->GatherAuthoredBindings(Authored);
	for (const FDIVEActionBinding *Binding : Authored)
	{
		if (!Binding)
		{
			continue;
		}

		bool bHasDemount = false;
		for (const TObjectPtr<UDIVEDeviceAction> &ActionPtr : Binding->Actions)
		{
			if (ActionPtr && ActionPtr->IsA<UDIVEDemountPartAction>())
			{
				bHasDemount = true;
				break;
			}
		}
		if (!bHasDemount)
		{
			continue;
		}

		TArray<UPrimitiveComponent *> Matches;
		AddQueryMatches(Inspectable, Binding->Targets, Matches);
		if (UPrimitiveComponent *Root = ResolveBindingRoot(Inspectable, DeviceHost, Binding, Matches))
		{
			DemountBindingByRoot.Add(Root, Binding);
		}
	}

	auto CollectSeatedHolders = [Inspectable, DeviceHost, &Independent](const FDIVEActionBinding *Binding,
	                                                                    TArray<UPrimitiveComponent *> &OutHolders) {
		OutHolders.Reset();
		const UDIVEPartsUnblockedCondition *Unblocked = FindUnblockedOnBinding(Binding);
		if (!Unblocked || Unblocked->Holders.IsEmpty())
		{
			return;
		}

		TArray<UPrimitiveComponent *> Matches;
		AddQueryMatches(Inspectable, Unblocked->Holders, Matches);
		for (UPrimitiveComponent *Holder : Matches)
		{
			if (Holder && Independent.Contains(Holder) && DIVE::IsPrimitiveSeatedOnDevice(Holder, DeviceHost))
			{
				OutHolders.AddUnique(Holder);
			}
		}
		SortPrimitivesByName(OutHolders);
	};

	TArray<UPrimitiveComponent *> LinkedRoots;
	TMap<UPrimitiveComponent *, TArray<UPrimitiveComponent *>> HoldersByRoot;
	for (const TPair<UPrimitiveComponent *, const FDIVEActionBinding *> &Pair : DemountBindingByRoot)
	{
		UPrimitiveComponent *Root = Pair.Key;
		if (!Root || !Independent.Contains(Root) || !DIVE::IsPrimitiveSeatedOnDevice(Root, DeviceHost) ||
		    IsStashedPrimitive(Root))
		{
			continue;
		}

		// Linked tree only when Holders query is authored (even if every holder is already released).
		const UDIVEPartsUnblockedCondition *Unblocked = FindUnblockedOnBinding(Pair.Value);
		if (!Unblocked || Unblocked->Holders.IsEmpty())
		{
			continue;
		}

		TArray<UPrimitiveComponent *> SeatedHolders;
		CollectSeatedHolders(Pair.Value, SeatedHolders);
		HoldersByRoot.Add(Root, SeatedHolders);
		LinkedRoots.Add(Root);
	}

	TSet<UPrimitiveComponent *> LinkedRootSet;
	LinkedRootSet.Reserve(LinkedRoots.Num());
	for (UPrimitiveComponent *Root : LinkedRoots)
	{
		LinkedRootSet.Add(Root);
	}

	// A Demount root that is itself a seated Holder of another linked root nests there, not at indent 0.
	TSet<UPrimitiveComponent *> NestedRoots;
	for (const TPair<UPrimitiveComponent *, TArray<UPrimitiveComponent *>> &Pair : HoldersByRoot)
	{
		for (UPrimitiveComponent *Holder : Pair.Value)
		{
			if (LinkedRootSet.Contains(Holder))
			{
				NestedRoots.Add(Holder);
			}
		}
	}

	TArray<UPrimitiveComponent *> TreeRoots;
	for (UPrimitiveComponent *Root : LinkedRoots)
	{
		if (!NestedRoots.Contains(Root))
		{
			TreeRoots.Add(Root);
		}
	}
	SortPrimitivesByName(TreeRoots);

	TSet<UPrimitiveComponent *> Added;
	TFunction<void(UPrimitiveComponent *, int32)> AddNode;
	AddNode = [&](UPrimitiveComponent *Primitive, const int32 Indent) {
		if (!Primitive || Added.Contains(Primitive))
		{
			return;
		}

		const FDIVEActionBinding *const *DemountBinding = DemountBindingByRoot.Find(Primitive);
		const UDIVEPartsUnblockedCondition *Unblocked =
		    DemountBinding ? FindUnblockedOnBinding(*DemountBinding) : nullptr;

		OutRows.Add(MakePrimitiveRow(Primitive, Indent, DeviceHost, Unblocked, Inspectable));
		Added.Add(Primitive);

		if (const TArray<UPrimitiveComponent *> *Children = HoldersByRoot.Find(Primitive))
		{
			for (UPrimitiveComponent *Child : *Children)
			{
				AddNode(Child, Indent + 1);
			}
		}
	};

	for (UPrimitiveComponent *Root : TreeRoots)
	{
		AddNode(Root, 0);
	}

	TArray<UPrimitiveComponent *> FreeNodes;
	for (UPrimitiveComponent *Primitive : Candidates)
	{
		if (Primitive && !Added.Contains(Primitive))
		{
			FreeNodes.Add(Primitive);
		}
	}
	SortPrimitivesByName(FreeNodes);

	if (!FreeNodes.IsEmpty())
	{
		FDIVEOutlinerRow Header;
		Header.Kind = EDIVEOutlinerRowKind::SectionHeader;
		Header.DisplayName = NSLOCTEXT("DIVE", "OutlinerFreeSection", "Свободные");
		OutRows.Add(Header);

		for (UPrimitiveComponent *Primitive : FreeNodes)
		{
			const FDIVEActionBinding *const *DemountBinding = DemountBindingByRoot.Find(Primitive);
			const UDIVEPartsUnblockedCondition *Unblocked =
			    DemountBinding ? FindUnblockedOnBinding(*DemountBinding) : nullptr;
			OutRows.Add(MakePrimitiveRow(Primitive, 0, DeviceHost, Unblocked, Inspectable));
		}
	}
}
} // namespace DIVEDisassembly
