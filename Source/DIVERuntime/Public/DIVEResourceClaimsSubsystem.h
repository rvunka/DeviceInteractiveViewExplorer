// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIVEResourceClaimsSubsystem.generated.h"
/** A reservation owns all keys or none. Epoch-exclusive requests also exclude independent controls. */
struct FDIVEResourceClaimRequest
{
	FGuid DeviceEpoch;
	TArray<FString> Keys;
	bool bWholeDevice = false;
};
/** World-scoped arbitration only; weak receipts, no device state, camera, input or tick. */
UCLASS()
class DIVERUNTIME_API UDIVEResourceClaimsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
  public:
	bool CanAcquire(const FDIVEResourceClaimRequest &Request, const UObject *Owner = nullptr) const;
	bool TryAcquire(const FDIVEResourceClaimRequest &Request, UObject *Owner);
	void Release(UObject *Owner);
	uint64 GetRevision()
	{
		if (IsInGameThread())
			Compact();
		return Revision;
	}

  private:
	struct FDeviceOwners
	{
		TSet<TWeakObjectPtr<UObject>> Owners;
		TWeakObjectPtr<UObject> Exclusive;
	};
	TMap<FGuid, FDeviceOwners> Devices;
	TMap<FString, TWeakObjectPtr<UObject>> Keys;
	TMap<TWeakObjectPtr<UObject>, FDIVEResourceClaimRequest> Requests;
	uint64 Revision = 0;
	void Compact();
};
