// Copyright (c) 2026. All Rights Reserved.
#include "DIVEResourceClaimsSubsystem.h"
bool UDIVEResourceClaimsSubsystem::CanAcquire(const FDIVEResourceClaimRequest &Request, const UObject *Owner) const
{
	if (!IsInGameThread() || !Request.DeviceEpoch.IsValid())
		return false;
	if (const auto *Device = Devices.Find(Request.DeviceEpoch))
	{
		if (Device->Exclusive.IsValid() && Device->Exclusive.Get() != Owner)
			return false;
		if (Request.bWholeDevice)
			for (const auto &Existing : Device->Owners)
				if (Existing.IsValid() && Existing.Get() != Owner)
					return false;
	}
	for (const auto &Key : Request.Keys)
		if (const auto *Existing = Keys.Find(Key))
			if (Existing->IsValid() && Existing->Get() != Owner)
				return false;
	return true;
}
void UDIVEResourceClaimsSubsystem::Compact()
{
	const int32 PreviousRequests = Requests.Num();
	for (auto It = Keys.CreateIterator(); It; ++It)
		if (!It.Value().IsValid())
			It.RemoveCurrent();
	for (auto It = Requests.CreateIterator(); It; ++It)
		if (!It.Key().IsValid())
			It.RemoveCurrent();
	for (auto It = Devices.CreateIterator(); It; ++It)
	{
		for (auto Owner = It.Value().Owners.CreateIterator(); Owner; ++Owner)
			if (!Owner->IsValid())
				Owner.RemoveCurrent();
		if (It.Value().Owners.IsEmpty())
			It.RemoveCurrent();
	}
	if (Requests.Num() != PreviousRequests)
		++Revision;
}
bool UDIVEResourceClaimsSubsystem::TryAcquire(const FDIVEResourceClaimRequest &Request, UObject *Owner)
{
	if (!IsInGameThread() || !IsValid(Owner))
		return false;
	Compact();
	if (Requests.Contains(Owner))
		return false; // Never overwrite a live reservation.
	if (!CanAcquire(Request, Owner))
		return false;
	Requests.Add(Owner, Request);
	++Revision;
	auto &Device = Devices.FindOrAdd(Request.DeviceEpoch);
	Device.Owners.Add(Owner);
	if (Request.bWholeDevice)
		Device.Exclusive = Owner;
	for (const auto &Key : Request.Keys)
		Keys.Add(Key, Owner);
	return true;
}
void UDIVEResourceClaimsSubsystem::Release(UObject *Owner)
{
	if (!IsInGameThread())
		return;
	const auto *Request = Requests.Find(Owner);
	if (!Request)
		return;
	for (const auto &Key : Request->Keys)
		if (const auto *Existing = Keys.Find(Key))
			if (Existing->Get() == Owner)
				Keys.Remove(Key);
	if (auto *Device = Devices.Find(Request->DeviceEpoch))
	{
		Device->Owners.Remove(Owner);
		if (Device->Exclusive.Get() == Owner)
			Device->Exclusive.Reset();
		if (Device->Owners.IsEmpty())
			Devices.Remove(Request->DeviceEpoch);
	}
	Requests.Remove(Owner);
	++Revision;
}
