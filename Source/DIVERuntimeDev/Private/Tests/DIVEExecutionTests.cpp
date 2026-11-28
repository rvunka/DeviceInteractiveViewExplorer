// Copyright (c) 2026. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS
#include "DIVEActionExecution.h"
#include "DIVEActionDefinition.h"
#include "DIVEActionExecutor.h"
#include "DIVEDeviceRuntimeState.h"
#include "Components/SphereComponent.h"
#include "UObject/GarbageCollection.h"
#include "Async/Async.h"
#include "DIVEInspectableComponent.h"
#include "DIVEMonitorSession.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "Tests/DIVEActionValueSinkTestTypes.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEExecutionReentrancyTest, "DIVE.Execution.ReentrantTermination",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext |
                                     EAutomationTestFlags::EngineFilter)

bool FDIVEExecutionReentrancyTest::RunTest(const FString &)
{
	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (Context.World())
			{
				World = Context.World();
				break;
			}
		}
	}
	if (!TestNotNull(TEXT("A running engine world is required; this test never skips"), World))
		return false;
	TStrongObjectPtr<UDIVEInspectableComponent> Device(NewObject<UDIVEInspectableComponent>());
	TStrongObjectPtr<UDIVETestReentrantAction> Action(NewObject<UDIVETestReentrantAction>());
	TStrongObjectPtr<UDIVETestActionScenario> Hooks(NewObject<UDIVETestActionScenario>());
	Action->Scenario = Hooks.Get();
	TStrongObjectPtr<UDIVETestActionValueSink> Events(NewObject<UDIVETestActionValueSink>());
	Device->OnActionExecuted.AddDynamic(Events.Get(), &UDIVETestActionValueSink::HandleExecuted);
	FDIVEContinuousActionSlot First, Second;
	FDIVEActionContext Invocation;
	Invocation.SourceComponent = Device.Get();
	Invocation.BindingId = TEXT("OriginalBinding");

	// A Press-1 listener can request cancellation. End runs after Begin has unwound.
	Hooks->DuringBegin = [&] {
		TestTrue(TEXT("Slot is reserved before Begin callback"), First.IsActive());
		DIVEActionExecution::EndContinuousAction(World, Device.Get(), First, true);
		DIVEActionExecution::EndContinuousAction(World, Device.Get(), First, false);
		TestEqual(TEXT("No cleanup inside the unfinished hook"), Hooks->EndCount, 0);
	};
	TestFalse(TEXT("Cancelled Begin is not reported as success"),
	          DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), First, Action.Get(), Invocation));
	TestEqual(TEXT("Exactly one cleanup after cancelled Begin"), Hooks->EndCount, 1);
	TestFalse(TEXT("End never interleaves into Begin"), Hooks->bEndedInsideBegin);
	TestFalse(TEXT("Cancellation overrides a pending commit"), Hooks->bLastCommit);
	TestEqual(TEXT("Cancelled Begin sends no Executed"), Events->ExecutedCount, 0);
	TestFalse(TEXT("Cancelled slot released"), First.ActiveAction.IsValid());

	// Two hosts must not replace the active context of the same legacy strategy object.
	Hooks->DuringBegin = nullptr;
	TestTrue(TEXT("Retry after cancellation succeeds"),
	         DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), First, Action.Get(), Invocation));
	FDIVEActionContext OtherInvocation = Invocation;
	OtherInvocation.BindingId = TEXT("OtherBinding");
	TestFalse(
	    TEXT("Second host refuses an owned instance"),
	    DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), Second, Action.Get(), OtherInvocation));
	TestFalse(TEXT("Second host remains empty"), Second.ActiveAction.IsValid());
	TestEqual(TEXT("Only accepted Begin enters the hook"), Hooks->BeginCount, 2);
	TestEqual(TEXT("Only accepted Begin sends Executed"), Events->ExecutedCount, 1);

	// A Press-0 listener recursively ends, updates, and starts another host.
	Hooks->DuringEnd = [&] {
		DIVEActionExecution::EndContinuousAction(World, Device.Get(), First, false);
		DIVEActionExecution::UpdateContinuousAction(World, First, FDIVEInteractionUpdate());
		TestFalse(
		    TEXT("Cleanup still owns the action across hosts"),
		    DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), Second, Action.Get(), OtherInvocation));
	};
	DIVEActionExecution::EndContinuousAction(World, Device.Get(), First, true);
	TestEqual(TEXT("Recursive End does not recurse the cleanup hook"), Hooks->EndCount, 2);
	TestTrue(TEXT("Explicit commit reaches hook"), Hooks->bLastCommit);
	TestFalse(TEXT("First host empty after cleanup"), First.ActiveAction.IsValid());
	Hooks->DuringEnd = nullptr;

	TestTrue(TEXT("Ownership transfers after cleanup completes"),
	         DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), Second, Action.Get(), OtherInvocation));
	Hooks->DuringUpdate = [&] { DIVEActionExecution::EndContinuousAction(World, Device.Get(), Second, false); };
	DIVEActionExecution::UpdateContinuousAction(World, Second, FDIVEInteractionUpdate());
	TestEqual(TEXT("Update cancellation cleans up once"), Hooks->EndCount, 3);
	TestFalse(TEXT("Update cancellation releases slot"), Second.ActiveAction.IsValid());
	Hooks->DuringUpdate = nullptr;

	Hooks->bBeginSucceeds = false;
	TestFalse(TEXT("Rejected native Begin"),
	          DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), First, Action.Get(), Invocation));
	TestEqual(TEXT("Rejected Begin has one cleanup"), Hooks->EndCount, 4);
	TestFalse(TEXT("Rejected Begin releases ownership"), First.ActiveAction.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEExecutionSessionCallbacksTest, "DIVE.Execution.SessionCallbacks",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FDIVEExecutionSessionCallbacksTest::RunTest(const FString &)
{
	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (Context.World() && Context.World()->IsGameWorld())
			{
				World = Context.World();
				break;
			}
		}
	}
	if (!TestNotNull(TEXT("Launch with -game; a real game world is required"), World))
		return false;
	UDIVEMonitorSession *Session = UDIVEMonitorSession::ForUniqueLocalPlayer(World);
	if (!TestNotNull(TEXT("Game world session subsystem"), Session))
		return false;
	AActor *Host = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Device host spawned"), Host))
		return false;
	USceneComponent *Root = NewObject<USceneComponent>(Host);
	Host->SetRootComponent(Root);
	Host->AddInstanceComponent(Root);
	Root->RegisterComponent();
	UDIVEInspectableComponent *Device = NewObject<UDIVEInspectableComponent>(Host);
	Host->AddInstanceComponent(Device);
	Device->RegisterComponent();
	TStrongObjectPtr<UDIVETestActionValueSink> Events(NewObject<UDIVETestActionValueSink>());
	TStrongObjectPtr<UDIVETestReentrantAction> Action(NewObject<UDIVETestReentrantAction>());
	TStrongObjectPtr<UDIVETestActionScenario> Hooks(NewObject<UDIVETestActionScenario>());
	Action->Scenario = Hooks.Get();
	FDIVEActionBinding Binding;
	Binding.BindingId = TEXT("SessionCallbackAction");
	Binding.Targets.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
	Binding.Actions = {Action.Get()};
	Device->Bindings.Add(Binding);
	TestEqual(TEXT("Bind camera callback action"), Device->RebindDevice(), EDIVEActionReason::None);

	Device->OnSessionLifecycle.AddDynamic(Events.Get(), &UDIVETestActionValueSink::HandleLifecycle);
	Device->OnActionExecuted.AddDynamic(Events.Get(), &UDIVETestActionValueSink::HandleExecuted);
	FDIVEActionContext Invocation;
	Invocation.DeviceHost = Host;
	Invocation.SourceComponent = Device;
	Events->DuringLifecycle = [&](bool bActive) {
		if (!bActive)
			Session->EndSession();
	};
	auto Start = [&] {
		return TestTrue(TEXT("Camera session starts in game world with local controller"),
		                Session->TryBeginSession(Host, Device, FDIVESessionParams()));
	};
	if (!Start())
	{
		Host->Destroy();
		return false;
	}
	Hooks->DuringBegin = [&] { Session->EndSession(); };
	TestFalse(TEXT("EndSession during Begin cancels the invocation"),
	          Session->TryBeginContinuousAction(Action.Get(), Invocation));
	TestFalse(TEXT("No stale session after Begin callback"), Session->IsSessionActive());
	TestFalse(TEXT("No stale gesture after Begin callback"), Session->IsSessionGestureActive());
	TestFalse(TEXT("Strategy is inactive after Begin callback"), Action->IsInteractionActive());
	TestEqual(TEXT("Begin callback cleanup once"), Hooks->EndCount, 1);
	TestEqual(TEXT("Lifecycle end callback does not recurse"), Events->LifecycleEndedCount, 1);

	Hooks->DuringBegin = nullptr;
	if (!Start())
	{
		Host->Destroy();
		return false;
	}
	Events->DuringExecuted = [&] { Session->EndSession(); };
	TestFalse(TEXT("Executed callback cannot resurrect a closed gesture"),
	          Session->TryBeginContinuousAction(Action.Get(), Invocation));
	TestFalse(TEXT("No stale session after Executed callback"), Session->IsSessionActive());
	TestFalse(TEXT("No stale gesture after Executed callback"), Session->IsSessionGestureActive());
	TestEqual(TEXT("Executed callback cleanup once"), Hooks->EndCount, 2);
	Events->DuringExecuted = nullptr;

	if (!Start())
	{
		Host->Destroy();
		return false;
	}
	TestTrue(TEXT("Normal camera action begins"), Session->TryBeginContinuousAction(Action.Get(), Invocation));
	Session->SetInteractionMode(EDIVESessionInteractionMode::Physical);
	TestFalse(TEXT("Interact to Physical cancels the previous action"), Session->IsSessionGestureActive());
	TestFalse(TEXT("Mode transition clears strategy active state"), Action->IsInteractionActive());
	TestEqual(TEXT("Mode transition cleanup once"), Hooks->EndCount, 3);
	Session->EndSession();
	TestEqual(TEXT("Three balanced lifecycle pairs"), Events->LifecycleEndedCount, Events->LifecycleStartedCount);

	Events->DuringLifecycle = [&](bool bActive) {
		if (bActive)
			Session->EndSession();
	};
	TestFalse(TEXT("Close from lifecycle-start cancels session construction"),
	          Session->TryBeginSession(Host, Device, FDIVESessionParams()));
	TestFalse(TEXT("No camera session after lifecycle-start cancellation"), Session->IsSessionActive());
	TestNull(TEXT("Cancelled camera rig released"), Session->GetActiveCameraRig());
	Events->DuringLifecycle = nullptr;
	if (!Start())
	{
		Host->Destroy();
		return false;
	}
	TestTrue(TEXT("Action begins before device removal"), Session->TryBeginContinuousAction(Action.Get(), Invocation));
	Host->Destroy();
	TestFalse(TEXT("Removing device closes its camera session"), Session->IsSessionActive());
	TestFalse(TEXT("Removing device ends its action"), Action->IsInteractionActive());
	TestNull(TEXT("Removing device releases its camera"), Session->GetActiveCameraRig());
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEExecutionIsolationTest, "DIVE.Execution.InstanceIsolation",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext |
                                     EAutomationTestFlags::EngineFilter)

bool FDIVEExecutionIsolationTest::RunTest(const FString &)
{
	UWorld *World = nullptr;
	if (GEngine)
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (Context.World())
			{
				World = Context.World();
				break;
			}
		}
	if (!TestNotNull(TEXT("Running world required"), World))
		return false;
	TStrongObjectPtr<UDIVEInspectableComponent> Device(NewObject<UDIVEInspectableComponent>());
	TStrongObjectPtr<UDIVEInspectableComponent> Foreign(NewObject<UDIVEInspectableComponent>());
	TStrongObjectPtr<UDIVETestReentrantAction> Source(NewObject<UDIVETestReentrantAction>());
	TStrongObjectPtr<UDIVETestActionScenario> Hooks(NewObject<UDIVETestActionScenario>());
	TStrongObjectPtr<UDIVETestActionValueSink> TemplateEvents(NewObject<UDIVETestActionValueSink>());
	TStrongObjectPtr<UDIVETestActionValueSink> RuntimeEvents(NewObject<UDIVETestActionValueSink>());
	TStrongObjectPtr<USphereComponent> TargetA(NewObject<USphereComponent>()), TargetB(NewObject<USphereComponent>());
	Source->Scenario = Hooks.Get();
	Source->DisplayName = FText::FromString(TEXT("Authored"));
	Source->OnValueChanged.AddDynamic(TemplateEvents.Get(), &UDIVETestActionValueSink::HandleValue);
	Device->OnActionValueChanged.AddDynamic(RuntimeEvents.Get(), &UDIVETestActionValueSink::HandleValue);
	TArray<FString> InitialNames;
	TArray<FName> BindingIds;
	Hooks->OnBeginInstance = [&](UDIVEContinuousDeviceAction *Runtime, const FDIVEActionContext &Context) {
		InitialNames.Add(Runtime->DisplayName.ToString());
		BindingIds.Add(Context.BindingId);
		Runtime->DisplayName = FText::FromString(TEXT("Runtime mutation"));
		Runtime->NotifyValueChanged(0.25f);
	};
	FDIVEContinuousActionSlot First, Second, Rejected;
	FDIVEActionContext A, B;
	A.SourceComponent = Device.Get();
	A.Target = TargetA.Get();
	A.BindingId = TEXT("A");
	B.SourceComponent = Device.Get();
	B.Target = TargetB.Get();
	B.BindingId = TEXT("B");
	TestTrue(TEXT("First execution starts"),
	         DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), First, Source.Get(), A));
	TestTrue(TEXT("Same definition runs independently on another primitive"),
	         DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), Second, Source.Get(), B));
	TStrongObjectPtr<UDIVEActionExecution> FirstRecord(First.Execution.Get()), SecondRecord(Second.Execution.Get());
	if (!FirstRecord || !SecondRecord)
		return false;
	TestNotEqual(TEXT("Executions are distinct objects"), FirstRecord.Get(), SecondRecord.Get());
	TestNotEqual(TEXT("Strategies are distinct objects"), First.ActiveAction.Get(), Second.ActiveAction.Get());
	TestNotEqual(TEXT("Authoring template never becomes the strategy"), First.ActiveAction.Get(),
	             static_cast<UDIVEContinuousDeviceAction *>(Source.Get()));
	TestTrue(TEXT("Strategies have execution Outer"), First.ActiveAction->GetOuter() == FirstRecord.Get());
	TestEqual(TEXT("Definition snapshot is shared"), FirstRecord->GetDefinition(), SecondRecord->GetDefinition());
	TestTrue(TEXT("Execution identity changes monotonically"),
	         FirstRecord->GetSequence() < SecondRecord->GetSequence());
	TestEqual(TEXT("Device epoch shared inside executor"), FirstRecord->GetDeviceEpoch(),
	          SecondRecord->GetDeviceEpoch());
	TestEqual(TEXT("Epoch belongs to device state"), FirstRecord->GetDeviceEpoch(),
	          Device->GetRuntimeState()->GetDeviceEpoch());
	TestNotEqual(TEXT("Another device has another epoch"), FirstRecord->GetDeviceEpoch(),
	             Foreign->GetRuntimeState()->GetDeviceEpoch());
	TestEqual(TEXT("First context preserved"), BindingIds[0], FName(TEXT("A")));
	TestEqual(TEXT("Second context preserved"), BindingIds[1], FName(TEXT("B")));
	TestEqual(TEXT("Template delegates never receive runtime values"), TemplateEvents->Normalized.Num(), 0);
	TestEqual(TEXT("Device receives one value per invocation"), RuntimeEvents->Normalized.Num(), 2);
	TestEqual(TEXT("Author settings unchanged"), Source->DisplayName.ToString(), FString(TEXT("Authored")));
	TestEqual(TEXT("Immutable definition settings unchanged"),
	          FirstRecord->GetDefinition()->GetParameters()->DisplayName.ToString(), FString(TEXT("Authored")));
	TestFalse(TEXT("Template has no active context"), Source->IsInteractionActive());
	TestNull(TEXT("Template has no execution World"), Source->GetExecutionWorld());
	TestNull(TEXT("Definition has no execution World"),
	         FirstRecord->GetDefinition()->GetParameters()->GetExecutionWorld());
	TestNull(TEXT("Frozen parameters cannot obtain World from the owning device"),
	         FirstRecord->GetDefinition()->GetParameters()->GetWorld());
	TStrongObjectPtr<UDIVETestReentrantAction> OtherDefinition(NewObject<UDIVETestReentrantAction>());
	OtherDefinition->Scenario = Hooks.Get();
	TestFalse(TEXT("Different definition cannot mutate an owned primitive"),
	          DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), Rejected, OtherDefinition.Get(), A));
	TestFalse(TEXT("Rejected request does not acquire a slot"), Rejected.Execution.IsValid());
	TestFalse(TEXT("Primary availability rejects an owned resource"),
	          Device->GetActionExecutor()->EvaluateCanExecute(OtherDefinition.Get(), A, World));
	const FDIVEActionDisplayState Busy =
	    Device->GetActionExecutor()->EvaluateDisplayState(OtherDefinition.Get(), A, World);
	TestTrue(TEXT("Busy action stays visible in menu"), Busy.bVisible);
	TestFalse(TEXT("Busy action is disabled in menu"), Busy.bEnabled);
	TStrongObjectPtr<USphereComponent> WorkerTarget(NewObject<USphereComponent>());
	FDIVEActionContext WorkerContext = A;
	WorkerContext.Target = WorkerTarget.Get();
	UDIVEActionExecutor *Executor = Device->GetActionExecutor();
	const UDIVEActionDefinition *Frozen = FirstRecord->GetDefinition();
	FDIVEContinuousActionSlot WorkerSlot;
	auto Worker = Async(EAsyncExecution::ThreadPool, [&] {
		const bool bAccepted = Executor->Begin(World, Device.Get(), WorkerSlot, Source.Get(), WorkerContext);
		Executor->End(First, false);
		Executor->Update(First, FDIVEInteractionUpdate());
		Executor->InvalidateDefinitions();
		return !bAccepted && Frozen->CreateStrategy(Device.Get()) == nullptr;
	});
	TestTrue(TEXT("Worker-thread commands refuse UObject execution"), Worker.Get());
	TestEqual(TEXT("Worker End/Update/Invalidate do not mutate active execution"), FirstRecord->GetPhase(),
	          EDIVEExecutionPhase::Active);
	Foreign->GetActionExecutor()->End(First, false);
	TestEqual(TEXT("Foreign executor cannot terminate an invocation"), FirstRecord->GetPhase(),
	          EDIVEExecutionPhase::Active);
	TWeakObjectPtr<UDIVEDeviceAction> RuntimeA(First.ActiveAction.Get());
	CollectGarbage(RF_NoFlags);
	TestTrue(TEXT("Executor retains active strategy through GC"), RuntimeA.IsValid());
	Hooks->DuringUpdate = [&] {
		DIVEActionExecution::EndContinuousAction(World, Device.Get(), Second, false);
		TestEqual(TEXT("Other End is deferred until callback unwinds"), SecondRecord->GetPhase(),
		          EDIVEExecutionPhase::Active);
	};
	DIVEActionExecution::UpdateContinuousAction(World, First, FDIVEInteractionUpdate());
	Hooks->DuringUpdate = nullptr;
	TestEqual(TEXT("Queued cross-host cancellation delivered"), SecondRecord->GetPhase(),
	          EDIVEExecutionPhase::Cancelled);
	TestEqual(TEXT("First execution stays active"), FirstRecord->GetPhase(), EDIVEExecutionPhase::Active);
	Source->DisplayName = FText::FromString(TEXT("Reauthored"));
	TestTrue(TEXT("Released resource can be reused"),
	         DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), Second, Source.Get(), B));
	TestEqual(TEXT("Frozen snapshot survives author edits until rebind"), InitialNames.Last(),
	          FString(TEXT("Authored")));
	Device->GetActionExecutor()->InvalidateDefinitions();
	TestFalse(TEXT("Invalidation cancels first invocation"), First.IsActive());
	TestFalse(TEXT("Invalidation cancels second invocation"), Second.IsActive());
	First.Reset();
	Second.Reset();
	FirstRecord.Reset();
	SecondRecord.Reset();
	CollectGarbage(RF_NoFlags);
	TestFalse(TEXT("Completed execution no longer retained by executor"), RuntimeA.IsValid());
	TestTrue(TEXT("Rebind compiles new author settings"),
	         DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), First, Source.Get(), A));
	TestTrue(TEXT("Sequence does not restart after definitions are rebound"), First.Execution->GetSequence() > 2);
	TestEqual(TEXT("Rebound snapshot uses updated settings"), InitialNames.Last(), FString(TEXT("Reauthored")));
	DIVEActionExecution::EndContinuousAction(World, Device.Get(), First, false);

	FDIVEContinuousActionSlot Lost;
	USphereComponent *UnownedTarget = NewObject<USphereComponent>();
	TWeakObjectPtr<USphereComponent> WeakTarget(UnownedTarget);
	FDIVEActionContext LostContext = A;
	LostContext.Target = UnownedTarget;
	LostContext.PickTarget = FDIVEFocusTarget::FromPrimitive(UnownedTarget);
	TestTrue(TEXT("Invocation with weak external target starts"),
	         DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), Lost, Source.Get(), LostContext));
	TStrongObjectPtr<UDIVEActionExecution> LostRecord(Lost.Execution.Get());
	if (!LostRecord)
		return false;
	CollectGarbage(RF_NoFlags);
	TestFalse(TEXT("Execution context does not retain external target through GC"), WeakTarget.IsValid());
	Hooks->DuringEnd = [&] {
		const FDIVEActionContext EndingContext = Lost.ActiveAction->GetInteractionContext();
		TestNull(TEXT("Lost target is absent from final event context"), EndingContext.Target.Get());
		TestNull(TEXT("Lost pick is absent from final event context"), EndingContext.PickTarget.Primitive.Get());
	};
	DIVEActionExecution::UpdateContinuousAction(World, Lost, FDIVEInteractionUpdate());
	TestEqual(TEXT("Lost target cancels the invocation"), LostRecord->GetPhase(), EDIVEExecutionPhase::Cancelled);
	TestFalse(TEXT("Lost target releases host slot"), Lost.IsActive());
	Hooks->DuringEnd = nullptr;
	return true;
}
#endif
