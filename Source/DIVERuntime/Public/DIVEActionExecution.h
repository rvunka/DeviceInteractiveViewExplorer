// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DIVEDeviceAction.h"
#include "DIVEActionProtocol.h"
#include "UObject/Object.h"
#include "DIVEActionExecution.generated.h"

class UDIVEInspectableComponent;
class UDIVEActionDefinition;
class UDIVEActionExecutor;
class UWorld;

UENUM(BlueprintType)
enum class EDIVEExecutionPhase : uint8
{
	Preparing,
	Starting,
	Active,
	Ending,
	Completed,
	Cancelled,
	Failed
};

/** One invocation; strategy/context/delegates never live on the compiled definition. */
UCLASS(Transient, BlueprintType)
class DIVERUNTIME_API UDIVEActionExecution : public UObject
{
	GENERATED_BODY()
  public:
	UFUNCTION(BlueprintPure, Category = "DIVE|Execution")
	EDIVEExecutionPhase GetPhase() const
	{
		return Phase;
	}
	UFUNCTION(BlueprintPure, Category = "DIVE|Execution")
	UDIVEDeviceAction *GetAction() const
	{
		return Strategy;
	}
	const UDIVEActionDefinition *GetDefinition() const
	{
		return Definition;
	}
	bool IsTerminal() const
	{
		return Phase == EDIVEExecutionPhase::Completed || Phase == EDIVEExecutionPhase::Cancelled ||
		       Phase == EDIVEExecutionPhase::Failed;
	}
	UFUNCTION(BlueprintPure, Category = "DIVE|Execution")
	FDIVEExecutionHandle GetHandle() const
	{
		return Handle;
	}
	UFUNCTION(BlueprintPure, Category = "DIVE|Execution")
	FDIVEActionHostHandle GetHost() const
	{
		return Host;
	}
	UFUNCTION(BlueprintPure, Category = "DIVE|Execution")
	FDIVEActionContext GetContext() const
	{
		return Context.Resolve();
	}
	UFUNCTION(BlueprintCallable, Category = "DIVE|Execution")
	FDIVEActionResult RequestEnd(bool bCommit = true);
	UFUNCTION(BlueprintPure, Category = "DIVE|Execution")
	FDIVEActionResult GetResult() const;
	FGuid GetDeviceEpoch() const
	{
		return Handle.DeviceEpoch;
	}
	uint64 GetSequence() const
	{
		return static_cast<uint64>(Handle.Sequence);
	}

  private:
	friend class UDIVEActionExecutor;
	UPROPERTY(Transient) TObjectPtr<UDIVEActionDefinition> Definition;
	UPROPERTY(Transient) TObjectPtr<UDIVEDeviceAction> Strategy;
	TWeakObjectPtr<UDIVEInspectableComponent> Device;
	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<UPrimitiveComponent> Target;
	bool bHadTarget = false;
	EDIVEExecutionPhase Phase = EDIVEExecutionPhase::Preparing;
	bool bDispatching = false;
	bool bEndRequested = false;
	bool bCommitRequested = true;
	bool bStarted = false;
	UPROPERTY(Transient) FDIVEExecutionHandle Handle;
	UPROPERTY(Transient) FDIVEActionHostHandle Host;
	UPROPERTY(Transient) FDIVEPreparedInvocation Prepared;
	UPROPERTY(Transient) FDIVEActionContextSnapshot Context;
	UPROPERTY(Transient) TArray<FDIVEInteractionValue> PendingValues;
	EDIVEActionReason Reason = EDIVEActionReason::None;
	bool bAccepted = false;
};
