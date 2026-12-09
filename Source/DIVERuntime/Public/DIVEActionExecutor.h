// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "DIVEActionExecution.h"
#include "DIVEResourceClaimsSubsystem.h"
#include "DIVEActionExecutor.generated.h"

UCLASS(Transient, BlueprintType)
class DIVERUNTIME_API UDIVEActionExecutor : public UObject
{
	GENERATED_BODY()
  public:
	UPROPERTY(BlueprintAssignable, Category = "DIVE|Execution") FOnDIVEActionEvent OnActionEvent;
	UFUNCTION(BlueprintCallable, Category = "DIVE|Execution") FDIVEActionHostHandle RegisterHost(UObject *Owner);
	UFUNCTION(BlueprintCallable, Category = "DIVE|Execution")
	FDIVEActionHostHandle RegisterHostWithCapabilities(UObject *Owner, const FDIVEHostCapabilities &Capabilities);
	UFUNCTION(BlueprintCallable, Category = "DIVE|Execution")
	FDIVEActionResult ReservePart(const FDIVEActionHostHandle &Host, FGuid PartId);
	/** Atomic ownership transfer; the arbiter receipt never releases its resource set. */
	UFUNCTION(BlueprintCallable, Category = "DIVE|Execution")
	FDIVEActionResult TransferReservation(const FDIVEActionHostHandle &Host, const FDIVEExecutionHandle &Handle,
	                                      const FDIVEActionHostHandle &Successor);
	UFUNCTION(BlueprintCallable, Category = "DIVE|Execution")
	FDIVEActionResult ReleaseHost(const FDIVEActionHostHandle &Host);
	FDIVEPreparedInvocation PrepareInvocation(UWorld *World, const FDIVEActionHostHandle &Host,
	                                          UDIVEDeviceAction *Source, const FDIVEActionContext &Context);
	UFUNCTION(BlueprintCallable, Category = "DIVE|Execution")
	FDIVEActionResult Submit(const FDIVEPreparedInvocation &Prepared);
	UFUNCTION(BlueprintCallable, Category = "DIVE|Execution")
	FDIVEActionResult UpdateAction(const FDIVEActionHostHandle &Host, const FDIVEExecutionHandle &Handle,
	                               const FDIVEInteractionUpdate &Update);
	UFUNCTION(BlueprintCallable, Category = "DIVE|Execution")
	FDIVEActionResult EndAction(const FDIVEActionHostHandle &Host, const FDIVEExecutionHandle &Handle,
	                            bool bCommit = true, EDIVEActionReason EndReason = EDIVEActionReason::None);
	UFUNCTION(BlueprintPure, Category = "DIVE|Execution")
	FDIVEActionResult GetActionResult(const FDIVEActionHostHandle &Host, const FDIVEExecutionHandle &Handle) const;
	UFUNCTION(BlueprintPure, Category = "DIVE|Execution")
	UDIVEActionExecution *GetExecution(const FDIVEActionHostHandle &Host, const FDIVEExecutionHandle &Handle) const;
	bool Begin(UWorld *World, UDIVEInspectableComponent *Device, FDIVEContinuousActionSlot &Slot,
	           UDIVEDeviceAction *Source, const FDIVEActionContext &Context, UObject *HostOwner = nullptr,
	           FDIVEActionResult *OutResult = nullptr);
	void Update(FDIVEContinuousActionSlot &Slot, const FDIVEInteractionUpdate &Update);
	void End(FDIVEContinuousActionSlot &Slot, bool bCommit);
	void RetireDevice(TFunction<void()> Cleanup);
	void InvalidateDefinitions(EDIVEActionReason Reason = EDIVEActionReason::TopologyMismatch);
	bool EvaluateCanExecute(UDIVEDeviceAction *Source, const FDIVEActionContext &Context, UWorld *World,
	                        const FDIVEActionHostHandle &Host = {});
	FDIVEActionDisplayState EvaluateDisplayState(UDIVEDeviceAction *Source, const FDIVEActionContext &Context,
	                                             UWorld *World, const FDIVEActionHostHandle &Host = {});
	void HandleValue(UDIVEDeviceAction *Action, const FDIVEInteractionValue &Value);
	bool IsTopologyMutationSafe() const
	{
		return !bEvaluating && !bDraining && !IsDispatching();
	}
	virtual void BeginDestroy() override;

  private:
	FDIVEPreparedInvocation PrepareInternal(UWorld *World, const FDIVEActionHostHandle &Host, UDIVEDeviceAction *Source,
	                                        const FDIVEActionContext &Context, FGuid ReservationPartId = {});
	FDIVEPreparedInvocation Reprepare(const FDIVEPreparedInvocation &Prepared);
	FDIVEResourceClaimRequest MakeClaimRequest(const FDIVEPreparedInvocation &Prepared) const;
	bool IsInvocationLive(const UDIVEActionExecution *Execution) const;
	bool ResolveOwnedContext(UWorld *World, UDIVEInspectableComponent *Device, FDIVEActionContext &Context) const;
	bool IsHostValid(const FDIVEActionHostHandle &Host) const;
	UDIVEActionExecution *ResolveHandle(const FDIVEActionHostHandle &Host, const FDIVEExecutionHandle &Handle,
	                                    EDIVEActionReason &Reason) const;
	FDIVEActionResult SubmitInternal(const FDIVEPreparedInvocation &Prepared, FDIVEContinuousActionSlot *PublishSlot);
	void Start(UDIVEActionExecution *Execution);
	void RefreshDefinitionCache();
	UDIVEActionDefinition *GetDefinition(UDIVEDeviceAction *Source);
	UDIVEDeviceAction *GetEvaluator(UDIVEDeviceAction *Source);
	void Finish(UDIVEActionExecution *Execution, bool bCommit, bool bFailed = false);
	bool Retarget(UDIVEInspectableComponent *Device, const UDIVEDeviceAction *Action,
	              FDIVEActionContext &Context) const;
	bool IsDispatching() const;
	void DrainCommands();
	void ScheduleDrain();
	void QueueEnd(UDIVEActionExecution *Execution, bool bCommit, EDIVEActionReason Reason = EDIVEActionReason::None);
	void ApplyUpdate(UDIVEActionExecution *Execution, const FDIVEInteractionUpdate &Update);
	void Publish(UDIVEActionExecution *Execution, EDIVEActionEventType Type, const FDIVEInteractionValue &Value = {});
	void PublishValue(UDIVEActionExecution *Execution, const FDIVEInteractionValue &Value);
	enum class ECommand : uint8
	{
		Start,
		Update,
		End,
		Invalidate
	};
	using FUpdateLineage = TArray<TWeakObjectPtr<UDIVEActionExecution>, TInlineAllocator<4>>;
	struct FCommand
	{
		ECommand Type;
		TWeakObjectPtr<UDIVEActionExecution> Execution;
		FDIVEInteractionUpdate Frame;
		FUpdateLineage UpdateAncestors;
	};
	TArray<FCommand> Commands;
	FUpdateLineage UpdateLineage;
	struct FHostRegistration
	{
		TWeakObjectPtr<UObject> Owner;
		FDIVEHostCapabilities Capabilities;
	};
	TMap<FGuid, FHostRegistration> Hosts;
	FTSTicker::FDelegateHandle ScheduledDrain;
	int64 ConfigurationRevision = 1;
	int64 CachedConfigurationRevision = 1;
	UPROPERTY(Transient) TArray<TObjectPtr<UDIVEActionDefinition>> Definitions;
	UPROPERTY(Transient) TArray<TObjectPtr<UDIVEDeviceAction>> Evaluators;
	UPROPERTY(Transient) TArray<TObjectPtr<UDIVEActionExecution>> Executions;
	bool bEvaluating = false;
	bool bDraining = false;
	bool bShuttingDown = false;
	TFunction<void()> DeviceRetirementCleanup;
};
