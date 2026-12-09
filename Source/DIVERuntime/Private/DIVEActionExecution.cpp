// Copyright (c) 2026. All Rights Reserved.
#include "DIVEActionExecution.h"
#include "DIVEActionExecutor.h"
#include "DIVEInspectableComponent.h"

FDIVEActionResult UDIVEActionExecution::GetResult() const
{
	FDIVEActionResult Result;
	Result.Handle = Handle;
	Result.Reason = Reason;
	Result.PartId = Prepared.PartId;
	switch (Phase)
	{
	case EDIVEExecutionPhase::Preparing:
		Result.Status = EDIVEActionStatus::Queued;
		break;
	case EDIVEExecutionPhase::Starting:
		Result.Status = EDIVEActionStatus::Starting;
		break;
	case EDIVEExecutionPhase::Active:
		Result.Status = EDIVEActionStatus::Active;
		break;
	case EDIVEExecutionPhase::Ending:
		Result.Status = EDIVEActionStatus::Ending;
		break;
	case EDIVEExecutionPhase::Completed:
		Result.Status = EDIVEActionStatus::Completed;
		break;
	case EDIVEExecutionPhase::Cancelled:
		Result.Status = EDIVEActionStatus::Cancelled;
		break;
	case EDIVEExecutionPhase::Failed:
		Result.Status = EDIVEActionStatus::Failed;
		break;
	}
	return Result;
}

FDIVEActionResult UDIVEActionExecution::RequestEnd(bool bCommit)
{
	FDIVEActionResult Result;
	if (!IsInGameThread())
	{
		Result.Reason = EDIVEActionReason::WrongThread;
		return Result;
	}
	UDIVEActionExecutor *Executor = Cast<UDIVEActionExecutor>(GetOuter());
	if (Executor)
		return Executor->EndAction(Host, Handle, bCommit);
	Result.Reason = EDIVEActionReason::StaleHandle;
	return Result;
}

namespace DIVEActionExecution
{
bool ExecuteResolvedAction(UWorld *World, UDIVEInspectableComponent *Device, FDIVEContinuousActionSlot &Slot,
                           UDIVEDeviceAction *Action, const FDIVEActionContext &Context, UObject *HostOwner,
                           FDIVEActionResult *OutResult)
{
	if (!IsInGameThread() || !IsValid(Device) || !IsValid(Action))
		return false;
	if (Action->IsA<UDIVEContinuousDeviceAction>())
		return Device->GetActionExecutor()->Begin(World, Device, Slot, Action, Context, HostOwner, OutResult);
	FDIVEContinuousActionSlot Instant;
	return Device->GetActionExecutor()->Begin(World, Device, Instant, Action, Context, HostOwner, OutResult);
}

bool TryBeginContinuousAction(UWorld *World, UDIVEInspectableComponent *Device, FDIVEContinuousActionSlot &Slot,
                              UDIVEContinuousDeviceAction *Action, const FDIVEActionContext &Context,
                              UObject *HostOwner, FDIVEActionResult *OutResult)
{
	return IsInGameThread() && IsValid(Device) &&
	       Device->GetActionExecutor()->Begin(World, Device, Slot, Action, Context, HostOwner, OutResult);
}

void UpdateContinuousAction(UWorld *, FDIVEContinuousActionSlot &Slot, const FDIVEInteractionUpdate &Update)
{
	if (!IsInGameThread())
		return;
	UDIVEActionExecution *Execution = Slot.Execution.Get();
	UDIVEActionExecutor *Executor = Execution ? Cast<UDIVEActionExecutor>(Execution->GetOuter()) : nullptr;
	if (Executor)
		Executor->Update(Slot, Update);
	else
		Slot.Reset();
}

void EndContinuousAction(UWorld *, UDIVEInspectableComponent *Device, FDIVEContinuousActionSlot &Slot, bool bCommit)
{
	if (!IsInGameThread())
		return;
	// The execution owns routing. A stale caller hint must not strand a live operation.
	(void)Device;
	UDIVEActionExecution *Execution = Slot.Execution.Get();
	UDIVEActionExecutor *Executor = Execution ? Cast<UDIVEActionExecutor>(Execution->GetOuter()) : nullptr;
	if (Executor)
		Executor->End(Slot, bCommit);
	else
		Slot.Reset();
}
} // namespace DIVEActionExecution
