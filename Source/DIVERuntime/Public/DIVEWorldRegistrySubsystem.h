// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIVEWorldRegistrySubsystem.generated.h"
class UDIVEInspectableComponent;
class UPrimitiveComponent;
struct FDIVECompiledDeviceTopology;
USTRUCT(BlueprintType)
struct DIVERUNTIME_API FDIVERegisteredPart
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	TWeakObjectPtr<UDIVEInspectableComponent> Device;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	FGuid DeviceEpoch;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	FGuid PartId;
};
/** Discovery only. No tick, camera, strong device links or duplicate mutable state. */
UCLASS()
class DIVERUNTIME_API UDIVEWorldRegistrySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
  public:
	bool Publish(UDIVEInspectableComponent *Device, FGuid Epoch, const FDIVECompiledDeviceTopology &Topology);
	void Remove(UDIVEInspectableComponent *Device, FGuid Epoch);
	bool Find(const UPrimitiveComponent *Primitive, FDIVERegisteredPart &Out) const;
	UFUNCTION(BlueprintPure, Category = "DIVE|Device")
	bool FindRegisteredPart(UPrimitiveComponent *Primitive, FDIVERegisteredPart &Out) const
	{
		return Find(Primitive, Out);
	}

  private:
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FDIVERegisteredPart> Index;
};
