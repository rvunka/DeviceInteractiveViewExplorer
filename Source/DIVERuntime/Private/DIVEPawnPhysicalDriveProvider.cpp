// Copyright (c) 2026. All Rights Reserved.
#include "DIVEPawnPhysicalDriveProvider.h"
#include "UObject/StrongObjectPtr.h"
void UDIVEPawnPhysicalDriveProvider::InitializeOnPawn(AActor *)
{
}
void UDIVEPawnPhysicalDriveProvider::ShutdownOnPawn()
{
	if (CurrentHandle.IsSet())
		EndDrive(CurrentHandle, false);
}
void UDIVEPawnPhysicalDriveProvider::TickDrive(float)
{
}
FDIVEActionAvailability UDIVEPawnPhysicalDriveProvider::PrepareDrive(const FDIVEPawnPhysicalDriveContext &Context) const
{
	FDIVEActionAvailability A;
	A.bVisible = true;
	A.bEnabled = false;
	if (!IsInGameThread())
		A.Reason = EDIVEActionReason::WrongThread;
	else if (bPreparing)
		A.Reason = EDIVEActionReason::ReentrantCommand;
	else if (!HasPhysicalBackend() || !Implements<UDIVEPawnPhysicalDrive>())
		A.Reason = EDIVEActionReason::MissingBackend;
	else if (CurrentHandle.IsSet() || bEnding)
		A.Reason = EDIVEActionReason::Busy;
	else if (!IsValid(Context.HitComponent))
		A.Reason = EDIVEActionReason::TargetLost;
	else
	{
		TStrongObjectPtr<UDIVEPawnPhysicalDriveProvider> KeepAlive(const_cast<UDIVEPawnPhysicalDriveProvider *>(this));
		TGuardValue<bool> Preparing(bPreparing, true);
		if (!IDIVEPawnPhysicalDrive::Execute_CanBeginPawnPhysicalDrive(
		        const_cast<UDIVEPawnPhysicalDriveProvider *>(this), Context))
			A.Reason = EDIVEActionReason::PreconditionFailed;
		else if (!IsValid(Context.HitComponent))
			A.Reason = EDIVEActionReason::TargetLost;
		else
		{
			A.bEnabled = true;
			A.Reason = EDIVEActionReason::None;
		}
	}
	return A;
}
FDIVEDriveResult UDIVEPawnPhysicalDriveProvider::BeginDrive(const FDIVEPawnPhysicalDriveContext &Context)
{
	FDIVEDriveResult R;
	const auto A = PrepareDrive(Context);
	R.Reason = A.Reason;
	if (!A.bEnabled)
		return R;
	TStrongObjectPtr<UDIVEPawnPhysicalDriveProvider> KeepAlive(this);
	CurrentHandle.Token = FGuid::NewGuid();
	CurrentHandle.Provider = this;
	R.Handle = CurrentHandle;
	LastDriveFailure = EDIVEActionReason::BeginFailed;
	bStarting = true;
	bPendingEnd = false;
	bPendingCommit = true;
	const bool Began = IDIVEPawnPhysicalDrive::Execute_BeginPawnPhysicalDrive(this, Context);
	bStarting = false;
	if (!Began)
	{
		CurrentHandle = {};
		R.Handle = {};
		R.Status = EDIVEActionStatus::Failed;
		R.Reason = LastDriveFailure;
		return R;
	}
	if (!CurrentHandle.Matches(R.Handle))
	{
		R.Status = EDIVEActionStatus::Cancelled;
		R.Reason = EDIVEActionReason::LeaseLost;
		return R;
	}
	if (bPendingEnd)
		return EndDrive(R.Handle, bPendingCommit);
	R.Status = EDIVEActionStatus::Active;
	R.Reason = EDIVEActionReason::None;
	return R;
}
FDIVEDriveResult UDIVEPawnPhysicalDriveProvider::UpdateDrive(const FDIVEDriveHandle &Handle,
                                                             const FDIVEInteractionUpdate &Frame)
{
	FDIVEDriveResult R;
	R.Handle = Handle;
	if (!IsInGameThread())
	{
		R.Reason = EDIVEActionReason::WrongThread;
		return R;
	}
	if (!Handle.IsSet() || Handle.Provider.Get() != this || Handle.Token != CurrentHandle.Token)
	{
		R.Reason = EDIVEActionReason::StaleHandle;
		return R;
	}
	TStrongObjectPtr<UDIVEPawnPhysicalDriveProvider> KeepAlive(this);
	ApplyDriveFrame(Frame);
	if (!CurrentHandle.Matches(R.Handle))
	{
		R.Status = EDIVEActionStatus::Cancelled;
		R.Reason = EDIVEActionReason::LeaseLost;
		return R;
	}
	R.Status = EDIVEActionStatus::Active;
	R.Reason = EDIVEActionReason::None;
	return R;
}
FDIVEDriveResult UDIVEPawnPhysicalDriveProvider::EndDrive(const FDIVEDriveHandle &Handle, bool bCommit)
{
	FDIVEDriveResult R;
	R.Handle = Handle;
	if (!IsInGameThread())
	{
		R.Reason = EDIVEActionReason::WrongThread;
		return R;
	}
	if (!Handle.IsSet() || Handle.Provider.Get() != this || Handle.Token != CurrentHandle.Token)
	{
		R.Reason = EDIVEActionReason::StaleHandle;
		return R;
	}
	if (bStarting)
	{
		bPendingEnd = true;
		bPendingCommit &= bCommit;
		R.Status = EDIVEActionStatus::Ending;
		R.Reason = EDIVEActionReason::None;
		return R;
	}
	TStrongObjectPtr<UDIVEPawnPhysicalDriveProvider> KeepAlive(this);
	CurrentHandle = {};
	{
		TGuardValue<bool> Ending(bEnding, true);
		IDIVEPawnPhysicalDrive::Execute_EndPawnPhysicalDrive(this, bCommit);
	}
	R.Status = bCommit ? EDIVEActionStatus::Completed : EDIVEActionStatus::Cancelled;
	R.Reason = bCommit ? EDIVEActionReason::None : EDIVEActionReason::Cancelled;
	OnDriveEnded.Broadcast(R);
	return R;
}

FDIVEDriveResult UDIVEPawnPhysicalDriveProvider::TransferDrive(const FDIVEDriveHandle &Handle,
                                                               UDIVEPawnPhysicalDriveProvider *Successor)
{
	FDIVEDriveResult R;
	if (!IsInGameThread())
	{
		R.Reason = EDIVEActionReason::WrongThread;
		return R;
	}
	if (!Handle.IsSet() || Handle.Provider.Get() != this || Handle.Token != CurrentHandle.Token)
	{
		R.Reason = EDIVEActionReason::StaleHandle;
		return R;
	}
	if (!IsValid(Successor) || Successor == this || Successor->CurrentHandle.IsSet() || Successor->bStarting ||
	    Successor->bEnding || bStarting || bEnding)
	{
		R.Reason = EDIVEActionReason::InvalidHost;
		return R;
	}
	TStrongObjectPtr<UDIVEPawnPhysicalDriveProvider> KeepAlive(this);
	TStrongObjectPtr<UDIVEPawnPhysicalDriveProvider> KeepSuccessorAlive(Successor);
	if (!TransferDriveBackend(Successor))
	{
		R.Reason = EDIVEActionReason::LeaseDenied;
		return R;
	}
	CurrentHandle = {};
	Successor->CurrentHandle.Token = FGuid::NewGuid();
	Successor->CurrentHandle.Provider = Successor;
	R.Handle = Successor->CurrentHandle;
	R.Status = EDIVEActionStatus::Active;
	R.Reason = EDIVEActionReason::None;
	FDIVEDriveResult Ended;
	Ended.Handle = Handle;
	Ended.Status = EDIVEActionStatus::Completed;
	Ended.Reason = EDIVEActionReason::None;
	OnDriveEnded.Broadcast(Ended);
	if (!Successor->CurrentHandle.Matches(R.Handle))
	{
		R.Status = EDIVEActionStatus::Cancelled;
		R.Reason = EDIVEActionReason::LeaseLost;
	}
	return R;
}

void UDIVEPawnPhysicalDriveProvider::RevokeDriveHandle(EDIVEActionReason Reason)
{
	if (!CurrentHandle.IsSet())
		return;
	FDIVEDriveResult R;
	R.Handle = CurrentHandle;
	R.Status = EDIVEActionStatus::Cancelled;
	R.Reason = Reason;
	CurrentHandle = {};
	OnDriveEnded.Broadcast(R);
}

EDIVEActionReason UDIVEPawnPhysicalDriveProvider::ValidateSetup(AActor *Owner, FString &Error) const
{
	if (!IsValid(Owner))
	{
		Error = TEXT("Provider.Owner: expected owning Pawn");
		return EDIVEActionReason::InvalidHost;
	}
	if (!HasPhysicalBackend())
	{
		Error = TEXT("Provider.Backend: Physical unavailable; Interact remains available");
		return EDIVEActionReason::MissingBackend;
	}
	return EDIVEActionReason::None;
}
