// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"
#include "DIVEHostCapabilities.generated.h"
UENUM(BlueprintType, meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class EDIVEHostCapability : uint8
{
	None = 0,
	Mutate = 1,
	Focus = 2,
	Isolate = 4,
	Admin = 8,
	Physical = 16
};
UENUM(BlueprintType)
enum class EDIVEActionInputSource : uint8
{
	Script,
	Pointer,
	Touch,
	Controller
};
/** Declared abilities of this host. Registering the same owner never silently upgrades them. */
USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEHostCapabilities
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DIVE",
	          meta = (Bitmask, BitmaskEnum = "/Script/DIVECore.EDIVEHostCapability"))
	int32 Flags = int32(EDIVEHostCapability::Mutate);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DIVE")
	EDIVEActionInputSource InputSource = EDIVEActionInputSource::Script;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DIVE")
	bool bPhysicalBackendAvailable = false;
	static constexpr int32 ValidFlags = int32(EDIVEHostCapability::Mutate) | int32(EDIVEHostCapability::Focus) |
	                                    int32(EDIVEHostCapability::Isolate) | int32(EDIVEHostCapability::Admin) |
	                                    int32(EDIVEHostCapability::Physical);
	bool Contains(int32 Required) const
	{
		return (Flags & Required) == Required;
	}
};
