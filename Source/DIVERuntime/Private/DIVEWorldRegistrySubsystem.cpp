// Copyright (c) 2026. All Rights Reserved.
#include "DIVEWorldRegistrySubsystem.h"
#include "DIVECompiledDeviceTopology.h"
#include "DIVEInspectableComponent.h"
#include "DIVEDeviceRuntimeState.h"
#include "Components/PrimitiveComponent.h"
bool UDIVEWorldRegistrySubsystem::Publish(UDIVEInspectableComponent *Device, FGuid Epoch,
                                          const FDIVECompiledDeviceTopology &Topology)
{
	if (!IsInGameThread() || !IsValid(Device) || Device->GetWorld() != GetWorld())
		return false;
	// Validate the complete replacement before removing or adding any entry.
	for (const auto &Entry : Topology.Components)
	{
		if (!Entry.Component.IsValid() || Entry.Component->GetWorld() != GetWorld())
			return false;
		if (const auto *Existing = Index.Find(Entry.Component))
			if (Existing->Device.IsValid() && Existing->Device.Get() != Device)
				return false;
	}
	for (auto It = Index.CreateIterator(); It; ++It)
		if (!It.Key().IsValid() || !It.Value().Device.IsValid() || It.Value().Device.Get() == Device)
			It.RemoveCurrent();
	for (const auto &Entry : Topology.Components)
	{
		FDIVERegisteredPart Part;
		Part.Device = Device;
		Part.DeviceEpoch = Epoch;
		Part.PartId = Topology.FindPart(Entry.Component.Get())->Id;
		Index.Add(Entry.Component, Part);
	}
	return true;
}
void UDIVEWorldRegistrySubsystem::Remove(UDIVEInspectableComponent *Device, FGuid Epoch)
{
	if (!IsInGameThread())
		return;
	for (auto It = Index.CreateIterator(); It; ++It)
		if (!It.Key().IsValid() || !It.Value().Device.IsValid() ||
		    (It.Value().Device.Get() == Device && It.Value().DeviceEpoch == Epoch))
			It.RemoveCurrent();
}
bool UDIVEWorldRegistrySubsystem::Find(const UPrimitiveComponent *Primitive, FDIVERegisteredPart &Out) const
{
	Out = {};
	if (!IsInGameThread() || !IsValid(Primitive))
		return false;
	const auto *Found = Index.Find(const_cast<UPrimitiveComponent *>(Primitive));
	const auto *Device = Found ? Found->Device.Get() : nullptr;
	const auto *State = Device ? Device->FindRuntimeState() : nullptr;
	if (!State || !IsValid(Device->GetOwner()) || !State->IsDeviceRegistered() ||
	    State->GetDeviceEpoch() != Found->DeviceEpoch)
		return false;
	Out = *Found;
	return true;
}
