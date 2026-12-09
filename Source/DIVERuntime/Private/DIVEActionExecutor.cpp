// Copyright (c) 2026. All Rights Reserved.
#include "DIVEActionExecutor.h"
#include "DIVEActionDefinition.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVEDisassembly.h"
#include "DIVEInspectableComponent.h"
#include "DIVEMonitorSession.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
FDIVEActionResult Reject(EDIVEActionReason Reason)
{
	FDIVEActionResult Result;
	Result.Reason = Reason;
	return Result;
}
} // namespace

FDIVEActionHostHandle UDIVEActionExecutor::RegisterHost(UObject *Owner)
{
	return RegisterHostWithCapabilities(Owner, FDIVEHostCapabilities());
}
FDIVEActionHostHandle UDIVEActionExecutor::RegisterHostWithCapabilities(UObject *Owner,
                                                                        const FDIVEHostCapabilities &Capabilities)
{
	FDIVEActionHostHandle Host;
	if ((Capabilities.Flags & ~FDIVEHostCapabilities::ValidFlags) != 0)
		return Host;
	if (!IsInGameThread() || !IsValid(Owner) || bEvaluating || bShuttingDown)
		return Host;
	UDIVEInspectableComponent *Device = Cast<UDIVEInspectableComponent>(GetOuter());
	if (!IsValid(Device) || (Device->GetOwner() && !IsValid(Device->GetOwner())) ||
	    (Owner->GetWorld() && Device->GetWorld() && Owner->GetWorld() != Device->GetWorld()))
		return Host;
	if (Device->IsDeviceRegistrationChanging())
		return Host;
	if (Device->GetOwner() && Device->RegisterDevice() != EDIVEActionReason::None)
		return Host;
	for (auto It = Hosts.CreateIterator(); It; ++It)
	{
		if (!It.Value().Owner.IsValid())
		{
			It.RemoveCurrent();
			continue;
		}
		if (It.Value().Owner.Get() == Owner)
		{
			Host.HostId = It.Key();
			break;
		}
	}
	if (!Host.HostId.IsValid())
	{
		Host.HostId = FGuid::NewGuid();
		Hosts.Add(Host.HostId, {Owner, Capabilities});
	}
	Host.Owner = Owner;
	Host.DeviceEpoch = Device->GetRuntimeState()->GetDeviceEpoch();
	return Host;
}

bool UDIVEActionExecutor::IsHostValid(const FDIVEActionHostHandle &Host) const
{
	const UDIVEInspectableComponent *Device = Cast<UDIVEInspectableComponent>(GetOuter());
	const auto *Owner = Hosts.Find(Host.HostId);
	return !bShuttingDown && IsValid(Device) && (!Device->GetOwner() || IsValid(Device->GetOwner())) &&
	       Device->FindRuntimeState() && Owner && Owner->Owner.IsValid() && Owner->Owner.Get() == Host.Owner.Get() &&
	       Host.DeviceEpoch == Device->FindRuntimeState()->GetDeviceEpoch();
}

FDIVEActionResult UDIVEActionExecutor::ReleaseHost(const FDIVEActionHostHandle &Host)
{
	if (!IsInGameThread())
		return Reject(EDIVEActionReason::WrongThread);
	if (!IsHostValid(Host))
		return Reject(EDIVEActionReason::InvalidHost);
	Hosts.Remove(Host.HostId);
	for (UDIVEActionExecution *Execution : Executions)
		if (Execution->Handle.HostId == Host.HostId)
			QueueEnd(Execution, false, EDIVEActionReason::HostLost);
	DrainCommands();
	FDIVEActionResult Result;
	Result.Status = EDIVEActionStatus::Completed;
	Result.Reason = EDIVEActionReason::None;
	return Result;
}

bool UDIVEActionExecutor::ResolveOwnedContext(UWorld *World, UDIVEInspectableComponent *Device,
                                              FDIVEActionContext &Context) const
{
	if (bShuttingDown || !IsValid(World) || !IsValid(Device) || GetOuter() != Device ||
	    (Device->GetOwner() && !IsValid(Device->GetOwner())))
		return false;
	if (Device->GetWorld() && Device->GetWorld() != World)
		return false;
	if (Context.SourceComponent && Context.SourceComponent != Device)
		return false;
	if (Device->GetOwner() && Context.DeviceHost && Context.DeviceHost != Device->GetOwner())
		return false;
	Context.SourceComponent = Device;
	if (!Context.DeviceHost)
		Context.DeviceHost = Device->GetOwner();
	return true;
}

bool UDIVEActionExecutor::IsDispatching() const
{
	for (const auto &Execution : Executions)
		if (Execution && Execution->bDispatching)
			return true;
	return false;
}

void UDIVEActionExecutor::RefreshDefinitionCache()
{
	if (CachedConfigurationRevision == ConfigurationRevision)
		return;
	Definitions.Reset();
	Evaluators.Reset();
	CachedConfigurationRevision = ConfigurationRevision;
}

UDIVEActionDefinition *UDIVEActionExecutor::GetDefinition(UDIVEDeviceAction *Source)
{
	RefreshDefinitionCache();
	if (!IsValid(Source))
		return nullptr;
	const UDIVEDeviceAction *Origin = Source->GetDefinitionSource();
	if (!IsValid(Origin))
		return nullptr;
	for (UDIVEActionDefinition *Definition : Definitions)
		if (Definition->GetSource() == Origin)
			return Definition;
	UDIVEActionDefinition *Definition = NewObject<UDIVEActionDefinition>(this);
	if (!Definition->Initialize(Origin))
		return nullptr;
	Definitions.Add(Definition);
	Evaluators.Add(Definition->CreateStrategy(this));
	return Definition;
}

UDIVEDeviceAction *UDIVEActionExecutor::GetEvaluator(UDIVEDeviceAction *Source)
{
	const int32 Index = Definitions.IndexOfByKey(GetDefinition(Source));
	return Evaluators.IsValidIndex(Index) ? Evaluators[Index].Get() : nullptr;
}

bool UDIVEActionExecutor::Retarget(UDIVEInspectableComponent *Device, const UDIVEDeviceAction *Action,
                                   FDIVEActionContext &Context) const
{
	if (!Action || Action->DriveTarget.IsEmpty())
		return Action != nullptr;
	UPrimitiveComponent *Target =
	    DIVEDisassembly::ResolveDriveTarget(Device, Action->DriveTarget, Context.Target.Get());
	if (!Target)
		return false;
	Context.Target = Target;
	Context.TargetKey = Target->GetFName();
	return true;
}

FDIVEPreparedInvocation UDIVEActionExecutor::PrepareInvocation(UWorld *World, const FDIVEActionHostHandle &Host,
                                                               UDIVEDeviceAction *Source,
                                                               const FDIVEActionContext &Context)
{
	return PrepareInternal(World, Host, Source, Context);
}
FDIVEPreparedInvocation UDIVEActionExecutor::Reprepare(const FDIVEPreparedInvocation &Prepared)
{
	return PrepareInternal(Prepared.World.Get(), Prepared.Host, Prepared.Source.Get(), Prepared.Request.Resolve(),
	                       Prepared.ReservationPartId);
}
FDIVEActionResult UDIVEActionExecutor::ReservePart(const FDIVEActionHostHandle &Host, FGuid PartId)
{
	if (!IsInGameThread())
		return Reject(EDIVEActionReason::WrongThread);
	auto *Device = Cast<UDIVEInspectableComponent>(GetOuter());
	if (!PartId.IsValid() || !Device)
		return Reject(EDIVEActionReason::InvalidRequest);
	return SubmitInternal(PrepareInternal(Device->GetWorld(), Host, nullptr, {}, PartId), nullptr);
}
FDIVEActionResult UDIVEActionExecutor::TransferReservation(const FDIVEActionHostHandle &Host,
                                                           const FDIVEExecutionHandle &Handle,
                                                           const FDIVEActionHostHandle &Successor)
{
	if (!IsInGameThread())
		return Reject(EDIVEActionReason::WrongThread);
	if (!IsTopologyMutationSafe() || bShuttingDown)
		return Reject(EDIVEActionReason::InvalidRequest);
	EDIVEActionReason Reason;
	auto *Execution = ResolveHandle(Host, Handle, Reason);
	if (!Execution)
		return Reject(Reason);
	if (!IsHostValid(Successor))
		return Reject(EDIVEActionReason::InvalidHost);
	const auto &Caps = Hosts.FindChecked(Successor.HostId).Capabilities;
	if (!Caps.Contains(int32(EDIVEHostCapability::Mutate) | int32(EDIVEHostCapability::Physical)) ||
	    !Caps.bPhysicalBackendAvailable)
		return Reject(EDIVEActionReason::CapabilityDenied);
	if (!Execution->Prepared.bReservationOnly || Execution->Phase != EDIVEExecutionPhase::Active ||
	    Execution->bEndRequested)
		return Reject(EDIVEActionReason::StaleHandle);
	if (!IsInvocationLive(Execution))
		return Reject(EDIVEActionReason::TopologyMismatch);
	Execution->Host = Successor;
	Execution->Handle.HostId = Successor.HostId;
	Execution->Prepared.Host = Successor;
	auto Context = Execution->Context.Resolve();
	Context.HostOwner = Successor.Owner;
	Context.InputSource = Caps.InputSource;
	Execution->Context.Capture(Context);
	Execution->Prepared.Resolved.Capture(Context);
	return Execution->GetResult();
}

bool UDIVEActionExecutor::EvaluateCanExecute(UDIVEDeviceAction *Source, const FDIVEActionContext &Context,
                                             UWorld *World, const FDIVEActionHostHandle &Host)
{
	if (!IsInGameThread())
		return false;
	return PrepareInvocation(World, Host.IsSet() ? Host : RegisterHost(GetOuter()), Source, Context)
	    .Availability.bEnabled;
}

FDIVEActionDisplayState UDIVEActionExecutor::EvaluateDisplayState(UDIVEDeviceAction *Source,
                                                                  const FDIVEActionContext &Context, UWorld *World,
                                                                  const FDIVEActionHostHandle &Host)
{
	if (!IsInGameThread())
	{
		FDIVEActionDisplayState State;
		State.bVisible = false;
		State.bEnabled = false;
		return State;
	}
	return PrepareInvocation(World, Host.IsSet() ? Host : RegisterHost(GetOuter()), Source, Context)
	    .Availability.ToDisplayState();
}

FDIVEActionResult UDIVEActionExecutor::Submit(const FDIVEPreparedInvocation &Prepared)
{
	return SubmitInternal(Prepared, nullptr);
}

FDIVEActionResult UDIVEActionExecutor::SubmitInternal(const FDIVEPreparedInvocation &Prepared,
                                                      FDIVEContinuousActionSlot *PublishSlot)
{
	if (!IsInGameThread())
		return Reject(EDIVEActionReason::WrongThread);
	if (bShuttingDown)
		return Reject(EDIVEActionReason::DeviceLost);
	if (bEvaluating)
		return Reject(EDIVEActionReason::ReentrantCommand);
	if (!Prepared.bValidRequest)
		return Reject(Prepared.Availability.Reason);
	if (!IsHostValid(Prepared.Host))
		return Reject(EDIVEActionReason::InvalidHost);
	if (Prepared.Request.HasLostTarget() || Prepared.Resolved.HasLostTarget())
		return Reject(EDIVEActionReason::TargetLost);
	if (!Prepared.World.IsValid())
		return Reject(EDIVEActionReason::DeviceLost);
	FDIVEPreparedInvocation Current = Reprepare(Prepared);
	if (!Current.bValidRequest)
		return Reject(Current.Availability.Reason);
	if (!IsHostValid(Current.Host) || !Current.World.IsValid())
		return Reject(bShuttingDown ? EDIVEActionReason::DeviceLost : EDIVEActionReason::InvalidHost);
	if (Current.Request.HasLostTarget() || Current.Resolved.HasLostTarget())
		return Reject(EDIVEActionReason::TargetLost);
	const bool bDeferred = IsDispatching() || bDraining;
	if (!bDeferred && !Current.Availability.bEnabled)
		return Reject(Current.Availability.Reason);
	UDIVEInspectableComponent *Device = Cast<UDIVEInspectableComponent>(GetOuter());
	TStrongObjectPtr<UDIVEActionExecution> Lifetime(NewObject<UDIVEActionExecution>(this));
	UDIVEActionExecution *Execution = Lifetime.Get();
	Execution->Definition = Current.Definition.Get();
	if (PublishSlot && !Current.bReservationOnly)
	{
		Execution->Strategy = Execution->Definition->CreateStrategy(Execution);
		if (!Execution->Strategy)
			return Reject(EDIVEActionReason::InvalidAction);
	}
	Execution->Device = Device;
	Execution->World = Current.World;
	Execution->Host = Current.Host;
	Execution->Prepared = Current;
	Execution->Context = Current.Resolved;
	const FDIVEActionContext Resolved = Current.Resolved.Resolve();
	Execution->Target = Resolved.Target.Get();
	Execution->bHadTarget = Resolved.Target != nullptr;
	Execution->Handle.DeviceEpoch = Device->GetRuntimeState()->GetDeviceEpoch();
	const uint64 Sequence = Device->GetRuntimeState()->AllocateExecutionSequence();
	check(Sequence <= static_cast<uint64>(MAX_int64));
	Execution->Handle.Sequence = static_cast<int64>(Sequence);
	Execution->Handle.HostId = Current.Host.HostId;
	Execution->Handle.Receipt = Execution;
	Executions.Add(Execution);
	if (PublishSlot)
	{
		PublishSlot->Execution = Execution;
		PublishSlot->Inspectable = Device;
		PublishSlot->ActiveAction = Cast<UDIVEContinuousDeviceAction>(Execution->Strategy);
	}
	Commands.Add({ECommand::Start, Execution, {}, {}});
	DrainCommands();
	ScheduleDrain();
	return Execution->GetResult();
}

bool UDIVEActionExecutor::Begin(UWorld *World, UDIVEInspectableComponent *Device, FDIVEContinuousActionSlot &Slot,
                                UDIVEDeviceAction *Source, const FDIVEActionContext &Context, UObject *HostOwner,
                                FDIVEActionResult *OutResult)
{
	if (OutResult)
		*OutResult = Reject(EDIVEActionReason::InvalidRequest);
	if (!IsInGameThread() || IsDispatching() || bEvaluating || Slot.IsActive())
		return false;
	FDIVEActionContext Resolved = Context;
	if (!ResolveOwnedContext(World, Device, Resolved))
		return false;
	if (Slot.Inspectable.IsValid() && Slot.Inspectable.Get() != Device)
		return false;
	Slot.Reset();
	FDIVEActionHostHandle Host;
	if (auto *Session = Cast<UDIVEMonitorSession>(HostOwner))
		Host = Session->GetActionHost(Device);
	else
		Host = RegisterHost(HostOwner ? HostOwner : Device);
	const FDIVEActionResult Result = SubmitInternal(PrepareInvocation(World, Host, Source, Resolved), &Slot);
	if (OutResult)
		*OutResult = Result;
	UDIVEActionExecution *Record = Cast<UDIVEActionExecution>(Result.Handle.Receipt.Get());
	const bool bAccepted = Record && Record->bAccepted;
	if (!Record || Record->IsTerminal())
		Slot.Reset();
	return bAccepted;
}

void UDIVEActionExecutor::Start(UDIVEActionExecution *Execution)
{
	if (!Execution || Execution->IsTerminal())
		return;
	if (Execution->bEndRequested && !Execution->bCommitRequested)
	{
		Finish(Execution, false);
		return;
	}
	if (!Execution->Device.IsValid() || !Execution->World.IsValid())
	{
		Execution->Reason = EDIVEActionReason::DeviceLost;
		Finish(Execution, false, true);
		return;
	}
	if (!IsHostValid(Execution->Host))
	{
		Execution->Reason = EDIVEActionReason::HostLost;
		Finish(Execution, false, true);
		return;
	}
	if (Execution->Prepared.Request.HasLostTarget() || (Execution->bHadTarget && !Execution->Target.IsValid()))
	{
		Execution->Reason = EDIVEActionReason::TargetLost;
		Finish(Execution, false, true);
		return;
	}
	FDIVEPreparedInvocation Current = Reprepare(Execution->Prepared);
	if (Execution->bEndRequested && !Execution->bCommitRequested)
	{
		Finish(Execution, false);
		return;
	}
	if (!Current.Availability.bEnabled)
	{
		Execution->Reason = Current.Availability.Reason;
		Finish(Execution, false, true);
		return;
	}
	Execution->Prepared = Current;
	FDIVEActionContext Resolved = Current.Resolved.Resolve();
	Execution->Context = Current.Resolved;
	Execution->Target = Resolved.Target.Get();
	Execution->bHadTarget = Resolved.Target != nullptr;
	if (!Current.bReservationOnly)
	{
		UDIVEActionDefinition *Definition = Current.Definition.Get();
		if (!Execution->Strategy || Execution->Definition != Definition)
		{
			Execution->Definition = Definition;
			Execution->Strategy = Definition ? Definition->CreateStrategy(Execution) : nullptr;
			if (!Execution->Strategy)
			{
				Execution->Reason = EDIVEActionReason::InvalidAction;
				Finish(Execution, false, true);
				return;
			}
		}
	}
	if (Current.bRequiresClaim)
	{
		auto *Arbiter = Execution->World->GetSubsystem<UDIVEResourceClaimsSubsystem>();
		if (!Arbiter || !Arbiter->TryAcquire(MakeClaimRequest(Current), Execution))
		{
			Execution->Reason = EDIVEActionReason::Busy;
			Finish(Execution, false, true);
			return;
		}
	}
	if (Current.bReservationOnly)
	{
		Execution->Phase = EDIVEExecutionPhase::Active;
		Execution->bAccepted = true;
		Publish(Execution, EDIVEActionEventType::ReservationStarted);
		return;
	}
	Execution->Phase = EDIVEExecutionPhase::Starting;
	Execution->bStarted = true;
	UDIVEContinuousDeviceAction *Continuous = Cast<UDIVEContinuousDeviceAction>(Execution->Strategy);
	if (Continuous)
	{
		Continuous->MarkInteractionActive(Resolved);
		Continuous->OnValueChanged.AddUniqueDynamic(Execution->Device.Get(),
		                                            &UDIVEInspectableComponent::HandleContinuousActionValueChanged);
	}
	bool bBegan;
	{
		FDIVEActionWorldScope WorldScope(Execution->Strategy, Execution->World.Get());
		TGuardValue<bool> DispatchGuard(Execution->bDispatching, true);
		FDIVEActionHookScope Hook(Execution->Strategy,
		                          Continuous ? FName(TEXT("BeginInteraction")) : FName(TEXT("Execute")));
		bBegan = Continuous ? Continuous->DispatchBegin(Resolved) : Execution->Strategy->DispatchExecute(Resolved);
	}
	if (!bBegan || (Execution->bEndRequested && !Execution->bCommitRequested) || !Execution->Device.IsValid() ||
	    (Continuous && Execution->bHadTarget && !Execution->Target.IsValid()))
	{
		if (Execution->Reason == EDIVEActionReason::None)
			Execution->Reason = !bBegan ? EDIVEActionReason::BeginFailed
			                            : (!Execution->Device.IsValid()
			                                   ? EDIVEActionReason::DeviceLost
			                                   : ((Continuous && Execution->bHadTarget && !Execution->Target.IsValid())
			                                          ? EDIVEActionReason::TargetLost
			                                          : EDIVEActionReason::Cancelled));
		Finish(Execution, false, !bBegan);
		return;
	}
	Execution->bAccepted = true;
	if (!Continuous)
	{
		Finish(Execution, true);
		return;
	}
	Execution->Phase = EDIVEExecutionPhase::Active;
	{
		TGuardValue<bool> DispatchGuard(Execution->bDispatching, true);
		Execution->Device->NotifyActionExecuted(Execution->Strategy, Execution->Context.Resolve());
		Publish(Execution, EDIVEActionEventType::GestureStarted);
		const TArray<FDIVEInteractionValue> Values = MoveTemp(Execution->PendingValues);
		for (const FDIVEInteractionValue &Value : Values)
			PublishValue(Execution, Value);
	}
	if (Execution->bEndRequested || !Continuous->IsInteractionActive())
		QueueEnd(Execution, Execution->bEndRequested ? Execution->bCommitRequested : true);
}

void UDIVEActionExecutor::Publish(UDIVEActionExecution *Execution, EDIVEActionEventType Type,
                                  const FDIVEInteractionValue &Value)
{

	if (Type != EDIVEActionEventType::ValueChanged)
		if (auto *Device = Execution->Device.Get())
			Device->GetRuntimeState()->NotifyPresentationChanged(Execution->Context.Resolve().Target.Get());
	FDIVEActionEvent Event;
	Event.Type = Type;
	Event.Result = Execution->GetResult();
	Event.Context = Execution->Context.Resolve();
	Event.Value = Value;
	Event.DefinitionClass = Execution->Definition ? Execution->Definition->GetParameters()->GetClass() : nullptr;
	TGuardValue<bool> DispatchGuard(Execution->bDispatching, true);
	OnActionEvent.Broadcast(Event);
	if (UDIVEInspectableComponent *Device = Execution->Device.Get())
		Device->OnActionEvent.Broadcast(Event);
}

void UDIVEActionExecutor::PublishValue(UDIVEActionExecution *Execution, const FDIVEInteractionValue &Value)
{
	if (!Execution->bAccepted)
		return;
	TGuardValue<bool> DispatchGuard(Execution->bDispatching, true);
	if (UDIVEInspectableComponent *Device = Execution->Device.Get())
		Device->NotifyActionValueChanged(Execution->Strategy, Execution->Context.Resolve(), Value);
	Publish(Execution, EDIVEActionEventType::ValueChanged, Value);
}

void UDIVEActionExecutor::HandleValue(UDIVEDeviceAction *Action, const FDIVEInteractionValue &Value)
{
	if (!IsInGameThread() || !IsValid(Action))
		return;
	for (UDIVEActionExecution *Execution : Executions)
	{
		if (Execution->Strategy != Action || Execution->IsTerminal())
			continue;
		TStrongObjectPtr<UDIVEActionExecution> Lifetime(Execution);
		if (Execution->Phase == EDIVEExecutionPhase::Starting)
			Execution->PendingValues.Add(Value);
		else
			PublishValue(Execution, Value);
		DrainCommands();
		return;
	}
}

void UDIVEActionExecutor::Finish(UDIVEActionExecution *Execution, bool bCommit, bool bFailed)
{
	if (!Execution || Execution->GetOuter() != this || Execution->IsTerminal() ||
	    Execution->Phase == EDIVEExecutionPhase::Ending)
		return;
	if (IsDispatching())
	{
		QueueEnd(Execution, bCommit);
		return;
	}
	TStrongObjectPtr<UDIVEActionExecution> Lifetime(Execution);
	Execution->Phase = EDIVEExecutionPhase::Ending;
	if (Execution->bStarted)
	{
		if (UDIVEContinuousDeviceAction *Continuous = Cast<UDIVEContinuousDeviceAction>(Execution->Strategy))
		{
			FDIVEActionWorldScope Scope(Continuous, Execution->World.Get());
			TGuardValue<bool> DispatchGuard(Execution->bDispatching, true);
			FDIVEActionHookScope Hook(Continuous, TEXT("EndInteraction"));
			Continuous->DispatchEnd(bCommit);
			Continuous->NotifyInteractionCompleted();
			if (UDIVEInspectableComponent *Device = Execution->Device.Get())
				Continuous->OnValueChanged.RemoveDynamic(
				    Device, &UDIVEInspectableComponent::HandleContinuousActionValueChanged);
		}
	}
	Execution->PendingValues.Reset();
	Execution->Phase = bFailed ? EDIVEExecutionPhase::Failed
	                           : (bCommit ? EDIVEExecutionPhase::Completed : EDIVEExecutionPhase::Cancelled);
	if (!bCommit && Execution->Reason == EDIVEActionReason::None)
		Execution->Reason = EDIVEActionReason::Cancelled;
	if (Execution->World.IsValid())
		if (auto *Arbiter = Execution->World->GetSubsystem<UDIVEResourceClaimsSubsystem>())
			Arbiter->Release(Execution);
	if (!Execution->bAccepted)
		Publish(Execution, EDIVEActionEventType::Rejected);
	else if (Execution->Prepared.bReservationOnly)
		Publish(Execution, EDIVEActionEventType::ReservationEnded);
	else if (Execution->Strategy->IsA<UDIVEContinuousDeviceAction>())
		Publish(Execution, EDIVEActionEventType::GestureEnded);
	else if (bCommit)
	{
		TGuardValue<bool> DispatchGuard(Execution->bDispatching, true);
		if (UDIVEInspectableComponent *Device = Execution->Device.Get())
			Device->NotifyActionExecuted(Execution->Strategy, Execution->Context.Resolve());
		Publish(Execution, EDIVEActionEventType::InstantCommitted);
	}
	Executions.RemoveSingle(Execution);
}

void UDIVEActionExecutor::QueueEnd(UDIVEActionExecution *Execution, bool bCommit, EDIVEActionReason Reason)
{
	if (!Execution || Execution->GetOuter() != this || Execution->IsTerminal() ||
	    Execution->Phase == EDIVEExecutionPhase::Ending)
		return;
	Execution->bEndRequested = true;
	Execution->bCommitRequested &= bCommit;
	if (!bCommit && Reason != EDIVEActionReason::None)
		Execution->Reason = Reason;
	if (!Commands.ContainsByPredicate([Execution](const FCommand &Command) {
		    return Command.Type == ECommand::End && Command.Execution.Get() == Execution;
	    }))
		Commands.Add({ECommand::End, Execution, {}, {}});
}

UDIVEActionExecution *UDIVEActionExecutor::ResolveHandle(const FDIVEActionHostHandle &Host,
                                                         const FDIVEExecutionHandle &Handle,
                                                         EDIVEActionReason &Reason) const
{
	const auto *Device = Cast<UDIVEInspectableComponent>(GetOuter());
	if (Device && Device->FindRuntimeState() && Handle.DeviceEpoch != Device->FindRuntimeState()->GetDeviceEpoch())
	{
		Reason = EDIVEActionReason::StaleHandle;
		return nullptr;
	}
	if (!IsHostValid(Host) || Host.HostId != Handle.HostId)
	{
		Reason = EDIVEActionReason::InvalidHost;
		return nullptr;
	}
	UDIVEActionExecution *Execution = Cast<UDIVEActionExecution>(Handle.Receipt.Get());
	if (!Execution || Execution->GetOuter() != this || Execution->Handle.DeviceEpoch != Handle.DeviceEpoch ||
	    Execution->Handle.Sequence != Handle.Sequence || Execution->Handle.HostId != Handle.HostId)
	{
		Reason = EDIVEActionReason::StaleHandle;
		return nullptr;
	}
	Reason = EDIVEActionReason::None;
	return Execution;
}

FDIVEActionResult UDIVEActionExecutor::GetActionResult(const FDIVEActionHostHandle &Host,
                                                       const FDIVEExecutionHandle &Handle) const
{
	if (!IsInGameThread())
		return Reject(EDIVEActionReason::WrongThread);
	EDIVEActionReason Reason;
	if (UDIVEActionExecution *Execution = ResolveHandle(Host, Handle, Reason))
		return Execution->GetResult();
	return Reject(Reason);
}

UDIVEActionExecution *UDIVEActionExecutor::GetExecution(const FDIVEActionHostHandle &Host,
                                                        const FDIVEExecutionHandle &Handle) const
{
	if (!IsInGameThread())
		return nullptr;
	EDIVEActionReason Reason;
	return ResolveHandle(Host, Handle, Reason);
}

FDIVEActionResult UDIVEActionExecutor::EndAction(const FDIVEActionHostHandle &Host, const FDIVEExecutionHandle &Handle,
                                                 bool bCommit, EDIVEActionReason EndReason)
{
	if (!IsInGameThread())
		return Reject(EDIVEActionReason::WrongThread);
	EDIVEActionReason Reason;
	TStrongObjectPtr<UDIVEActionExecution> Execution(ResolveHandle(Host, Handle, Reason));
	if (!Execution)
		return Reject(Reason);
	if (Execution->IsTerminal() || Execution->Phase == EDIVEExecutionPhase::Ending)
		return Execution->GetResult();
	if (EndReason != EDIVEActionReason::None && EndReason != EDIVEActionReason::Cancelled &&
	    EndReason != EDIVEActionReason::LeaseLost && EndReason != EDIVEActionReason::LeaseDenied &&
	    EndReason != EDIVEActionReason::TargetLost && EndReason != EDIVEActionReason::TopologyMismatch)
		return Reject(EDIVEActionReason::InvalidRequest);
	QueueEnd(Execution.Get(), bCommit && EndReason == EDIVEActionReason::None, EndReason);
	DrainCommands();
	ScheduleDrain();
	FDIVEActionResult Result = Execution->GetResult();
	if (!Result.IsTerminal())
		Result.Status = EDIVEActionStatus::Queued;
	return Result;
}

FDIVEActionResult UDIVEActionExecutor::UpdateAction(const FDIVEActionHostHandle &Host,
                                                    const FDIVEExecutionHandle &Handle,
                                                    const FDIVEInteractionUpdate &Update)
{
	if (!IsInGameThread())
		return Reject(EDIVEActionReason::WrongThread);
	EDIVEActionReason Reason;
	TStrongObjectPtr<UDIVEActionExecution> Execution(ResolveHandle(Host, Handle, Reason));
	if (!Execution)
		return Reject(Reason);
	if (Execution->IsTerminal() || Execution->bEndRequested)
		return Reject(EDIVEActionReason::StaleHandle);
	if (Execution->bDispatching || UpdateLineage.Contains(Execution.Get()))
		return Reject(EDIVEActionReason::ReentrantCommand);
	const UDIVEDeviceAction *Action = Execution->Strategy
	                                      ? Execution->Strategy.Get()
	                                      : (Execution->Definition ? Execution->Definition->GetParameters() : nullptr);
	if (!Execution->Prepared.bReservationOnly && (!Action || !Action->IsA<UDIVEContinuousDeviceAction>()))
		return Reject(EDIVEActionReason::InvalidAction);
	const bool bDeferred = IsDispatching() || bDraining;
	FCommand Command{ECommand::Update, Execution.Get(), Update, UpdateLineage};
	Command.UpdateAncestors.Add(Execution.Get());
	Commands.Add(MoveTemp(Command));
	DrainCommands();
	ScheduleDrain();
	FDIVEActionResult Result = Execution->GetResult();
	if (bDeferred && !Result.IsTerminal())
		Result.Status = EDIVEActionStatus::Queued;
	return Result;
}

void UDIVEActionExecutor::End(FDIVEContinuousActionSlot &Slot, bool bCommit)
{
	if (!IsInGameThread())
		return;
	TStrongObjectPtr<UDIVEActionExecution> Execution(Slot.Execution.Get());
	if (!Execution)
	{
		Slot.Reset();
		return;
	}
	if (Execution->GetOuter() != this)
		return;
	QueueEnd(Execution.Get(), bCommit);
	DrainCommands();
	ScheduleDrain();
	if (Execution->IsTerminal())
		Slot.Reset();
}

void UDIVEActionExecutor::Update(FDIVEContinuousActionSlot &Slot, const FDIVEInteractionUpdate &Frame)
{
	if (!IsInGameThread())
		return;
	UDIVEActionExecution *Execution = Slot.Execution.Get();
	if (!Execution || Execution->IsTerminal())
	{
		Slot.Reset();
		return;
	}
	if (Execution->GetOuter() != this)
		return;
	UpdateAction(Execution->Host, Execution->Handle, Frame);
	if (!Slot.Execution.IsValid() || Slot.Execution->IsTerminal())
		Slot.Reset();
}

void UDIVEActionExecutor::ApplyUpdate(UDIVEActionExecution *Execution, const FDIVEInteractionUpdate &Update)
{
	if (!Execution || Execution->GetOuter() != this || Execution->bEndRequested ||
	    Execution->Phase != EDIVEExecutionPhase::Active)
		return;
	EDIVEActionReason Reason = EDIVEActionReason::None;
	if (!Execution->Device.IsValid() || !Execution->World.IsValid())
		Reason = EDIVEActionReason::DeviceLost;
	else if (!IsHostValid(Execution->Host))
		Reason = EDIVEActionReason::HostLost;
	else if (Execution->bHadTarget && !Execution->Target.IsValid())
		Reason = EDIVEActionReason::TargetLost;
	if (Reason == EDIVEActionReason::None && !IsInvocationLive(Execution))
		Reason = EDIVEActionReason::TopologyMismatch;
	if (Reason != EDIVEActionReason::None)
	{
		QueueEnd(Execution, false, Reason);
		return;
	}
	UDIVEContinuousDeviceAction *Continuous = Cast<UDIVEContinuousDeviceAction>(Execution->Strategy);
	if (!Continuous)
		return;
	FDIVEInteractionUpdate Frame = Update;
	if (Frame.DeltaTime <= 0.f)
		Frame.DeltaTime = Execution->World->GetDeltaSeconds();
	{
		FDIVEActionWorldScope Scope(Continuous, Execution->World.Get());
		TGuardValue<bool> DispatchGuard(Execution->bDispatching, true);
		FDIVEActionHookScope Hook(Continuous, TEXT("UpdateInteraction"));
		Continuous->DispatchUpdate(Frame);
	}
	if (Execution->bEndRequested || !Continuous->IsInteractionActive())
		QueueEnd(Execution, Execution->bEndRequested ? Execution->bCommitRequested : true);
}

void UDIVEActionExecutor::InvalidateDefinitions(EDIVEActionReason Reason)
{
	if (!IsInGameThread())
		return;
	if (Reason == EDIVEActionReason::DeviceLost)
	{
		bShuttingDown = true;
		Hosts.Reset();
	}
	++ConfigurationRevision;
	for (UDIVEActionExecution *Execution : Executions)
		QueueEnd(Execution, false, Reason);
	if (!Commands.ContainsByPredicate([](const FCommand &Command) { return Command.Type == ECommand::Invalidate; }))
		Commands.Add({ECommand::Invalidate, nullptr, {}, {}});
	DrainCommands();
	ScheduleDrain();
}

void UDIVEActionExecutor::DrainCommands()
{
	if (bDraining || bEvaluating || IsDispatching())
		return;
	TGuardValue<bool> DrainGuard(bDraining, true);
	// Cooperative budget: a user callback may continuously submit work. Yield, never drop requests.
	// Device shutdown rejects all new requests, so its finite cleanup drains before the owner can be collected.
	constexpr int32 MaxCommandsPerDrain = 256;
	int32 Index = 0;
	for (; Index < Commands.Num() && (bShuttingDown || Index < MaxCommandsPerDrain); ++Index)
	{
		const FCommand Command = Commands[Index];
		TStrongObjectPtr<UDIVEActionExecution> Lifetime(Command.Execution.Get());
		UDIVEActionExecution *Execution = Lifetime.Get();
		switch (Command.Type)
		{
		case ECommand::Start:
			Start(Execution);
			break;
		case ECommand::Update: {
			TGuardValue<FUpdateLineage> LineageGuard(UpdateLineage, Command.UpdateAncestors);
			ApplyUpdate(Execution, Command.Frame);
			break;
		}
		case ECommand::End:
			if (Execution)
				Finish(Execution, Execution->bCommitRequested);
			break;
		case ECommand::Invalidate:
			RefreshDefinitionCache();
			break;
		}
	}
	Commands.RemoveAt(0, Index, EAllowShrinking::No);
	if (bShuttingDown && Executions.IsEmpty() && DeviceRetirementCleanup)
	{
		auto Cleanup = MoveTemp(DeviceRetirementCleanup);
		Cleanup();
	}
}

void UDIVEActionExecutor::ScheduleDrain()
{
	if (ScheduledDrain.IsValid() || (Commands.IsEmpty() && Executions.IsEmpty()))
		return;
	ScheduledDrain = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float) {
		for (UDIVEActionExecution *Execution : Executions)
		{
			if (!Execution->Device.IsValid() || !Execution->World.IsValid())
				QueueEnd(Execution, false, EDIVEActionReason::DeviceLost);
			else if (!IsHostValid(Execution->Host))
				QueueEnd(Execution, false, EDIVEActionReason::HostLost);
			else if (Execution->bHadTarget && !Execution->Target.IsValid())
				QueueEnd(Execution, false, EDIVEActionReason::TargetLost);
			else if (!IsInvocationLive(Execution))
				QueueEnd(Execution, false, EDIVEActionReason::TopologyMismatch);
		}
		DrainCommands();
		const bool bKeep = !Commands.IsEmpty() || !Executions.IsEmpty();
		if (!bKeep)
			ScheduledDrain.Reset();
		return bKeep;
	}));
}

void UDIVEActionExecutor::BeginDestroy()
{
	FTSTicker::RemoveTicker(ScheduledDrain);
	ScheduledDrain.Reset();
	Super::BeginDestroy();
}

void UDIVEActionExecutor::RetireDevice(TFunction<void()> Cleanup)
{
	DeviceRetirementCleanup = MoveTemp(Cleanup);
	InvalidateDefinitions(EDIVEActionReason::DeviceLost);
}
