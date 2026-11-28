// Copyright (c) 2026. All Rights Reserved.
#if WITH_DEV_AUTOMATION_TESTS
#include "Actions/DIVEBuiltInActions.h"
#include "Async/Async.h"
#include "Components/SphereComponent.h"
#include "DIVEActionExecutor.h"
#include "DIVEInspectableComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Tests/DIVEActionValueSinkTestTypes.h"
#include "UObject/GarbageCollection.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
UWorld *FindProtocolWorld()
{
	if (GEngine)
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
			if (Context.World() && Context.World()->IsGameWorld())
				return Context.World();
	return nullptr;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVETypedProtocolTest, "DIVE.Protocol.HostHandlesAndQueue",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVETypedProtocolTest::RunTest(const FString &)
{
	UWorld *World = FindProtocolWorld();
	if (!TestNotNull(TEXT("Game world required"), World))
		return false;
	TStrongObjectPtr<UDIVEInspectableComponent> Device(NewObject<UDIVEInspectableComponent>());
	TStrongObjectPtr<UDIVETestProtocolSink> OwnerA(NewObject<UDIVETestProtocolSink>()),
	    OwnerB(NewObject<UDIVETestProtocolSink>());
	TStrongObjectPtr<USphereComponent> TargetA(NewObject<USphereComponent>()), TargetB(NewObject<USphereComponent>());
	TStrongObjectPtr<UDIVETestReentrantAction> A(NewObject<UDIVETestReentrantAction>()),
	    B(NewObject<UDIVETestReentrantAction>());
	TStrongObjectPtr<UDIVETestActionScenario> HA(NewObject<UDIVETestActionScenario>()),
	    HB(NewObject<UDIVETestActionScenario>());
	TStrongObjectPtr<UDIVETestProtocolSink> Sink(NewObject<UDIVETestProtocolSink>());
	A->Scenario = HA.Get();
	B->Scenario = HB.Get();
	UDIVEActionExecutor *Executor = Device->GetActionExecutor();
	Executor->OnActionEvent.AddDynamic(Sink.Get(), &UDIVETestProtocolSink::HandleEvent);
	const FDIVEActionHostHandle HostA = Executor->RegisterHost(OwnerA.Get()),
	                            HostB = Executor->RegisterHost(OwnerB.Get());
	TestTrue(TEXT("Host registration idempotent"), Executor->RegisterHost(OwnerA.Get()).HostId == HostA.HostId);
	TestNotEqual(TEXT("Independent hosts have different identities"), HostA.HostId, HostB.HostId);
	FDIVEActionContext CA, CB;
	CA.SourceComponent = Device.Get();
	CA.Target = TargetA.Get();
	CA.BindingId = TEXT("Typed.A");
	CB = CA;
	CB.Target = TargetB.Get();
	CB.BindingId = TEXT("Typed.B");
	FDIVEActionResult First = Executor->Submit(Executor->PrepareInvocation(World, HostA, A.Get(), CA));
	TestTrue(TEXT("Synchronous continuous submit is Active"), First.Status == EDIVEActionStatus::Active);
	TStrongObjectPtr<UDIVEActionExecution> FirstRecord(Executor->GetExecution(HostA, First.Handle));
	TestNotNull(TEXT("Active typed handle resolves"), FirstRecord.Get());
	TestTrue(TEXT("Busy returned by preparation"),
	         Executor->PrepareInvocation(World, HostB, B.Get(), CA).Availability.Reason == EDIVEActionReason::Busy);
	TestTrue(TEXT("Foreign host cannot terminate"),
	         Executor->EndAction(HostB, First.Handle, false).Reason == EDIVEActionReason::InvalidHost);
	FDIVEExecutionHandle Forged = First.Handle;
	++Forged.Sequence;
	TestTrue(TEXT("Modified receipt sequence is stale"),
	         Executor->EndAction(HostA, Forged).Reason == EDIVEActionReason::StaleHandle);
	FDIVEActionResult Cancelled = Executor->EndAction(HostA, First.Handle, false);
	TestTrue(TEXT("Cancel has terminal status/reason"),
	         Cancelled.Status == EDIVEActionStatus::Cancelled && Cancelled.Reason == EDIVEActionReason::Cancelled);
	TestTrue(TEXT("Repeated End is idempotent while receipt retained"),
	         Executor->EndAction(HostA, First.Handle).Status == EDIVEActionStatus::Cancelled);
	TestEqual(TEXT("Exactly one terminal event"), Sink->Count(EDIVEActionEventType::GestureEnded), 1);
	TestEqual(TEXT("Exactly one native End"), HA->EndCount, 1);
	FirstRecord.Reset();
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	TestTrue(TEXT("Collected receipt reports StaleHandle"),
	         Executor->GetActionResult(HostA, First.Handle).Reason == EDIVEActionReason::StaleHandle);

	First = Executor->Submit(Executor->PrepareInvocation(World, HostA, A.Get(), CA));
	FDIVEActionResult Queued;
	HA->DuringUpdate = [&] {
		Queued = Executor->Submit(Executor->PrepareInvocation(World, HostB, B.Get(), CB));
		TestTrue(TEXT("Start in callback reports Queued, not success"), Queued.Status == EDIVEActionStatus::Queued);
		TestEqual(TEXT("Queued Start has no early Begin hook"), HB->BeginCount, 0);
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	};
	Executor->UpdateAction(HostA, First.Handle, FDIVEInteractionUpdate());
	TestTrue(TEXT("Queued Start later resolves Active"),
	         Executor->GetActionResult(HostB, Queued.Handle).Status == EDIVEActionStatus::Active);
	TestEqual(TEXT("One queued Begin after callback"), HB->BeginCount, 1);
	Executor->EndAction(HostB, Queued.Handle, false);

	HA->DuringUpdate = [&] {
		Queued = Executor->Submit(Executor->PrepareInvocation(World, HostB, B.Get(), CB));
		Executor->EndAction(HostB, Queued.Handle, false);
	};
	Executor->UpdateAction(HostA, First.Handle, FDIVEInteractionUpdate());
	TestEqual(TEXT("Cancel queued Start calls no Begin"), HB->BeginCount, 1);
	TestTrue(TEXT("Queued cancellation is terminal"),
	         Executor->GetActionResult(HostB, Queued.Handle).Status == EDIVEActionStatus::Cancelled);

	HA->DuringUpdate = [&] { Queued = Executor->Submit(Executor->PrepareInvocation(World, HostB, B.Get(), CA)); };
	Executor->UpdateAction(HostA, First.Handle, FDIVEInteractionUpdate());
	TestTrue(TEXT("Queued request rechecks Busy at dispatch"),
	         Executor->GetActionResult(HostB, Queued.Handle).Reason == EDIVEActionReason::Busy);
	TestEqual(TEXT("Busy queued Start calls no hook"), HB->BeginCount, 1);
	HA->DuringUpdate = [&] {
		Queued = Executor->Submit(Executor->PrepareInvocation(World, HostB, B.Get(), CB));
		Executor->EndAction(HostB, Queued.Handle, true);
	};
	Executor->UpdateAction(HostA, First.Handle, FDIVEInteractionUpdate());
	TestTrue(TEXT("Commit requested before queued Start runs Begin and finishes Completed"),
	         Executor->GetActionResult(HostB, Queued.Handle).Status == EDIVEActionStatus::Completed);
	TestEqual(TEXT("Early commit performs one Begin"), HB->BeginCount, 2);
	TestTrue(TEXT("Early commit reaches cleanup as commit"), HB->bLastCommit);

	HA->DuringUpdate = [&] {
		Executor->EndAction(HostA, First.Handle, false);
		Queued = Executor->Submit(Executor->PrepareInvocation(World, HostB, B.Get(), CA));
	};
	Executor->UpdateAction(HostA, First.Handle, FDIVEInteractionUpdate());
	TestTrue(TEXT("End then Start transfers claim after cleanup"),
	         Executor->GetActionResult(HostB, Queued.Handle).Status == EDIVEActionStatus::Active);
	TestEqual(TEXT("Accepted successor calls Begin once"), HB->BeginCount, 3);
	HA->DuringUpdate = nullptr;
	bool bRestarted = false;
	FDIVEActionResult Restart;
	Sink->DuringEvent = [&](const FDIVEActionEvent &Event) {
		if (Event.Type == EDIVEActionEventType::GestureEnded && Event.Result.Handle.HostId == HostB.HostId &&
		    !bRestarted)
		{
			bRestarted = true;
			Restart = Executor->Submit(Executor->PrepareInvocation(World, HostB, B.Get(), CA));
			TestTrue(TEXT("Restart from terminal event is queued"), Restart.Status == EDIVEActionStatus::Queued);
		}
	};
	Executor->EndAction(HostB, Queued.Handle, true);
	TestTrue(TEXT("Callback restart becomes Active"),
	         Executor->GetActionResult(HostB, Restart.Handle).Status == EDIVEActionStatus::Active);
	Sink->DuringEvent = nullptr;
	Executor->ReleaseHost(HostA);
	TestTrue(TEXT("Releasing other host leaves successor active"),
	         Executor->GetActionResult(HostB, Restart.Handle).Status == EDIVEActionStatus::Active);
	Executor->ReleaseHost(HostB);
	TestTrue(TEXT("Host loss delivered as terminal reason"),
	         Sink->Results.Last().Reason == EDIVEActionReason::HostLost);
	TestFalse(TEXT("Released host cannot submit"),
	          Executor->Submit(Executor->PrepareInvocation(World, HostB, B.Get(), CB)).IsAccepted());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVETypedValueOrderTest, "DIVE.Protocol.ValuesAndTerminalOrder",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVETypedValueOrderTest::RunTest(const FString &)
{
	UWorld *World = FindProtocolWorld();
	if (!TestNotNull(TEXT("Game world required"), World))
		return false;
	TStrongObjectPtr<UDIVEInspectableComponent> Device(NewObject<UDIVEInspectableComponent>());
	TStrongObjectPtr<USphereComponent> Target(NewObject<USphereComponent>());
	TStrongObjectPtr<UDIVEMomentaryPressAction> Press(NewObject<UDIVEMomentaryPressAction>());
	TStrongObjectPtr<UDIVETestProtocolSink> Sink(NewObject<UDIVETestProtocolSink>());
	UDIVEActionExecutor *Executor = Device->GetActionExecutor();
	Executor->OnActionEvent.AddDynamic(Sink.Get(), &UDIVETestProtocolSink::HandleEvent);
	FDIVEActionHostHandle Host = Executor->RegisterHost(Device.Get());
	FDIVEActionContext Context;
	Context.SourceComponent = Device.Get();
	Context.Target = Target.Get();
	Context.BindingId = TEXT("Press");
	FDIVEActionResult Result = Executor->Submit(Executor->PrepareInvocation(World, Host, Press.Get(), Context));
	Executor->EndAction(Host, Result.Handle, false);
	const TArray<EDIVEActionEventType> Expected{EDIVEActionEventType::GestureStarted,
	                                            EDIVEActionEventType::ValueChanged, EDIVEActionEventType::ValueChanged,
	                                            EDIVEActionEventType::GestureEnded};
	if (!TestTrue(TEXT("Exact lifecycle: Started, Press1, Press0, Ended"), Sink->Types == Expected))
		return false;
	TestEqual(TEXT("Press1 after successful Begin"), Sink->Values[1], 1.f);
	TestEqual(TEXT("Press0 before terminal event"), Sink->Values[2], 0.f);
	TestTrue(TEXT("Terminal result Cancelled"), Sink->Results.Last().Status == EDIVEActionStatus::Cancelled);

	Sink->Types.Reset();
	Sink->Results.Reset();
	Sink->Values.Reset();
	TStrongObjectPtr<UDIVETestReentrantAction> Failing(NewObject<UDIVETestReentrantAction>());
	TStrongObjectPtr<UDIVETestActionScenario> Hooks(NewObject<UDIVETestActionScenario>());
	Failing->Scenario = Hooks.Get();
	Hooks->bBeginSucceeds = false;
	Hooks->OnBeginInstance = [](UDIVEContinuousDeviceAction *Runtime, const FDIVEActionContext &) {
		Runtime->NotifyValueChanged(1.f);
	};
	Result = Executor->Submit(Executor->PrepareInvocation(World, Host, Failing.Get(), Context));
	TestTrue(TEXT("Failed Begin has typed reason"),
	         Result.Status == EDIVEActionStatus::Failed && Result.Reason == EDIVEActionReason::BeginFailed);
	TestTrue(TEXT("Failed Begin emits only Rejected, no partial Press1"),
	         Sink->Types.Num() == 1 && Sink->Types[0] == EDIVEActionEventType::Rejected);
	TestEqual(TEXT("Failed Begin still performs cleanup"), Hooks->EndCount, 1);
	Sink->Types.Reset();
	Sink->Results.Reset();
	Sink->Values.Reset();
	Hooks->bBeginSucceeds = true;
	Hooks->OnBeginInstance = [](UDIVEContinuousDeviceAction *Runtime, const FDIVEActionContext &) {
		Runtime->NotifyValueChanged(.5f);
		CastChecked<UDIVEActionExecution>(Runtime->GetOuter())->RequestEnd(true);
	};
	Result = Executor->Submit(Executor->PrepareInvocation(World, Host, Failing.Get(), Context));
	TestTrue(TEXT("Self commit in Begin completes rather than cancelling"),
	         Result.Status == EDIVEActionStatus::Completed);
	TestTrue(TEXT("Self completion has balanced Started/Ended"),
	         Sink->Count(EDIVEActionEventType::GestureStarted) == 1 &&
	             Sink->Count(EDIVEActionEventType::GestureEnded) == 1);
	TestTrue(TEXT("Self commit reaches End hook"), Hooks->bLastCommit);

	Sink->Types.Reset();
	Sink->Results.Reset();
	Sink->Values.Reset();
	TStrongObjectPtr<UDIVETestInstantAction> Instant(NewObject<UDIVETestInstantAction>());
	Hooks->bBeginSucceeds = true;
	Hooks->OnBeginInstance = nullptr;
	Instant->Scenario = Hooks.Get();
	Result = Executor->Submit(Executor->PrepareInvocation(World, Host, Instant.Get(), Context));
	TestTrue(TEXT("Instant commits synchronously"), Result.Status == EDIVEActionStatus::Completed);
	TestTrue(TEXT("Instant has one committed event"),
	         Sink->Types.Num() == 1 && Sink->Types[0] == EDIVEActionEventType::InstantCommitted);
	TestTrue(TEXT("Committed event observes terminal phase"), Sink->Results[0].Status == EDIVEActionStatus::Completed);

	const FDIVEPreparedInvocation Prepared = Executor->PrepareInvocation(World, Host, Press.Get(), Context);
	Context.Target = nullptr;
	Target.Reset();
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	TestTrue(TEXT("Prepared invocation does not retain target"),
	         Executor->Submit(Prepared).Reason == EDIVEActionReason::TargetLost);
	auto OffThread = Async(EAsyncExecution::ThreadPool, [Executor, Host, Prepared] {
		return Executor->Submit(Prepared).Reason == EDIVEActionReason::WrongThread &&
		       Executor->EndAction(Host, FDIVEExecutionHandle(), false).Reason == EDIVEActionReason::WrongThread &&
		       Executor->UpdateAction(Host, FDIVEExecutionHandle(), FDIVEInteractionUpdate()).Reason ==
		           EDIVEActionReason::WrongThread;
	});
	TestTrue(TEXT("Typed commands reject worker thread without mutation"), OffThread.Get());
	return true;
}

struct FDIVEProtocolBudgetState
{
	TStrongObjectPtr<UDIVEInspectableComponent> Device{NewObject<UDIVEInspectableComponent>()};
	TStrongObjectPtr<UDIVETestInstantAction> Action{NewObject<UDIVETestInstantAction>()};
	TStrongObjectPtr<UDIVETestActionScenario> Hooks{NewObject<UDIVETestActionScenario>()};
	TStrongObjectPtr<UDIVETestProtocolSink> Sink{NewObject<UDIVETestProtocolSink>()};
	FDIVEPreparedInvocation Prepared;
	FAutomationTestBase *Test = nullptr;
	double Deadline = 0.;
};
DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FDIVEProtocolBudgetWait, TSharedPtr<FDIVEProtocolBudgetState>, State);
bool FDIVEProtocolBudgetWait::Update()
{
	if (State->Hooks->BeginCount < 300 && FPlatformTime::Seconds() < State->Deadline)
		return false;
	State->Test->TestEqual(TEXT("Yielded queued requests complete on subsequent ticker without loss"),
	                       State->Hooks->BeginCount, 300);
	State->Test->TestEqual(TEXT("One event per committed instant"),
	                       State->Sink->Count(EDIVEActionEventType::InstantCommitted), 300);
	State->Sink->DuringEvent = nullptr;
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVETypedBudgetTest, "DIVE.Protocol.CooperativeDispatch",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVETypedBudgetTest::RunTest(const FString &)
{
	UWorld *World = FindProtocolWorld();
	if (!TestNotNull(TEXT("Game world required"), World))
		return false;
	auto State = MakeShared<FDIVEProtocolBudgetState>();
	State->Test = this;
	State->Deadline = FPlatformTime::Seconds() + 5.;
	State->Action->Scenario = State->Hooks.Get();
	UDIVEActionExecutor *Executor = State->Device->GetActionExecutor();
	Executor->OnActionEvent.AddDynamic(State->Sink.Get(), &UDIVETestProtocolSink::HandleEvent);
	FDIVEActionContext Context;
	Context.SourceComponent = State->Device.Get();
	State->Prepared =
	    Executor->PrepareInvocation(World, Executor->RegisterHost(State->Device.Get()), State->Action.Get(), Context);
	TWeakPtr<FDIVEProtocolBudgetState> WeakState = State;
	State->Sink->DuringEvent = [WeakState](const FDIVEActionEvent &Event) {
		if (auto Current = WeakState.Pin();
		    Current && Event.Type == EDIVEActionEventType::InstantCommitted && Current->Hooks->BeginCount < 300)
			Current->Device->GetActionExecutor()->Submit(Current->Prepared);
	};
	Executor->Submit(State->Prepared);
	TestTrue(TEXT("Unbounded callback chain yields instead of blocking the engine"),
	         State->Hooks->BeginCount > 0 && State->Hooks->BeginCount < 300);
	ADD_LATENT_AUTOMATION_COMMAND(FDIVEProtocolBudgetWait(State));
	return true;
}

struct FDIVEProtocolLossState
{
	TStrongObjectPtr<UDIVEInspectableComponent> Device{NewObject<UDIVEInspectableComponent>()};
	TStrongObjectPtr<UDIVETestReentrantAction> Action{NewObject<UDIVETestReentrantAction>()};
	TStrongObjectPtr<UDIVETestActionScenario> Hooks{NewObject<UDIVETestActionScenario>()};
	TStrongObjectPtr<UDIVETestProtocolSink> OwnerA{NewObject<UDIVETestProtocolSink>()},
	    OwnerB{NewObject<UDIVETestProtocolSink>()}, Sink{NewObject<UDIVETestProtocolSink>()};
	TStrongObjectPtr<USphereComponent> TargetA{NewObject<USphereComponent>()}, TargetB{NewObject<USphereComponent>()};
	TStrongObjectPtr<UDIVEActionExecution> RecordA, RecordB;
	FAutomationTestBase *Test = nullptr;
	int32 Stage = 0;
	double Deadline = 0.;
};
DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FDIVEProtocolLossWait, TSharedPtr<FDIVEProtocolLossState>, State);
bool FDIVEProtocolLossWait::Update()
{
	const bool bTimedOut = FPlatformTime::Seconds() > State->Deadline;
	if (State->Stage == 0)
	{
		if (!State->RecordA->IsTerminal() && !bTimedOut)
			return false;
		State->Test->TestTrue(TEXT("Idle host loss terminates without Update call"),
		                      State->RecordA->GetResult().Reason == EDIVEActionReason::HostLost &&
		                          State->RecordA->IsTerminal());
		State->Test->TestFalse(TEXT("Other host remains active after host loss"), State->RecordB->IsTerminal());
		State->TargetB.Reset();
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		State->Stage = 1;
		return false;
	}
	if (!State->RecordB->IsTerminal() && !bTimedOut)
		return false;
	State->Test->TestTrue(TEXT("Idle target loss terminates without Update call"),
	                      State->RecordB->GetResult().Reason == EDIVEActionReason::TargetLost &&
	                          State->RecordB->IsTerminal());
	State->Test->TestEqual(TEXT("Exactly two terminal events for two lost owners/resources"),
	                       State->Sink->Count(EDIVEActionEventType::GestureEnded), 2);
	State->Test->TestEqual(TEXT("Exactly two cleanups"), State->Hooks->EndCount, 2);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVETypedLossTest, "DIVE.Protocol.IdleLossAndDeviceTeardown",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVETypedLossTest::RunTest(const FString &)
{
	UWorld *World = FindProtocolWorld();
	if (!TestNotNull(TEXT("Game world required"), World))
		return false;
	auto State = MakeShared<FDIVEProtocolLossState>();
	State->Test = this;
	State->Deadline = FPlatformTime::Seconds() + 5.;
	State->Action->Scenario = State->Hooks.Get();
	UDIVEActionExecutor *Executor = State->Device->GetActionExecutor();
	Executor->OnActionEvent.AddDynamic(State->Sink.Get(), &UDIVETestProtocolSink::HandleEvent);
	FDIVEActionContext Context;
	Context.SourceComponent = State->Device.Get();
	Context.Target = State->TargetA.Get();
	auto HostA = Executor->RegisterHost(State->OwnerA.Get()), HostB = Executor->RegisterHost(State->OwnerB.Get());
	auto First = Executor->Submit(Executor->PrepareInvocation(World, HostA, State->Action.Get(), Context));
	State->RecordA.Reset(Executor->GetExecution(HostA, First.Handle));
	Context.Target = State->TargetB.Get();
	auto Second = Executor->Submit(Executor->PrepareInvocation(World, HostB, State->Action.Get(), Context));
	State->RecordB.Reset(Executor->GetExecution(HostB, Second.Handle));
	if (!TestNotNull(TEXT("First active record"), State->RecordA.Get()) ||
	    !TestNotNull(TEXT("Second active record"), State->RecordB.Get()))
		return false;
	Context.Target = nullptr;
	State->OwnerA.Reset();
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);

	AActor *Actor = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Teardown device actor"), Actor))
		return false;
	UDIVEInspectableComponent *Component = NewObject<UDIVEInspectableComponent>(Actor);
	Actor->AddInstanceComponent(Component);
	Component->RegisterComponent();
	FDIVEActionBinding TeardownBinding;
	TeardownBinding.BindingId = TEXT("Teardown");
	TeardownBinding.Targets.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
	TeardownBinding.Actions = {State->Action.Get()};
	Component->Bindings.Add(TeardownBinding);
	TestEqual(TEXT("Bind teardown action"), Component->RebindDevice(), EDIVEActionReason::None);
	TStrongObjectPtr<UDIVETestProtocolSink> TeardownSink(NewObject<UDIVETestProtocolSink>());
	UDIVEActionExecutor *TeardownExecutor = Component->GetActionExecutor();
	TeardownExecutor->OnActionEvent.AddDynamic(TeardownSink.Get(), &UDIVETestProtocolSink::HandleEvent);
	const auto TeardownHost = TeardownExecutor->RegisterHost(TeardownSink.Get());
	FDIVEActionContext TeardownContext;
	TeardownContext.SourceComponent = Component;
	TeardownSink->DuringEvent = [&](const FDIVEActionEvent &Event) {
		if (Event.Type == EDIVEActionEventType::GestureStarted)
		{
			const auto Prepared =
			    TeardownExecutor->PrepareInvocation(World, TeardownHost, State->Action.Get(), TeardownContext);
			for (int32 Index = 0; Index < 300; ++Index)
				TestTrue(TEXT("Teardown fixture queues pending request"),
				         TeardownExecutor->Submit(Prepared).Status == EDIVEActionStatus::Queued);
			Actor->Destroy();
		}
		if (Event.Type == EDIVEActionEventType::GestureEnded)
			TestFalse(TEXT("Terminal callback cannot resurrect destroyed device"),
			          TeardownExecutor
			              ->Submit(TeardownExecutor->PrepareInvocation(World, TeardownHost, State->Action.Get(),
			                                                           TeardownContext))
			              .IsAccepted());
	};
	auto Lost = TeardownExecutor->Submit(
	    TeardownExecutor->PrepareInvocation(World, TeardownHost, State->Action.Get(), TeardownContext));
	TestTrue(TEXT("Device removal during Started produces terminal DeviceLost"),
	         Lost.Status == EDIVEActionStatus::Cancelled && Lost.Reason == EDIVEActionReason::DeviceLost);
	TestEqual(TEXT("External executor listener receives terminal device-loss event"),
	          TeardownSink->Count(EDIVEActionEventType::GestureEnded), 1);
	TestEqual(TEXT("All queued requests terminate during teardown, without waiting for another frame"),
	          TeardownSink->Count(EDIVEActionEventType::Rejected), 300);
	TeardownSink->DuringEvent = nullptr;
	// This device uses the same strategy driver; exclude its completed cleanup from the idle-loss fixture count.
	State->Hooks->EndCount = 0;
	ADD_LATENT_AUTOMATION_COMMAND(FDIVEProtocolLossWait(State));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVETypedCallbackTest, "DIVE.Protocol.CallbackRestartAndRevalidation",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVETypedCallbackTest::RunTest(const FString &)
{
	UWorld *World = FindProtocolWorld();
	if (!TestNotNull(TEXT("Game world required"), World))
		return false;
	TStrongObjectPtr<UDIVEInspectableComponent> Device(NewObject<UDIVEInspectableComponent>());
	TStrongObjectPtr<UDIVETestReentrantAction> A(NewObject<UDIVETestReentrantAction>()),
	    B(NewObject<UDIVETestReentrantAction>());
	TStrongObjectPtr<UDIVETestActionScenario> HA(NewObject<UDIVETestActionScenario>()),
	    HB(NewObject<UDIVETestActionScenario>());
	TStrongObjectPtr<UDIVETestProtocolSink> Sink(NewObject<UDIVETestProtocolSink>()),
	    Removed(NewObject<UDIVETestProtocolSink>());
	TStrongObjectPtr<USphereComponent> TA(NewObject<USphereComponent>()), TB(NewObject<USphereComponent>());
	A->Scenario = HA.Get();
	B->Scenario = HB.Get();
	A->DisplayName = FText::FromString(TEXT("Before"));
	auto *Executor = Device->GetActionExecutor();
	const auto Host = Executor->RegisterHost(Device.Get());
	Executor->OnActionEvent.AddDynamic(Sink.Get(), &UDIVETestProtocolSink::HandleEvent);
	FDIVEActionContext CA, CB;
	CA.SourceComponent = Device.Get();
	CA.Target = TA.Get();
	CB = CA;
	CB.Target = TB.Get();
	const auto StalePrepared = Executor->PrepareInvocation(World, Host, A.Get(), CA);
	bool bInsideStarted = false, bNested = false, bRequested = false;
	FDIVEActionResult FromStarted;
	HB->OnBeginInstance = [&](UDIVEContinuousDeviceAction *, const FDIVEActionContext &) { bNested |= bInsideStarted; };
	Sink->DuringEvent = [&](const FDIVEActionEvent &Event) {
		if (Event.Type == EDIVEActionEventType::GestureStarted && !bRequested)
		{
			bRequested = true;
			bInsideStarted = true;
			FromStarted = Executor->Submit(Executor->PrepareInvocation(World, Host, B.Get(), CB));
			TestTrue(TEXT("Submit from Started reports Queued"), FromStarted.Status == EDIVEActionStatus::Queued);
			TestEqual(TEXT("Started callback cannot enter next Begin"), HB->BeginCount, 0);
			bInsideStarted = false;
		}
	};
	auto First = Executor->Submit(StalePrepared);
	TestFalse(TEXT("Queued Begin never nests in Started"), bNested);
	TestTrue(TEXT("Started request runs after transition"),
	         Executor->GetActionResult(Host, FromStarted.Handle).Status == EDIVEActionStatus::Active);
	Executor->EndAction(Host, FromStarted.Handle, false);
	TStrongObjectPtr<UDIVEActionExecution> FirstRecord(Executor->GetExecution(Host, First.Handle));
	FDIVEActionResult FromValue;
	bool bRestartFromValue = false;
	Sink->DuringEvent = [&](const FDIVEActionEvent &Event) {
		if (Event.Type == EDIVEActionEventType::ValueChanged && !bRestartFromValue)
		{
			bRestartFromValue = true;
			Executor->EndAction(Host, First.Handle, false);
			FromValue = Executor->Submit(StalePrepared);
			TestTrue(TEXT("Submit from ValueChanged reports Queued"), FromValue.Status == EDIVEActionStatus::Queued);
		}
	};
	HA->DuringUpdate = [&] {
		CastChecked<UDIVEContinuousDeviceAction>(FirstRecord->GetAction())->NotifyValueChanged(.5f);
	};
	Executor->UpdateAction(Host, First.Handle, FDIVEInteractionUpdate());
	TestTrue(TEXT("Value callback ends prior execution"),
	         FirstRecord->GetResult().Status == EDIVEActionStatus::Cancelled);
	TestTrue(TEXT("Value callback restart gets independent active record"),
	         Executor->GetActionResult(Host, FromValue.Handle).Status == EDIVEActionStatus::Active &&
	             FromValue.Handle.Sequence != First.Handle.Sequence);
	HA->DuringUpdate = nullptr;
	Sink->DuringEvent = nullptr;

	FDIVEActionResult Lost;
	TStrongObjectPtr<USphereComponent> Ephemeral(NewObject<USphereComponent>());
	FDIVEActionContext LostContext = CB;
	LostContext.Target = Ephemeral.Get();
	HA->DuringUpdate = [&] {
		Lost = Executor->Submit(Executor->PrepareInvocation(World, Host, B.Get(), LostContext));
		LostContext.Target = nullptr;
		Ephemeral.Reset();
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	};
	Executor->UpdateAction(Host, FromValue.Handle, FDIVEInteractionUpdate());
	TestTrue(TEXT("Queued target collection rejects before Begin"),
	         Executor->GetActionResult(Host, Lost.Handle).Reason == EDIVEActionReason::TargetLost);
	TestEqual(TEXT("Lost queued target has no extra Begin"), HB->BeginCount, 1);
	HA->DuringUpdate = nullptr;

	A->DisplayName = FText::FromString(TEXT("After"));
	Executor->InvalidateDefinitions();
	const auto Fresh = Executor->PrepareInvocation(World, Host, A.Get(), CA);
	TestTrue(TEXT("Configuration revision advances on invalidation"),
	         Fresh.ConfigurationRevision > StalePrepared.ConfigurationRevision);
	Executor->OnActionEvent.AddDynamic(Removed.Get(), &UDIVETestProtocolSink::HandleEvent);
	Removed->DuringEvent = [&](const FDIVEActionEvent &Event) {
		if (Event.Type == EDIVEActionEventType::GestureStarted)
			Executor->OnActionEvent.RemoveDynamic(Removed.Get(), &UDIVETestProtocolSink::HandleEvent);
	};
	auto Reprepared = Executor->Submit(StalePrepared);
	auto *Record = Executor->GetExecution(Host, Reprepared.Handle);
	if (!TestNotNull(TEXT("Stale preparation is revalidated"), Record))
		return false;
	TestEqual(TEXT("Stale preparation uses new immutable settings"), Record->GetAction()->DisplayName.ToString(),
	          FString(TEXT("After")));
	HA->DuringUpdate = [&] { CastChecked<UDIVEContinuousDeviceAction>(Record->GetAction())->NotifyValueChanged(.75f); };
	Executor->UpdateAction(Host, Reprepared.Handle, FDIVEInteractionUpdate());
	Executor->EndAction(Host, Reprepared.Handle, false);
	TestEqual(TEXT("Listener can remove itself from Started"), Removed->Types.Num(), 1);
	HA->DuringUpdate = nullptr;
	Removed->DuringEvent = nullptr;

	auto BeforeRebind = Executor->Submit(Executor->PrepareInvocation(World, Host, A.Get(), CA));
	FDIVEActionResult DuringRebind;
	HA->DuringUpdate = [&] {
		A->DisplayName = FText::FromString(TEXT("Rebound"));
		Executor->InvalidateDefinitions();
		const auto NewPreparation = Executor->PrepareInvocation(World, Host, A.Get(), CA);
		TestEqual(TEXT("Preparation sees the new configuration inside callback"),
		          NewPreparation.Availability.DisplayName.ToString(), FString(TEXT("Rebound")));
		DuringRebind = Executor->Submit(NewPreparation);
		TestTrue(TEXT("New generation request is queued during rebind"),
		         DuringRebind.Status == EDIVEActionStatus::Queued);
		TestNull(TEXT("Queued typed request has no strategy before actual Start"),
		         Executor->GetExecution(Host, DuringRebind.Handle)->GetAction());
	};
	Executor->UpdateAction(Host, BeforeRebind.Handle, FDIVEInteractionUpdate());
	auto *Rebound = Executor->GetExecution(Host, DuringRebind.Handle);
	if (!TestNotNull(TEXT("New-generation request survives prior-generation invalidation"), Rebound))
		return false;
	TestTrue(TEXT("Rebound execution becomes Active"), Rebound->GetResult().Status == EDIVEActionStatus::Active);
	TestEqual(TEXT("Strategy and availability use the same new definition"),
	          Rebound->GetAction()->DisplayName.ToString(), FString(TEXT("Rebound")));
	HA->DuringUpdate = nullptr;
	Executor->EndAction(Host, DuringRebind.Handle, false);
	return true;
}
#endif
