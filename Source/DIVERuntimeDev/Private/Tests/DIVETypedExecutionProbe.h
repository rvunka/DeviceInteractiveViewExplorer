// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "DIVEActionExecution.h"
#include "DIVEActionExecutor.h"
#include "DIVEInspectableComponent.h"

// Test-owned observations of the public typed protocol; no runtime compatibility slot.
struct FTypedExecutionProbe
{
	TWeakObjectPtr<UDIVEActionExecution> Execution;
	TWeakObjectPtr<UDIVEContinuousDeviceAction> ActiveAction;
	bool IsActive() const
	{
		return Execution.IsValid() && !Execution->IsTerminal() && Execution->GetPhase() != EDIVEExecutionPhase::Ending;
	}
	void Reset()
	{
		Execution.Reset();
		ActiveAction.Reset();
	}
};
namespace DIVEExecutionProbe
{
inline bool Begin(UWorld *World, UDIVEInspectableComponent *Device, FTypedExecutionProbe &Probe,
                  UDIVEContinuousDeviceAction *Action, const FDIVEActionContext &Context)
{
	if (!IsInGameThread() || !IsValid(Device) || Probe.IsActive())
		return false;
	auto *Executor = Device->GetActionExecutor();
	if (!Executor->IsTopologyMutationSafe())
		return false;
	Probe.Reset();
	const auto Host = Executor->RegisterHost(Device);
	const auto Prepared = Executor->PrepareInvocation(World, Host, Action, Context);
	const auto Result = Executor->SubmitWithReceipt(Prepared, [&](const FDIVEActionResult &Receipt) {
		Probe.Execution = Executor->GetExecution(Host, Receipt.Handle);
	});
	if (Probe.Execution.IsValid() && !Probe.Execution->IsTerminal())
		Probe.ActiveAction = Cast<UDIVEContinuousDeviceAction>(Probe.Execution->GetAction());
	else
		Probe.Reset();
	return Result.IsAccepted();
}
inline void Update(UWorld *, FTypedExecutionProbe &Probe, const FDIVEInteractionUpdate &Update)
{
	if (!IsInGameThread())
		return;
	if (auto *Record = Probe.Execution.Get())
		if (auto *Executor = Cast<UDIVEActionExecutor>(Record->GetOuter()))
			Executor->UpdateAction(Record->GetHost(), Record->GetHandle(), Update);
	if (Probe.Execution.IsValid() && Probe.Execution->IsTerminal())
		Probe.Reset();
}
inline void End(UWorld *, UDIVEInspectableComponent *, FTypedExecutionProbe &Probe, bool bCommit)
{
	if (!IsInGameThread())
		return;
	if (auto *Record = Probe.Execution.Get())
		Record->RequestEnd(bCommit);
	if (Probe.Execution.IsValid() && Probe.Execution->IsTerminal())
		Probe.Reset();
}
} // namespace DIVEExecutionProbe
