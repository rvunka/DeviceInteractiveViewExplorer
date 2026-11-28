// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "Subsystems/WorldSubsystem.h"
#include "DIVEMonitorSession.h"
#include "DIVESessionSubsystem.generated.h"
/** Stateless legacy adapter. All mutable camera/input state belongs to LocalPlayer. */
UCLASS()
class DIVERUNTIME_API UDIVESessionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
  public:
	UFUNCTION(BlueprintPure, Category = "DIVE") bool IsSessionActive() const;
	UFUNCTION(BlueprintPure, Category = "DIVE") UDIVEInspectableComponent *GetActiveInspectable() const;
	UFUNCTION(BlueprintPure, Category = "DIVE") AActor *GetActiveDeviceHost() const;
	UFUNCTION(BlueprintCallable, Category = "DIVE",
	          meta = (DeprecatedFunction, DeprecationMessage = "Use RequestInspection with an explicit Controller"))
	bool TryBeginSession(AActor *DeviceHost, UDIVEInspectableComponent *Device, const FDIVESessionParams &Params);
	UFUNCTION(BlueprintCallable, Category = "DIVE",
	          meta = (DeprecatedFunction, DeprecationMessage = "End the owning LocalPlayer MonitorSession"))
	void EndSession(EDIVESessionEndReason Reason = EDIVESessionEndReason::UserExit);
};
