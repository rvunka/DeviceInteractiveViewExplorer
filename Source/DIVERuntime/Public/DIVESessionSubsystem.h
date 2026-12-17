// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "Subsystems/WorldSubsystem.h"
#include "DIVESessionSubsystem.generated.h"
/** Read-only world query retained for ACTSRuntimeDev. No camera/input/session mutation API. */
UCLASS()
class DIVERUNTIME_API UDIVESessionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
  public:
	UFUNCTION(BlueprintPure, Category = "DIVE") bool IsSessionActive() const;
};
