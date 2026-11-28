// Copyright (c) 2026. All Rights Reserved.
#include "DIVECompiledDeviceTopology.h"
#include "Actions/DIVEBuiltInActions.h"
#include "DIVEInspectableComponent.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVEAnchorComponent.h"
#include "DIVEHierarchy.h"
#include "DIVEConvention.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "PhysicsEngine/BodyInstance.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
FDIVETopologyDiagnostics TopologyDiagnostics;
}
FDIVETopologyDiagnostics FDIVECompiledDeviceTopology::GetDiagnostics()
{
	return TopologyDiagnostics;
}
void FDIVECompiledDeviceTopology::ResetDiagnostics()
{
	check(IsInGameThread());
	TopologyDiagnostics = {};
}
#endif
FString FDIVECompiledDeviceTopology::QueryKey(const FDIVETargetQuery &Query)
{
	TArray<FString> Names;
	for (FName Name : Query.MatchValues)
		Names.Add(Name.ToString().ToLower());
	Names.Sort();
	FString Key = FString::FromInt(int32(Query.MatchMode));
	for (const FString &Name : Names)
		Key += FString::Printf(TEXT(":%d:%s"), Name.Len(), *Name);
	return Key;
}
void FDIVECompiledDeviceTopology::Resolve(const FDIVETargetQuery &Query, TArray<UPrimitiveComponent *> &Out) const
{
#if WITH_DEV_AUTOMATION_TESTS
	++TopologyDiagnostics.ResolveCalls;
#endif
	Out.Reset();
	// Known authoring queries use the precompiled list. Ad hoc host queries still use this snapshot.
	if (const auto *Found = Queries.Find(QueryKey(Query)))
	{
		for (const auto &Weak : *Found)
			if (auto *Component = Weak.Get())
				Out.Add(Component);
		return;
	}
#if WITH_DEV_AUTOMATION_TESTS
	++TopologyDiagnostics.UncachedQueryScans;
#endif
	for (const auto &Entry : Components)
	{
		auto *Component = Entry.Component.Get();
		if (!Component)
			continue;
		bool bMatch = Query.MatchMode == EDIVETargetMatchMode::AnyPrimitive;
		for (FName Name : Query.MatchValues)
		{
			if (Name.IsNone())
				continue;
			switch (Query.MatchMode)
			{
			case EDIVETargetMatchMode::ComponentName:
				bMatch |= Component->GetFName() == Name || FName(*Entry.Key) == Name ||
				          DIVE::NormalizeComponentToken(Component->GetName())
				              .Equals(DIVE::NormalizeComponentToken(Name.ToString()), ESearchCase::IgnoreCase);
				break;
			case EDIVETargetMatchMode::ComponentTag:
				bMatch |= Entry.Tags.Contains(Name);
				break;
			case EDIVETargetMatchMode::PartId:
				bMatch |= Entry.SemanticId == Name;
				break;
			default:
				break;
			}
		}
		if (bMatch)
			Out.Add(Component);
	}
}
const FDIVECompiledPart *FDIVECompiledDeviceTopology::FindPart(const UPrimitiveComponent *Component) const
{
	const auto *Index = PartByComponent.Find(const_cast<UPrimitiveComponent *>(Component));
	return Index ? &Parts[*Index] : nullptr;
}
bool FDIVECompiledDeviceTopology::Compile(const UDIVEInspectableComponent *Device,
                                          TArrayView<const FDIVEActionBinding *const> Bindings,
                                          const FDIVECompiledDeviceTopology *Previous, FDIVECompiledDeviceTopology &Out,
                                          FString &Error)
{
#if WITH_DEV_AUTOMATION_TESTS
	++TopologyDiagnostics.CompileCalls;
#endif

	auto Fail = [&](const FString &Message) {
		Error = Message;
		return false;
	};
	if (!IsInGameThread() || !IsValid(Device) || !IsValid(Device->GetOwner()))
		return Fail(TEXT("Invalid device/world/thread"));
	TArray<UDIVEAnchorComponent *> Anchors;
	DIVE::CollectDeviceComponents(Device->GetOwner(), Anchors);
	if (Previous)
		for (const auto &Node : Previous->SemanticRegistry.Nodes)
			if (auto *Anchor = Cast<UDIVEAnchorComponent>(Node.SceneComponent.Get()))
				Anchors.AddUnique(Anchor);
	TSet<FName> SemanticIds;
	for (const auto *Anchor : Anchors)
	{
		const auto Id = Anchor->GetResolvedPartId();
		if (Id.IsNone() || SemanticIds.Contains(Id))
			return Fail(TEXT("Missing or duplicate semantic anchor ID"));
		SemanticIds.Add(Id);
	}
	FDIVECompiledDeviceTopology Candidate;
	for (const auto *Anchor : Anchors)
	{
		FDIVEPartNode Node;
		Node.PartId = Anchor->GetResolvedPartId();
		Node.DisplayName = Anchor->DisplayName.IsEmpty() ? FText::FromName(Node.PartId) : Anchor->DisplayName;
		Node.SceneComponent = const_cast<UDIVEAnchorComponent *>(Anchor);
		Candidate.SemanticRegistry.Nodes.Add(Node);
	}
	TArray<UPrimitiveComponent *> Primitives;
	DIVE::CollectDevicePrimitives(Device->GetOwner(), Primitives);
	// Detached child-actor parts remain in the registered device, including Stash.
	if (Previous)
		for (const auto &Entry : Previous->Components)
			if (auto *Component = Entry.Component.Get())
				Primitives.AddUnique(Component);
	Primitives.Sort(
	    [](const UPrimitiveComponent &A, const UPrimitiveComponent &B) { return A.GetPathName() < B.GetPathName(); });
	TSet<FString> Keys;
	TMap<const FBodyInstance *, UPrimitiveComponent *> BodyAliases;
	for (auto *Primitive : Primitives)
	{
		if (!IsValid(Primitive) || Primitive->GetWorld() != Device->GetWorld())
			return Fail(TEXT("Foreign or lost component"));
		FDIVECompiledComponent Entry;
		Entry.Key = Primitive->GetPathName();
		if (Keys.Contains(Entry.Key))
			return Fail(TEXT("Duplicate component identity"));
		Keys.Add(Entry.Key);
		Entry.Component = Primitive;

		int32 BestDepth = MAX_int32;
		for (const auto *Anchor : Anchors)
		{
			const int32 Depth = DIVE::GetAttachDepthToAncestor(Primitive, Anchor);
			if (Depth != INDEX_NONE && Depth < BestDepth)
			{
				Entry.SemanticId = Anchor->GetResolvedPartId();
				BestDepth = Depth;
			}
		}
		Entry.Tags = Primitive->ComponentTags;
		TArray<UPrimitiveComponent *> Single = {Primitive};
		TMap<TWeakObjectPtr<UPrimitiveComponent>, FDIVEPartInstallRest> Rest;
		DIVEDisassembly::CaptureInstallRest(Single, Rest);
		Entry.Rest = Rest.FindChecked(Primitive);

		Entry.BodyAlias = Primitive;
		if (const FBodyInstance *Body = Primitive->GetBodyInstance())
		{
			if (Body->OwnerComponent.IsValid())
				Entry.BodyAlias = Body->OwnerComponent;
			else if (auto **Existing = BodyAliases.Find(Body))
				Entry.BodyAlias = *Existing;
			else
				BodyAliases.Add(Body, Primitive);
		}
		if (Previous)
		{
			if (const int32 *Old = Previous->ComponentIndex.Find(Primitive))
			{
				const auto &Baseline = Previous->Components[*Old];
				const auto *Record =
				    Device->FindRuntimeState() ? Device->FindRuntimeState()->FindInstallation(Primitive) : nullptr;
				if (Baseline.Rest.FormerParent.IsStale())
					return Fail(TEXT("Lost authored parent"));
				if ((!Record || !Record->bDemounted) &&
				    (Primitive->GetAttachParent() != Baseline.Rest.FormerParent.Get() ||
				     Primitive->GetAttachSocketName() != Baseline.Rest.SocketName))
					return Fail(
					    TEXT("Unaccounted external attachment change; restore projection or register a new lifetime"));
				Entry.Rest = Baseline.Rest;

				Entry.SemanticId = Baseline.SemanticId;
				// A detached registered member keeps its authored identity, never an attachment-derived one.
			}
		}
		Candidate.ComponentIndex.Add(Primitive, Candidate.Components.Num());
		Candidate.Components.Add(MoveTemp(Entry));
	}
	auto Resolve = [&](const FDIVETargetQuery &Query) {
		TArray<UPrimitiveComponent *> Result;
		Candidate.Resolve(Query, Result);
		TArray<TWeakObjectPtr<UPrimitiveComponent>> Cached;
		for (auto *Component : Result)
			Cached.Add(Component);
		Candidate.Queries.Add(QueryKey(Query), MoveTemp(Cached));
		return Result;
	};
	TSet<FName> BindingIds;
	TMap<const FDIVEActionBinding *, TArray<UPrimitiveComponent *>> Targets;
	TMap<const FDIVEActionBinding *, TArray<UPrimitiveComponent *>> Holders;
	TMap<const FDIVEActionBinding *, UPrimitiveComponent *> Roots;
	TSet<const FDIVEActionBinding *> Threaded;
	for (const auto *Binding : Bindings)
	{
		if (!Binding)
			continue;
		if (!Binding->BindingId.IsNone() && BindingIds.Contains(Binding->BindingId))
			return Fail(TEXT("Duplicate BindingId: ") + Binding->BindingId.ToString());
		BindingIds.Add(Binding->BindingId);
		FDIVECompiledBinding CompiledBinding;
		CompiledBinding.Id = Binding->BindingId;
		CompiledBinding.Targets = Binding->Targets;
		for (const UDIVEDeviceAction *Source : Binding->Actions)
			if (Source)
			{
				if (Candidate.BindingByAction.Contains(Source))
					return Fail(TEXT("An action source belongs to multiple bindings"));
				Candidate.BindingByAction.Add(Source, Candidate.Bindings.Num());
			}
		Candidate.Bindings.Add(MoveTemp(CompiledBinding));
		auto Matches = Resolve(Binding->Targets);
		Targets.Add(Binding, Matches);
		bool bDemount = false, bThreaded = false, bStructural = false;
		for (UDIVEDeviceAction *Action : Binding->Actions)
		{
			if (!Action)
				continue;
			bDemount |= Action->IsA<UDIVEDemountPartAction>();
			bThreaded |= Action->IsA<UDIVEThreadedDriveAction>();
			bStructural |= Action->IsA<UDIVEPolarDriveAction>() || Action->IsA<UDIVELinearDriveAction>();
			if (!Action->DriveTarget.IsEmpty() && Resolve(Action->DriveTarget).Num() != 1)
				return Fail(TEXT("DriveTarget must resolve uniquely"));
			for (const auto &Query : Action->AdditionalResources)
				if (Query.IsEmpty() || Resolve(Query).IsEmpty())
					return Fail(TEXT("Missing additional resource matches"));
			if (const auto *Condition = Cast<UDIVEPartsUnblockedCondition>(Action->Condition))
			{
				auto HolderMatches = Resolve(Condition->Holders);
				if (!Condition->Holders.IsEmpty() && HolderMatches.IsEmpty())
					return Fail(TEXT("Missing Holders matches"));
				for (auto *Holder : HolderMatches)
				{
					Holders.FindOrAdd(Binding).AddUnique(Holder);
					Candidate.Independent.Add(Holder);
				}
			}
		}
		if ((bDemount || bStructural) && (Binding->BindingId.IsNone() || Matches.IsEmpty()))
			return Fail(TEXT("Structural binding needs ID and targets"));
		if (bDemount && bThreaded)
			return Fail(TEXT("Conflicting structural owners in binding"));
		if (bThreaded)
		{
			Threaded.Add(Binding);
			for (auto *Match : Matches)
				Candidate.Independent.Add(Match);
		}
		if (bDemount)
		{
			TArray<UPrimitiveComponent *> RootMatches =
			    Binding->Root.IsEmpty() && Matches.Num() == 1 ? Matches : Resolve(Binding->Root);
			if (RootMatches.Num() != 1 || !Matches.Contains(RootMatches[0]))
				return Fail(TEXT("Demount requires explicit unique Root inside targets"));
			Roots.Add(Binding, RootMatches[0]);
			Candidate.DemountRoots.Add(Binding->BindingId, RootMatches[0]);
			Candidate.Independent.Add(RootMatches[0]);
		}
	}
	auto AddPart = [&](UPrimitiveComponent *Root, FName BindingId, bool bStructural,
	                   const TArray<UPrimitiveComponent *> &Members) -> bool {
		if (Candidate.PartByComponent.Contains(Root))
			return false;
		if (bStructural)
			for (auto *Member : Members)
				if (!Candidate.Components[Candidate.ComponentIndex.FindChecked(Member)].Rest.FormerParent.IsValid())
					return false;
		FDIVECompiledPart Part;
		Part.Key = Root->GetPathName();
		Part.BindingId = BindingId;
		Part.Root = Root;
		Part.bStructural = bStructural;
		Part.Id = FGuid::NewGuid();
		if (Previous)
			if (const auto *Old = Previous->FindPart(Root))
			{
				if (Old->Key != Part.Key || Old->BindingId != BindingId || Old->Members.Num() != Members.Num())
					return false;
				for (auto *Member : Members)
					if (!Old->Members.Contains(Member))
						return false;
				Part.Id = Old->Id;
			}
		const int32 Index = Candidate.Parts.Num();
		for (auto *Member : Members)
		{
			if (!Candidate.ComponentIndex.Contains(Member) || Candidate.PartByComponent.Contains(Member))
				return false;
			Part.Members.Add(Member);
			const auto &Entry = Candidate.Components[Candidate.ComponentIndex.FindChecked(Member)];
			Part.Resources.AddUnique(Entry.Key);
			if (Entry.BodyAlias.IsValid())
				Part.Resources.AddUnique(Entry.BodyAlias->GetPathName());
			Candidate.PartByComponent.Add(Member, Index);
		}
		Candidate.PartById.Add(Part.Id, Index);
		Candidate.Parts.Add(MoveTemp(Part));
		return true;
	};
	auto IsDescendant = [&](UPrimitiveComponent *Component, UPrimitiveComponent *Root) {
		// Use baseline parents on rebind, not the detached projection.
		TSet<const USceneComponent *> Seen;
		const USceneComponent *Walk = Component;
		while (Walk && !Seen.Contains(Walk))
		{
			if (Walk == Root)
				return true;
			Seen.Add(Walk);
			const auto *Primitive = Cast<UPrimitiveComponent>(Walk);
			const int32 *Index =
			    Primitive ? Candidate.ComponentIndex.Find(const_cast<UPrimitiveComponent *>(Primitive)) : nullptr;
			Walk = Index ? Candidate.Components[*Index].Rest.FormerParent.Get() : Walk->GetAttachParent();
		}
		return false;
	};
	// Structural roots own descendants until another independent root; query siblings are explicit payload.
	for (const auto *Binding : Bindings)
	{
		if (!Binding)
			continue;
		TArray<UPrimitiveComponent *> PartRoots;
		if (auto **Root = Roots.Find(Binding))
			PartRoots.Add(*Root);
		else if (Threaded.Contains(Binding))
			PartRoots = Targets.FindChecked(Binding);
		for (auto *Root : PartRoots)
		{
			TArray<UPrimitiveComponent *> Members = {Root};
			for (auto *Primitive : Primitives)
			{
				if (Primitive == Root || Candidate.Independent.Contains(Primitive))
					continue;
				if (IsDescendant(Primitive, Root) ||
				    (Roots.Contains(Binding) && Targets.FindChecked(Binding).Contains(Primitive)))
				{
					// Descendants of independent children belong to that child's part.
					bool bOwnedBelow = false;
					for (const auto &Independent : Candidate.Independent)
						if (Independent.Get() != Root && Independent.IsValid() &&
						    IsDescendant(Primitive, Independent.Get()) && IsDescendant(Independent.Get(), Root))
							bOwnedBelow = true;
					if (!bOwnedBelow)
						Members.AddUnique(Primitive);
				}
			}
			if (!AddPart(Root, Binding->BindingId, true, Members))
				return Fail(TEXT("Overlapping or incompatible Part ownership"));
		}
	}
	// Holders and ordinary controls/primitives have their own opaque identity too.
	for (auto *Primitive : Primitives)
	{
		if (Candidate.PartByComponent.Contains(Primitive))
			continue;
		FName BindingId;
		if (Candidate.Independent.Contains(Primitive))
			for (const auto *Binding : Bindings)
				if (Binding && Targets.FindChecked(Binding).Contains(Primitive))
					for (UDIVEDeviceAction *Action : Binding->Actions)
						if (Action && Action->IsA<UDIVEInstallPartAction>())
						{
							if (!BindingId.IsNone() && BindingId != Binding->BindingId)
								return Fail(TEXT("Duplicate independent installation owner"));
							BindingId = Binding->BindingId;
						}
		if (!AddPart(Primitive, BindingId, false, {Primitive}))
			return Fail(TEXT("Incompatible component membership"));
	}
	if (Previous)
		for (const auto &Part : Previous->Parts)
			if (Part.bStructural && (!Part.Root.IsValid() || !Candidate.PartById.Contains(Part.Id)))
				return Fail(TEXT("Lost registered Part"));
	for (const auto &Pair : Roots)
	{
		const int32 HeldIndex = Candidate.PartByComponent.FindChecked(Pair.Value);
		for (auto *Holder : Holders.FindRef(Pair.Key))
		{
			const int32 HolderIndex = Candidate.PartByComponent.FindChecked(Holder);
			if (HolderIndex == HeldIndex)
				return Fail(TEXT("Part holds itself"));
			Candidate.Parts[HeldIndex].Holders.AddUnique(Candidate.Parts[HolderIndex].Id);
			Candidate.Parts[HolderIndex].HeldBy.AddUnique(Candidate.Parts[HeldIndex].Id);
		}
	}
	TSet<FGuid> Visiting, Visited;
	TFunction<bool(FGuid)> Visit = [&](FGuid Id) {
		if (Visiting.Contains(Id))
			return false;
		if (Visited.Contains(Id))
			return true;
		Visiting.Add(Id);
		for (FGuid Holder : Candidate.Parts[Candidate.PartById.FindChecked(Id)].Holders)
			if (!Visit(Holder))
				return false;
		Visiting.Remove(Id);
		Visited.Add(Id);
		return true;
	};
	for (const auto &Part : Candidate.Parts)
		if (!Visit(Part.Id))
			return Fail(TEXT("Cyclic Holders"));
	Out = MoveTemp(Candidate);
	Error.Reset();
	return true;
}
