// Copyright (c) 2026. All Rights Reserved.
#if WITH_DEV_AUTOMATION_TESTS
#include "DIVEActionExecution.h"
#include "DIVEActionExecutor.h"
#include "DIVEInspectableComponent.h"
#include "DIVEDisassembly.h"
#include "Tests/DIVEActionValueSinkTestTypes.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/GarbageCollection.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEExecutionOwnershipTest, "DIVE.Execution.Ownership",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FDIVEExecutionOwnershipTest::RunTest(const FString&)
{
	UWorld* World = nullptr;
	if (GEngine) for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
	}
	if (!TestNotNull(TEXT("A running game world is required"), World)) return false;
	TStrongObjectPtr<UDIVEInspectableComponent> Device(NewObject<UDIVEInspectableComponent>());
	TStrongObjectPtr<UDIVEInspectableComponent> Foreign(NewObject<UDIVEInspectableComponent>());
	TStrongObjectPtr<UDIVETestReentrantAction> Source(NewObject<UDIVETestReentrantAction>());
	TStrongObjectPtr<UDIVETestActionScenario> Hooks(NewObject<UDIVETestActionScenario>());
	Source->Scenario = Hooks.Get();
	UDIVEActionExecutor* Executor = Device->GetActionExecutor();
	FDIVEContinuousActionSlot Slot;
	FDIVEActionContext Context;
	Context.SourceComponent = Foreign.Get();
	TestFalse(TEXT("Executor rejects another device before hooks or claims"),
		Executor->Begin(World, Foreign.Get(), Slot, Source.Get(), Context));
	TestFalse(TEXT("Rejected Begin publishes no slot"), Slot.Execution.IsValid());
	TestEqual(TEXT("Rejected Begin calls no hook"), Hooks->BeginCount, 0);
	TestFalse(TEXT("Availability rejects another SourceComponent"), Executor->EvaluateCanExecute(Source.Get(), Context, World));
	const FDIVEActionDisplayState Hidden = Executor->EvaluateDisplayState(Source.Get(), Context, World);
	TestFalse(TEXT("Foreign availability is not enabled"), Hidden.bEnabled);
	TestFalse(TEXT("Foreign availability is not visible"), Hidden.bVisible);

	Context.SourceComponent = Device.Get();
	TestTrue(TEXT("Owner starts after rejected foreign request"), Executor->Begin(World, Device.Get(), Slot, Source.Get(), Context));
	Foreign->GetActionExecutor()->End(Slot, false);
	TestTrue(TEXT("Foreign executor cannot end this record"), Slot.IsActive());
	Slot.Inspectable = Foreign.Get(); // Corrupt a compatibility hint: authoritative identity is the execution.
	DIVEActionExecution::EndContinuousAction(World, Foreign.Get(), Slot, false);
	TestFalse(TEXT("Adapter End follows execution owner, not foreign hints"), Slot.IsActive());
	TestEqual(TEXT("Exactly one owned cleanup"), Hooks->EndCount, 1);
	TestTrue(TEXT("Claim reusable after authoritative cleanup"), Executor->Begin(World, Device.Get(), Slot, Source.Get(), Context));
	Slot.Inspectable.Reset();
	Hooks->DuringUpdate = [&] { ++Hooks->BeginCount; };
	const int32 BeforeUpdate = Hooks->BeginCount;
	DIVEActionExecution::UpdateContinuousAction(World, Slot, FDIVEInteractionUpdate());
	TestEqual(TEXT("Update also follows execution when legacy device hint is missing"), Hooks->BeginCount, BeforeUpdate + 1);
	Hooks->DuringUpdate = nullptr;
	DIVEActionExecution::EndContinuousAction(World, nullptr, Slot, false);

	AActor* Actor = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Registered device actor"), Actor)) return false;
	UDIVEInspectableComponent* Registered = NewObject<UDIVEInspectableComponent>(Actor);
	Actor->AddInstanceComponent(Registered);
	Registered->RegisterComponent();
	TStrongObjectPtr<UWorld> OtherWorld(UWorld::CreateWorld(EWorldType::Game, false));
	Context.SourceComponent = Registered;
	TestFalse(TEXT("Device cannot execute in another world"),
		Registered->GetActionExecutor()->Begin(OtherWorld.Get(), Registered, Slot, Source.Get(), Context));
	Context.DeviceHost = World->SpawnActor<AActor>();
	TestFalse(TEXT("DeviceHost cannot impersonate another actor"),
		Registered->GetActionExecutor()->Begin(World, Registered, Slot, Source.Get(), Context));
	if (Context.DeviceHost) Context.DeviceHost->Destroy();
	Context.DeviceHost = nullptr;
	Actor->Destroy();
	OtherWorld->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEExecutionStaleSourceTest, "DIVE.Execution.StaleDefinitionSource",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FDIVEExecutionStaleSourceTest::RunTest(const FString&)
{
	TStrongObjectPtr<UDIVEInspectableComponent> Device(NewObject<UDIVEInspectableComponent>());
	TStrongObjectPtr<UDIVETestReentrantAction> Source(NewObject<UDIVETestReentrantAction>());
	TStrongObjectPtr<UDIVETestReentrantAction> Strategy(NewObject<UDIVETestReentrantAction>());
	FDIVEActionBinding& Binding = Device->Bindings.AddDefaulted_GetRef();
	Binding.BindingId = TEXT("LiveBinding");
	Binding.Actions.Add(nullptr);
	Binding.Actions.Add(Source.Get());
	Strategy->SetDefinitionSource(Source.Get());
	TestTrue(TEXT("Live strategy resolves its authored binding"), DIVEDisassembly::FindOwningBinding(Device.Get(), Strategy.Get()) == &Binding);
	Binding.Actions[1] = nullptr;
	Source.Reset();
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	TestNull(TEXT("Definition source has actually been collected"), Strategy->GetDefinitionSource());
	TestNull(TEXT("Stale source cannot resolve through an empty action slot"), DIVEDisassembly::FindOwningBinding(Device.Get(), Strategy.Get()));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEExecutionCommandQueueTest, "DIVE.Execution.CommandQueue",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FDIVEExecutionCommandQueueTest::RunTest(const FString&)
{
	UWorld* World = nullptr;
	if (GEngine) for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
	}
	if (!TestNotNull(TEXT("A running game world is required"), World)) return false;
	TStrongObjectPtr<UDIVEInspectableComponent> Device(NewObject<UDIVEInspectableComponent>());
	TStrongObjectPtr<UDIVETestReentrantAction> A(NewObject<UDIVETestReentrantAction>()), B(NewObject<UDIVETestReentrantAction>());
	TStrongObjectPtr<UDIVETestActionScenario> HA(NewObject<UDIVETestActionScenario>()), HB(NewObject<UDIVETestActionScenario>());
	TStrongObjectPtr<USphereComponent> TA(NewObject<USphereComponent>()), TB(NewObject<USphereComponent>());
	A->Scenario = HA.Get(); B->Scenario = HB.Get();
	FDIVEContinuousActionSlot SA, SB;
	FDIVEActionContext CA, CB;
	CA.SourceComponent = Device.Get(); CA.Target = TA.Get();
	CB = CA; CB.Target = TB.Get();
	TestTrue(TEXT("Start A"), DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), SA, A.Get(), CA));
	TestTrue(TEXT("Start B"), DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), SB, B.Get(), CB));
	bool InsideA = false, NestedUpdate = false, NestedEnd = false;
	int32 UpdateCount = 0, AUpdateCount = 0;
	HB->DuringUpdate = [&]
	{
		++UpdateCount;
		NestedUpdate |= InsideA;
		DIVEActionExecution::UpdateContinuousAction(World, SA, FDIVEInteractionUpdate());
	};
	HB->DuringEnd = [&] { NestedEnd |= InsideA; };
	HA->DuringUpdate = [&]
	{
		InsideA = true;
		++AUpdateCount;
		DIVEActionExecution::UpdateContinuousAction(World, SB, FDIVEInteractionUpdate());
		TestEqual(TEXT("B update deferred while A hook runs"), UpdateCount, 0);
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		InsideA = false;
	};
	DIVEActionExecution::UpdateContinuousAction(World, SA, FDIVEInteractionUpdate());
	TestFalse(TEXT("B.Update does not enter A callback"), NestedUpdate);
	TestEqual(TEXT("Queued B update delivered exactly once"), UpdateCount, 1);
	TestEqual(TEXT("A -> B -> A recursive update is rejected without an endless queue"), AUpdateCount, 1);

	HA->DuringUpdate = [&]
	{
		InsideA = true;
		DIVEActionExecution::UpdateContinuousAction(World, SB, FDIVEInteractionUpdate());
		DIVEActionExecution::EndContinuousAction(World, Device.Get(), SB, true);
		DIVEActionExecution::EndContinuousAction(World, Device.Get(), SB, false);
		TestEqual(TEXT("No End inside A hook"), HB->EndCount, 0);
		InsideA = false;
	};
	DIVEActionExecution::UpdateContinuousAction(World, SA, FDIVEInteractionUpdate());
	TestEqual(TEXT("Pending termination suppresses stale queued update"), UpdateCount, 1);
	TestEqual(TEXT("Repeated End coalesces to one cleanup"), HB->EndCount, 1);
	TestFalse(TEXT("Cancel wins over queued commit"), HB->bLastCommit);
	TestFalse(TEXT("B.End does not enter A callback"), NestedEnd);
	TestFalse(TEXT("Terminated B not active"), SB.IsActive());
	TestTrue(TEXT("Restart B after queue drained"), DIVEActionExecution::TryBeginContinuousAction(World, Device.Get(), SB, B.Get(), CB));

	HA->DuringUpdate = [&]
	{
		InsideA = true;
		DIVEActionExecution::UpdateContinuousAction(World, SB, FDIVEInteractionUpdate());
		Device->GetActionExecutor()->InvalidateDefinitions();
		TestEqual(TEXT("Invalidation cleanup is deferred"), HA->EndCount, 0);
		TestEqual(TEXT("B not ended twice inside invalidation request"), HB->EndCount, 1);
		InsideA = false;
	};
	DIVEActionExecution::UpdateContinuousAction(World, SA, FDIVEInteractionUpdate());
	TestEqual(TEXT("Invalidation suppresses queued update"), UpdateCount, 1);
	TestEqual(TEXT("Invalidation ends A once"), HA->EndCount, 1);
	TestEqual(TEXT("Invalidation ends restarted B once"), HB->EndCount, 2);
	TestFalse(TEXT("No B cleanup nested in A"), NestedEnd);
	TestFalse(TEXT("Invalidation releases A"), SA.IsActive());
	TestFalse(TEXT("Invalidation releases B"), SB.IsActive());
	HA->DuringUpdate = nullptr;
	HB->DuringUpdate = nullptr;
	HB->DuringEnd = nullptr;
	return true;
}
#endif
