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
