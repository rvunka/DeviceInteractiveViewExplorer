// Copyright (c) 2026. All Rights Reserved.
#include "DIVEActionExecutor.h"
#include "DIVEControlProfile.h"
#include "DIVEActionDefinition.h"
#include "DIVECompiledDeviceTopology.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVEInspectableComponent.h"
#include "DIVEMonitorSession.h"
#include "Actions/DIVEBuiltInActions.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "UObject/StrongObjectPtr.h"

FDIVEResourceClaimRequest UDIVEActionExecutor::MakeClaimRequest(const FDIVEPreparedInvocation &Prepared) const
{
	FDIVEResourceClaimRequest Request;
	Request.DeviceEpoch = Prepared.Host.DeviceEpoch;
	Request.Keys = Prepared.Resources;
	Request.bWholeDevice = Prepared.bWholeDevice;
	return Request;
}
bool UDIVEActionExecutor::IsInvocationLive(const UDIVEActionExecution *Execution) const
{
	if (!Execution || !Execution->Device.IsValid())
		return false;
	auto *State = Execution->Device->GetRuntimeState();
	if (State->GetDeviceEpoch() != Execution->Handle.DeviceEpoch)
		return false;
	const auto *Topology = State->GetTopology();
	if (Topology && Execution->Prepared.TopologyRevision != int64(State->GetTopologyRevision()))
		return false;
	TSet<FGuid> CheckedParts;
	for (const auto &Dependency : Execution->Prepared.Dependencies)
	{
		if (!Dependency.IsValid())
			return false;
		if (Execution->Prepared.bRequiresClaim)
			if (const auto *Primitive = Cast<UPrimitiveComponent>(Dependency.Get()))
				if (const auto *Body = Primitive->GetBodyInstance())
					if (const auto *Owner = Body->OwnerComponent.Get())
						if (!Execution->Prepared.Resources.Contains(Owner->GetPathName()))
						{
							State->NotifyExternalChange();
							return false;
						}
		if (Topology && !Execution->Prepared.bWholeDevice)
			if (const auto *Primitive = Cast<UPrimitiveComponent>(Dependency.Get()))
				if (const auto *Part = Topology->FindPart(Primitive))
				{
					if (CheckedParts.Contains(Part->Id))
						continue;
					CheckedParts.Add(Part->Id);
					if (!State->ValidateProjection(Primitive))
					{
						State->NotifyExternalChange();
						return false;
					}
				}
	}
	if (!State->ValidateProjection(Execution->Prepared.bWholeDevice ? nullptr : Execution->Target.Get()))
	{
		State->NotifyExternalChange();
		return false;
	}
	return true;
}
FDIVEPreparedInvocation UDIVEActionExecutor::PrepareInternal(UWorld *World, const FDIVEActionHostHandle &Host,
                                                             UDIVEDeviceAction *Source,
                                                             const FDIVEActionContext &Context, FGuid ReservationPartId)
{
	FDIVEPreparedInvocation Prepared;
	auto Fail = [&](EDIVEActionReason Reason) {
		Prepared.Availability.bEnabled = false;
		Prepared.Availability.Reason = Reason;
		return Prepared;
	};
	if (!IsInGameThread())
		return Fail(EDIVEActionReason::WrongThread);
	if (bShuttingDown)
		return Fail(EDIVEActionReason::DeviceLost);
	if (bEvaluating)
		return Fail(EDIVEActionReason::ReentrantCommand);
	if (!IsHostValid(Host))
		return Fail(EDIVEActionReason::InvalidHost);
	auto *Device = Cast<UDIVEInspectableComponent>(GetOuter());
	if (Device->IsDeviceRegistrationChanging())
		return Fail(EDIVEActionReason::ReentrantCommand);
	FDIVEActionContext Resolved = Context;
	if (!ResolveOwnedContext(World, Device, Resolved))
		return Fail(EDIVEActionReason::InvalidHost);
	TStrongObjectPtr<UDIVEInspectableComponent> DeviceLifetime(Device);
	TStrongObjectPtr<UDIVEActionExecutor> ExecutorLifetime(this);
	auto *State = Device->GetRuntimeState();
	TStrongObjectPtr<UDIVEDeviceRuntimeState> StateLifetime(State);
	const auto *Topology = State->GetTopology();
	const FDIVEHostCapabilities Capabilities = Hosts.FindChecked(Host.HostId).Capabilities;
	const bool bReservation = ReservationPartId.IsValid();
	UDIVEActionDefinition *Definition = nullptr;
	const UDIVEDeviceAction *Parameters = nullptr;
	const FDIVECompiledBinding *Binding = nullptr;
	if (bReservation)
	{
		if (!Topology)
			return Fail(EDIVEActionReason::TopologyMismatch);
		const auto *Index = Topology->PartById.Find(ReservationPartId);
		if (!Index)
			return Fail(EDIVEActionReason::TargetLost);
		Resolved.Target = Topology->Parts[*Index].Root.Get();
		Resolved.PartId = ReservationPartId;
		Resolved.PickTarget = FDIVEFocusTarget::FromPrimitive(Resolved.Target.Get(),
		                                                      Device->ResolveSemanticPartId(Resolved.Target.Get()));
	}
	else
	{
		Definition = GetDefinition(Source);
		if (!Definition)
			return Fail(EDIVEActionReason::InvalidAction);
		Parameters = Definition->GetParameters();
		if ((Parameters->RequiredCapabilities & ~FDIVEHostCapabilities::ValidFlags) != 0 ||
		    (Parameters->ResourceScope != EDIVEActionResourceScope::Control &&
		     Parameters->ResourceScope != EDIVEActionResourceScope::Part &&
		     Parameters->ResourceScope != EDIVEActionResourceScope::Device))
			return Fail(EDIVEActionReason::InvalidAction);
		if (Topology)
		{
			const auto *Index = Topology->BindingByAction.Find(Definition->GetSource());
			if (!Index)
				return Fail(EDIVEActionReason::InvalidAction);
			Binding = &Topology->Bindings[*Index];
			if (!Context.BindingId.IsNone() && Context.BindingId != Binding->Id)
				return Fail(EDIVEActionReason::InvalidRequest);
			Resolved.BindingId = Binding->Id;
		}
	}
	UPrimitiveComponent *Pick = Resolved.PickTarget.Primitive.Get();
	if (!Pick)
		Pick = Resolved.Target.Get();
	if (Resolved.Target && !IsValid(Resolved.Target))
		return Fail(EDIVEActionReason::TargetLost);
	if (Pick && (!Resolved.PickTarget.IsValidFocus() || Resolved.PickTarget.Kind != EDIVEFocusKind::Primitive))
		Resolved.PickTarget = FDIVEFocusTarget::FromPrimitive(Pick, Device->ResolveSemanticPartId(Pick));
	if (Topology)
	{
		if (Pick && !Topology->ComponentIndex.Contains(Pick))
			return Fail(EDIVEActionReason::TargetLost);
		if (Binding)
		{
			TArray<UPrimitiveComponent *> Matches;
			Topology->Resolve(Binding->Targets, Matches);
			if (Pick
			        ? !Matches.Contains(Pick)
			        : (!Binding->Targets.IsEmpty() && Binding->Targets.MatchMode != EDIVETargetMatchMode::AnyPrimitive))
				return Fail(EDIVEActionReason::InvalidRequest);
		}
	}
	Prepared.Host = Host;
	Prepared.World = World;
	Prepared.Source = Definition ? const_cast<UDIVEDeviceAction *>(Definition->GetSource()) : nullptr;
	Prepared.Definition = Definition;
	Prepared.ConfigurationRevision = ConfigurationRevision;
	Prepared.TopologyRevision = Topology ? int64(State->GetTopologyRevision()) : 0;
	Prepared.StateRevision = int64(State->GetStateRevision());
	Prepared.bReservationOnly = bReservation;
	Prepared.ReservationPartId = ReservationPartId;
	Prepared.Request.Capture(Resolved);
	Prepared.bValidRequest = true;
	Prepared.Availability.bVisible = true;
	Prepared.Availability.DisplayName = Parameters ? Parameters->GetResolvedDisplayName() : FText::GetEmpty();
	const int32 Required = bReservation ? (int32(EDIVEHostCapability::Mutate) | int32(EDIVEHostCapability::Physical))
	                                    : (Parameters->RequiredCapabilities |
	                                       (Parameters->bRequiresTargetClaim ? int32(EDIVEHostCapability::Mutate) : 0));
	EDIVEActionReason HostReason =
	    Capabilities.Contains(Required) ? EDIVEActionReason::None : EDIVEActionReason::CapabilityDenied;
	if (HostReason == EDIVEActionReason::None && bReservation && !Capabilities.bPhysicalBackendAvailable)
		HostReason = EDIVEActionReason::MissingBackend;
	if (Parameters && (Parameters->IsA<UDIVEFocusAction>() || Parameters->IsA<UDIVEIsolateAction>() ||
	                   Parameters->IsA<UDIVESimulatePhysicsAction>() || Parameters->IsA<UDIVEDeleteMeshAction>()))
	{
		const auto *Session = Cast<UDIVEMonitorSession>(Host.Owner.Get());
		if (HostReason == EDIVEActionReason::None &&
		    (!Session || !Session->IsSessionActive() || Session->GetActiveInspectable() != Device))
			HostReason = EDIVEActionReason::InvalidHost;
	}
	if (Parameters && !Retarget(Device, Parameters, Resolved))
		return Fail(EDIVEActionReason::AmbiguousTarget);
	const FDIVECompiledPart *Part = Topology ? Topology->FindPart(Resolved.Target.Get()) : nullptr;
	if (Topology && Resolved.Target && !Part)
		return Fail(EDIVEActionReason::TargetLost);
	const bool bDemount = Parameters && Parameters->IsA<UDIVEDemountPartAction>();
	const bool bInstall = Parameters && Parameters->IsA<UDIVEInstallPartAction>();
	const bool bThreaded = Parameters && Parameters->IsA<UDIVEThreadedDriveAction>();
	const bool bStructural = bDemount || bInstall || bThreaded;
	const bool bAggregate =
	    bReservation || bStructural || (Parameters && Parameters->ResourceScope == EDIVEActionResourceScope::Part);
	if (bDemount && Topology)
	{
		const auto *Root = Topology->DemountRoots.Find(Resolved.BindingId);
		if (!Root || !Root->IsValid())
			return Fail(EDIVEActionReason::TargetLost);
		Resolved.Target = Root->Get();
		Part = Topology->FindPart(Resolved.Target.Get());
	}
	if (Part)
		Resolved.PartId = Part->Id;
	Resolved.InputSource = Capabilities.InputSource;
	Resolved.HostOwner = Host.Owner;
	Prepared.PartId = Resolved.PartId;
	Prepared.Resolved.Capture(Resolved);
	EDIVEActionReason StructuralReason = EDIVEActionReason::None;
	if (Topology && State->IsTopologyDirty())
		StructuralReason = EDIVEActionReason::TopologyMismatch;
	if (Topology && (bReservation || bStructural))
	{
		if (!Part || !Part->Root.IsValid())
			StructuralReason = EDIVEActionReason::TargetLost;
		else if (!bReservation)
		{
			const auto *Installation = State->FindInstallation(Part->Root.Get());
			if (!Installation || (Binding && Installation->BindingId != Binding->Id))
				StructuralReason = EDIVEActionReason::MissingRest;
			else
			{
				for (const auto &Rest : Installation->Rest)
					if (!Rest.Key.IsValid())
						StructuralReason = EDIVEActionReason::TargetLost;
					else if (!Rest.Value.FormerParent.IsValid())
						StructuralReason = EDIVEActionReason::MissingRest;
				if (StructuralReason == EDIVEActionReason::None)
				{
					if (bInstall && !Installation->bDemounted)
						StructuralReason = EDIVEActionReason::AlreadySeated;
					else if (!bInstall && Installation->bDemounted)
						StructuralReason = EDIVEActionReason::AlreadyDemounted;
					else
						for (FGuid OtherId : bInstall ? Part->HeldBy : Part->Holders)
						{
							const auto &Other = Topology->Parts[Topology->PartById.FindChecked(OtherId)];
							if (bInstall ? !State->IsPartSeated(Other.Root.Get())
							             : State->IsPartSeated(Other.Root.Get()))
								StructuralReason = EDIVEActionReason::BlockedByHolders;
						}
				}
			}
		}
	}
	if (Topology && Parameters &&
	    (Parameters->IsA<UDIVEPolarDriveAction>() || Parameters->IsA<UDIVELinearDriveAction>()) && Resolved.Target)
	{
		auto *Target = Resolved.Target.Get();
		if (!DIVE::IsKinematicControlProfile(Target))
			StructuralReason = EDIVEActionReason::UnsupportedProfile;
	}
	if (Topology && Part && (bDemount || bThreaded) && StructuralReason == EDIVEActionReason::None)
	{
		for (const auto &Member : Part->Members)
		{
			if (!Member.IsValid())
			{
				StructuralReason = EDIVEActionReason::TargetLost;
				break;
			}
			if (Member->Mobility != EComponentMobility::Movable || Member->IsWelded() ||
			    Member->IsSimulatingPhysics() || Member->BodyInstance.bAutoWeld)
			{
				StructuralReason = EDIVEActionReason::UnsupportedProfile;
				break;
			}
		}
	}
	if (StructuralReason == EDIVEActionReason::None && !State->ValidateProjection(Resolved.Target.Get()))
	{
		State->NotifyExternalChange();
		StructuralReason = EDIVEActionReason::TopologyMismatch;
	}
	Prepared.bRequiresClaim = bReservation || (Parameters && Parameters->bRequiresTargetClaim);
	auto AddMember = [&](UPrimitiveComponent *Member) {
		if (!Member)
			return;
		Prepared.Dependencies.AddUnique(Member);
		Prepared.Resources.AddUnique(Member->GetPathName());
		// Disposition may weld a registered aggregate after the immutable authoring snapshot.
		if (const auto *Body = Member->GetBodyInstance())
			if (auto *Owner = Body->OwnerComponent.Get())
			{
				Prepared.Resources.AddUnique(Owner->GetPathName());
				Prepared.Dependencies.AddUnique(Owner);
			}
		if (Topology)
			if (const auto *Index = Topology->ComponentIndex.Find(Member))
			{
				const auto &Entry = Topology->Components[*Index];
				if (Entry.BodyAlias.IsValid())
				{
					Prepared.Resources.AddUnique(Entry.BodyAlias->GetPathName());
					Prepared.Dependencies.AddUnique(Entry.BodyAlias.Get());
				}
			}
	};
	auto AddPart = [&](const FDIVECompiledPart &Affected) {
		Prepared.Resources.AddUnique(TEXT("Part:") + Host.DeviceEpoch.ToString() + TEXT(":") + Affected.Id.ToString());
		for (const auto &Member : Affected.Members)
			AddMember(Member.Get());
	};
	if (Prepared.bRequiresClaim)
	{
		if (!Resolved.Target || (Parameters && Parameters->ResourceScope == EDIVEActionResourceScope::Device))
		{
			Prepared.bWholeDevice = true;
			if (Topology)
				for (const auto &Entry : Topology->Components)
					AddMember(Entry.Component.Get());
		}
		else if (bAggregate && Part)
		{
			AddPart(*Part);
			if (bStructural)
				for (FGuid OtherId : bInstall ? Part->HeldBy : Part->Holders)
					AddPart(Topology->Parts[Topology->PartById.FindChecked(OtherId)]);
		}
		else
			AddMember(Resolved.Target.Get());
		if (Parameters)
			for (const auto &Query : Parameters->AdditionalResources)
			{
				TArray<UPrimitiveComponent *> Matches;
				if (!Topology || Query.IsEmpty())
					return Fail(EDIVEActionReason::TopologyMismatch);
				Topology->Resolve(Query, Matches);
				if (Matches.IsEmpty())
					return Fail(EDIVEActionReason::TargetLost);
				for (auto *Member : Matches)
				{
					const auto *Additional = Topology->FindPart(Member);
					if (!Additional || !State->ValidateProjection(Member))
					{
						State->NotifyExternalChange();
						return Fail(EDIVEActionReason::TopologyMismatch);
					}
					AddPart(*Additional);
				}
			}
	}
	// Readonly hooks cannot acquire a mutation permit or inherit another execution's permission.
	if (Parameters)
	{
		TGuardValue<bool> Guard(bEvaluating, true);
		TStrongObjectPtr<UDIVEDeviceAction> Evaluator(GetEvaluator(Source));
		if (!Evaluator)
			return Fail(EDIVEActionReason::InvalidAction);
		FDIVEActionWorldScope WorldScope(Evaluator.Get(), World);
		const bool bCondition = !Evaluator->Condition || Evaluator->Condition->Evaluate(Resolved);
		FDIVEActionPredicateScope PredicateScope(Evaluator.Get(), bCondition);
		const auto Display = Evaluator->GetDisplayState(Resolved);
		Prepared.Availability.bVisible = Display.bVisible;
		Prepared.Availability.bChecked = Display.bChecked;
		Prepared.Availability.DisplayName = Display.DisplayName;
		if (HostReason != EDIVEActionReason::None)
			return Fail(HostReason);
		if (StructuralReason != EDIVEActionReason::None)
			return Fail(StructuralReason);
		if (!bCondition)
			return Fail(EDIVEActionReason::ConditionFailed);
		if (Prepared.bRequiresClaim)
		{
			auto *Arbiter = World->GetSubsystem<UDIVEResourceClaimsSubsystem>();
			if (!Arbiter || !Arbiter->CanAcquire(MakeClaimRequest(Prepared)))
				return Fail(EDIVEActionReason::Busy);
		}
		if (!Display.bEnabled || !Evaluator->CanExecute(Resolved))
			return Fail(EDIVEActionReason::PreconditionFailed);
	}
	else
	{
		if (HostReason != EDIVEActionReason::None)
			return Fail(HostReason);
		if (StructuralReason != EDIVEActionReason::None)
			return Fail(StructuralReason);
		auto *Arbiter = World->GetSubsystem<UDIVEResourceClaimsSubsystem>();
		if (!Arbiter || !Arbiter->CanAcquire(MakeClaimRequest(Prepared)))
			return Fail(EDIVEActionReason::Busy);
	}
	if (bShuttingDown || !IsHostValid(Host))
		return Fail(bShuttingDown ? EDIVEActionReason::DeviceLost : EDIVEActionReason::HostLost);
	if (Prepared.Request.HasLostTarget() || Prepared.Resolved.HasLostTarget())
		return Fail(EDIVEActionReason::TargetLost);
	for (const auto &Dependency : Prepared.Dependencies)
		if (!Dependency.IsValid())
			return Fail(EDIVEActionReason::TargetLost);
	if (Prepared.ConfigurationRevision != ConfigurationRevision ||
	    Prepared.StateRevision != int64(State->GetStateRevision()) ||
	    (Topology && Prepared.TopologyRevision != int64(State->GetTopologyRevision())))
		return Fail(EDIVEActionReason::TopologyMismatch);
	Prepared.Availability.bEnabled = true;
	Prepared.Availability.Reason = EDIVEActionReason::None;
	return Prepared;
}
