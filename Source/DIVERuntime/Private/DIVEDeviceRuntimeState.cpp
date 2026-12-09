// Copyright (c) 2026. All Rights Reserved.
#include "DIVEDeviceRuntimeState.h"
#include "DIVEInspectableComponent.h"
#include "DIVEWorldRegistrySubsystem.h"
#include "Engine/World.h"
#include "Components/PrimitiveComponent.h"

FDIVEPartInstallation *UDIVEDeviceRuntimeState::CaptureInstallation(UPrimitiveComponent *Root, FName BindingId,
                                                                    TArrayView<UPrimitiveComponent *const> Members)
{
	if (!IsInGameThread() || !IsValid(Root) || !Members.Contains(Root))
		return nullptr;
	if (FDIVEPartInstallation *Existing = Installations.Find(Root))
	{
		if (Existing->BindingId != BindingId || Existing->Rest.Num() != Members.Num())
			return nullptr;
		for (UPrimitiveComponent *Member : Members)
		{
			if (!IsValid(Member) || !Existing->Rest.Contains(Member))
				return nullptr;
		}
		return Existing;
	}
	if (bRegistered)
		return nullptr; // Registered baseline cannot be captured from a mutated scene.
	for (UPrimitiveComponent *Member : Members)
	{
		if (!IsValid(Member) || !IsValid(Member->GetAttachParent()) || FindInstallation(Member))
			return nullptr;
	}
	FDIVEPartInstallation Record;
	Record.Root = Root;
	Record.BindingId = BindingId;
	DIVEDisassembly::CaptureInstallRest(Members, Record.Rest);
	return &Installations.Add(Root, MoveTemp(Record));
}

FDIVEPartInstallation *UDIVEDeviceRuntimeState::FindInstallation(UPrimitiveComponent *Member)
{
	return const_cast<FDIVEPartInstallation *>(AsConst(*this).FindInstallation(Member));
}

const FDIVEPartInstallation *UDIVEDeviceRuntimeState::FindInstallation(const UPrimitiveComponent *Member) const
{
	if (!IsValid(Member))
		return nullptr;
	if (bRegistered)
	{
		const auto *Part = Topology.FindPart(Member);
		return Part ? Installations.Find(Part->Root) : nullptr;
	}
	for (const auto &Pair : Installations)
	{
		if (Pair.Key.IsValid() && Pair.Value.Rest.Contains(const_cast<UPrimitiveComponent *>(Member)))
			return &Pair.Value;
	}
	return nullptr;
}

bool UDIVEDeviceRuntimeState::InstallPart(UPrimitiveComponent *Root)
{
	if (!IsInGameThread())
		return false;
	FDIVEPartInstallation *Record = Installations.Find(Root);
	if (!Record || !Record->bDemounted)
		return false;
	// ApplyInstall consumes its working map. The authored record remains immutable.
	auto Pending = Record->Rest;
	if (!DIVEDisassembly::ApplyInstall(Pending))
		return false;
	for (const auto &Pair : Record->Rest)
		if (FDrivenPrimitiveRest *Control = DrivenRest.Find(Pair.Key.Get()))
		{
			Control->CommittedTurns = 0.f;
			Control->CommittedAngleDegrees = 0.f;
			Control->RelativeTransform = Pair.Value.RelativeToParent;
		}
	Record->bDemounted = false;
	NotifyStateChanged(Root, true);
	return true;
}

void FDrivenRestStore::Compact()
{
	for (auto It = Rests.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

FDrivenPrimitiveRest &FDrivenRestStore::GetOrCapture(const UPrimitiveComponent *Target)
{
	Compact();
	const TWeakObjectPtr<const UPrimitiveComponent> Key(Target);
	if (FDrivenPrimitiveRest *Found = Rests.Find(Key))
	{
		return *Found;
	}

	FDrivenPrimitiveRest Added;
	if (Target)
	{
		Added.RelativeTransform = Target->GetRelativeTransform();
	}
	return Rests.Add(Key, MoveTemp(Added));
}

FDrivenPrimitiveRest *FDrivenRestStore::Find(const UPrimitiveComponent *Target)
{
	if (!Target)
	{
		return nullptr;
	}
	return Rests.Find(TWeakObjectPtr<const UPrimitiveComponent>(Target));
}

void FDrivenRestStore::CommitAngle(const UPrimitiveComponent *Target, const float AngleDegrees)
{
	if (FDrivenPrimitiveRest *Found = Find(Target))
	{
		if (Found->CommittedAngleDegrees != AngleDegrees && Owner.IsValid())
			Owner->NotifyStateChanged(Target);
		Found->CommittedAngleDegrees = AngleDegrees;
	}
}

void FDrivenRestStore::CommitTurns(const UPrimitiveComponent *Target, const float Turns)
{
	if (FDrivenPrimitiveRest *Found = Find(Target))
	{
		if (Found->CommittedTurns != Turns && Owner.IsValid())
			Owner->NotifyStateChanged(Target);
		Found->CommittedTurns = Turns;
	}
}

bool UDIVEDeviceRuntimeState::PublishTopology(FDIVECompiledDeviceTopology &&Candidate)
{
	auto *Device = Cast<UDIVEInspectableComponent>(GetOuter());
	if (!IsInGameThread() || !Device || !Device->GetWorld())
		return false;
	auto *Registry = Device->GetWorld()->GetSubsystem<UDIVEWorldRegistrySubsystem>();
	if (!Registry || !Registry->Publish(Device, DeviceEpoch, Candidate))
		return false;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FDIVEPartInstallation> NewInstallations;
	for (const auto &Part : Candidate.Parts)
	{
		if (!Part.bStructural && !Candidate.Independent.Contains(Part.Root))
			continue;
		FDIVEPartInstallation Record;
		if (const auto *Old = Installations.Find(Part.Root))
			Record = *Old;
		else
		{
			Record.Root = Part.Root;
			Record.BindingId = Part.BindingId;
			for (const auto &Member : Part.Members)
				Record.Rest.Add(Member, Candidate.Components[Candidate.ComponentIndex.FindChecked(Member)].Rest);
		}
		NewInstallations.Add(Part.Root, MoveTemp(Record));
	}
	for (const auto &Entry : Candidate.Components)
	{
		auto &Rest = DrivenRest.Rests.FindOrAdd(Entry.Component.Get());
		if (!bRegistered || !Topology.ComponentIndex.Contains(Entry.Component))
			Rest.RelativeTransform = Entry.Rest.RelativeToParent;
	}
	Installations = MoveTemp(NewInstallations);
	Topology = MoveTemp(Candidate);
	bRegistered = true;
	bTopologyDirty = false;
	++TopologyRevision;
	NotifyPresentationChanged();
	return true;
}
void UDIVEDeviceRuntimeState::UnregisterDevice()
{
	if (!IsInGameThread())
		return;
	auto *Device = Cast<UDIVEInspectableComponent>(GetOuter());
	if (Device && Device->GetWorld())
		if (auto *Registry = Device->GetWorld()->GetSubsystem<UDIVEWorldRegistrySubsystem>())
			Registry->Remove(Device, DeviceEpoch);
	bRegistered = false;
	bTopologyDirty = false;
	Topology = {};
	Installations.Reset();
	DrivenRest.Rests.Reset();
	DeviceEpoch = FGuid::NewGuid();
	NextExecutionSequence = 0;
	++TopologyRevision;
	++StateRevision;
	NotifyPresentationChanged();
}
bool UDIVEDeviceRuntimeState::IsPartSeated(const UPrimitiveComponent *Member) const
{
	if (const auto *Record = FindInstallation(Member))
		return !Record->bDemounted;
	return Member && Member->GetAttachParent();
}
bool UDIVEDeviceRuntimeState::ValidateProjection(const UPrimitiveComponent *Target) const
{
	if (!bRegistered)
		return true; // Ownerless native adapter fixtures do not register a scene.
	if (bTopologyDirty)
		return false;
	const auto *Part = Target ? Topology.FindPart(Target) : nullptr;
	if (Target && !Part)
		return false;
	auto Check = [&](const FDIVECompiledComponent &Entry) {
		auto *Component = Entry.Component.Get();
		if (!Component)
			return false;
		const auto *Record = FindInstallation(Component);
		// Disposition owns detached projection; seated controls may change transform but not parent/socket.
		if (Record && Record->bDemounted)
			return true;
		return Component->GetAttachParent() == Entry.Rest.FormerParent.Get() &&
		       Component->GetAttachSocketName() == Entry.Rest.SocketName && !Entry.Rest.FormerParent.IsStale();
	};
	if (Part)
	{
		for (const auto &Member : Part->Members)
			if (!Check(Topology.Components[Topology.ComponentIndex.FindChecked(Member)]))
				return false;
	}
	else
		for (const auto &Entry : Topology.Components)
			if (!Check(Entry))
				return false;
	return true;
}

void UDIVEDeviceRuntimeState::NotifyPresentationChanged(const UPrimitiveComponent *Member, bool bStructureChanged)
{
	FPresentationChange Change;
	Change.Revision = ++PresentationRevision;
	Change.bStructureChanged = bStructureChanged;
	const auto *Part = Member ? Topology.FindPart(Member) : nullptr;
	Change.bFull = !Part;
	if (Part)
	{
		Change.Parts.Add(Part->Id);
		// A holder changes the availability/status of every transitive held-by ancestor.
		TArray<FGuid> Pending = Part->HeldBy;
		for (int32 I = 0; I < Pending.Num(); ++I)
			if (!Change.Parts.Contains(Pending[I]))
			{
				Change.Parts.Add(Pending[I]);
				if (const auto *Index = Topology.PartById.Find(Pending[I]))
					Pending.Append(Topology.Parts[*Index].HeldBy);
			}
	}
	if (PresentationChanges.Num() == 64)
		PresentationChanges.RemoveAt(0);
	PresentationChanges.Add(MoveTemp(Change));
}
void UDIVEDeviceRuntimeState::NotifyStateChanged(const UPrimitiveComponent *Member, bool bStructureChanged)
{
	++StateRevision;
	NotifyPresentationChanged(Member, bStructureChanged);
}
bool UDIVEDeviceRuntimeState::ReadPresentationChanges(uint64 Since, TSet<FGuid> &Parts, bool &bStructureChanged) const
{
	Parts.Reset();
	bStructureChanged = false;
	if (Since > PresentationRevision || (PresentationChanges.Num() && Since + 1 < PresentationChanges[0].Revision))
		return false;
	for (const auto &Change : PresentationChanges)
		if (Change.Revision > Since)
		{
			if (Change.bFull)
				return false;
			Parts.Append(Change.Parts);
			bStructureChanged |= Change.bStructureChanged;
		}
	return true;
}
