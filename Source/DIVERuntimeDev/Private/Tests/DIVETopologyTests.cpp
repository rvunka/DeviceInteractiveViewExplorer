// Copyright (c) 2026. All Rights Reserved.
#if WITH_DEV_AUTOMATION_TESTS
#include "DIVECompiledDeviceTopology.h"
#include "DIVEWorldRegistrySubsystem.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVEInspectableComponent.h"
#include "DIVEActionExecutor.h"
#include "Tests/DIVEActionValueSinkTestTypes.h"
#include "Actions/DIVEBuiltInActions.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/GarbageCollection.h"

namespace
{
struct FTopologyFixture
{
	UWorld *World = nullptr;
	AActor *Actor = nullptr;
	UDIVEInspectableComponent *Device = nullptr;
	USceneComponent *Base = nullptr;
	FTopologyFixture()
	{
		if (GEngine)
			for (const auto &Context : GEngine->GetWorldContexts())
				if (Context.World() && Context.World()->IsGameWorld())
				{
					World = Context.World();
					break;
				}
		if (!World)
			return;
		Actor = World->SpawnActor<AActor>();
		Base = NewObject<USceneComponent>(Actor, TEXT("Base"));
		Actor->SetRootComponent(Base);
		Actor->AddInstanceComponent(Base);
		Base->RegisterComponent();
		Device = NewObject<UDIVEInspectableComponent>(Actor);
		Actor->AddInstanceComponent(Device);
		Device->RegisterComponent();
		Device->UnregisterDevice();
		Device->Bindings.Reset();
	}
	~FTopologyFixture()
	{
		if (IsValid(Actor))
			Actor->Destroy();
	}
	USphereComponent *Part(FName Name, USceneComponent *Parent = nullptr)
	{
		auto *Component = NewObject<USphereComponent>(Actor, Name);
		Component->SetMobility(EComponentMobility::Movable);
		Component->BodyInstance.bAutoWeld = false;
		Component->SetupAttachment(Parent ? Parent : Base);
		Component->SetRelativeLocation(FVector(12, 23, 34));
		Actor->AddInstanceComponent(Component);
		Component->RegisterComponent();
		return Component;
	}
	FDIVEActionBinding &Bind(FName Id, UPrimitiveComponent *Target, UDIVEDeviceAction *Action)
	{
		FDIVEActionBinding Binding;
		Binding.BindingId = Id;
		Binding.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
		Binding.Targets.MatchValues.Add(Target->GetFName());
		Binding.Actions.Add(Action);
		return Device->Bindings.Add_GetRef(Binding);
	}
};
} // namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVETopologyLifetimeTest, "DIVE.Topology.RegistrationAndBaseline",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVETopologyLifetimeTest::RunTest(const FString &)
{
	FTopologyFixture F;
	if (!TestNotNull(TEXT("Game world required"), F.World))
		return false;
	auto *BoltA = F.Part(TEXT("BoltA"));
	auto *BoltB = F.Part(TEXT("BoltB"));
	BoltA->ComponentTags.Add(TEXT("Bolts"));
	BoltB->ComponentTags.Add(TEXT("Bolts"));
	auto *Threaded = NewObject<UDIVEThreadedDriveAction>(F.Device);
	auto &Binding = F.Bind(TEXT("Bolts"), BoltA, Threaded);
	Binding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	Binding.Targets.MatchValues = {TEXT("Bolts")};
	TestEqual(TEXT("Registration compiles"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	auto *State = F.Device->GetRuntimeState();
	const auto *Topology = State->GetTopology();
	if (!TestNotNull(TEXT("Published snapshot"), Topology))
		return false;
	const FGuid Epoch = State->GetDeviceEpoch();
	const auto PartA = *Topology->FindPart(BoltA), PartB = *Topology->FindPart(BoltB);
	TestTrue(TEXT("One binding creates distinct parts"), PartA.Id != PartB.Id);
	const FTransform Seat = BoltA->GetRelativeTransform();
	BoltA->SetRelativeLocation(FVector(100, 0, 0));
	TestTrue(TEXT("Rest captured before first movement"),
	         State->FindInstallation(BoltA)->Rest.FindChecked(BoltA).RelativeToParent.Equals(Seat));
	auto *Registry = F.World->GetSubsystem<UDIVEWorldRegistrySubsystem>();
	FDIVERegisteredPart Discovery;
	TestTrue(TEXT("Discovery finds part"), Registry->Find(BoltA, Discovery));
	TestTrue(TEXT("Discovery uses device epoch and opaque part id"),
	         Discovery.DeviceEpoch == Epoch && Discovery.PartId == PartA.Id);
	TStrongObjectPtr<UDIVEActionExecutor> OldExecutor(F.Device->GetActionExecutor());
	auto Host = OldExecutor->RegisterHost(F.Device);
	FDIVEActionContext Context;
	Context.SourceComponent = F.Device;
	Context.DeviceHost = F.Actor;
	Context.Target = BoltB;
	auto *Press = NewObject<UDIVEMomentaryPressAction>(F.Device);
	F.Device->Bindings[0].Actions.Add(Press);
	TestEqual(TEXT("Rebind late test press"), F.Device->RebindDevice(), EDIVEActionReason::None);
	const auto Start = OldExecutor->Submit(OldExecutor->PrepareInvocation(F.World, Host, Press, Context));
	TestEqual(TEXT("Old execution active"), Start.Status, EDIVEActionStatus::Active);
	F.Device->UnregisterDevice();
	TestFalse(TEXT("Unregister removes reverse index"), Registry->Find(BoltA, Discovery));
	TestEqual(TEXT("Old handle reports stale epoch"), OldExecutor->EndAction(Host, Start.Handle).Reason,
	          EDIVEActionReason::StaleHandle);
	TestEqual(TEXT("Register again"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	TestTrue(TEXT("Registered lifetime has new epoch"), State->GetDeviceEpoch() != Epoch);
	TestTrue(TEXT("New lifetime has new PartId"), State->GetTopology()->FindPart(BoltA)->Id != PartA.Id);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVETopologyValidationTest, "DIVE.Topology.AtomicValidation",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVETopologyValidationTest::RunTest(const FString &)
{
	FTopologyFixture F;
	if (!TestNotNull(TEXT("Game world required"), F.World))
		return false;
	auto *Cover = F.Part(TEXT("Cover"));
	auto *Payload = F.Part(TEXT("Payload"), Cover);
	auto *Demount = NewObject<UDIVEDemountPartAction>(F.Device);
	auto &Binding = F.Bind(TEXT("Cover"), Cover, Demount);
	Binding.Targets.MatchValues.Add(Payload->GetFName());
	const FTransform Before = Cover->GetComponentTransform();
	TestEqual(TEXT("Multi-match needs root"), F.Device->RegisterDevice(), EDIVEActionReason::TopologyMismatch);
	TestNull(TEXT("Failed compiler publishes nothing"), F.Device->GetRuntimeState()->GetTopology());
	TestTrue(TEXT("Invalid candidate does not mutate scene"), Cover->GetComponentTransform().Equals(Before));
	Binding.Root.MatchMode = EDIVETargetMatchMode::ComponentName;
	Binding.Root.MatchValues = {TEXT("Cover")};
	TestEqual(TEXT("Explicit root compiles"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	const auto Epoch = F.Device->GetRuntimeState()->GetDeviceEpoch();
	const auto Revision = F.Device->GetRuntimeState()->GetTopologyRevision();
	const auto Id = F.Device->GetRuntimeState()->GetTopology()->FindPart(Cover)->Id;
	TestEqual(TEXT("Payload maps to same part"), F.Device->GetRuntimeState()->GetTopology()->FindPart(Payload)->Id, Id);
	// A second structural owner of the same root cannot partially replace the old snapshot.
	F.Bind(TEXT("Conflicting"), Cover, NewObject<UDIVEThreadedDriveAction>(F.Device));
	TestEqual(TEXT("Overlapping owner refused"), F.Device->RebindDevice(), EDIVEActionReason::TopologyMismatch);
	TestTrue(TEXT("Old epoch and revision intact"), F.Device->GetRuntimeState()->GetDeviceEpoch() == Epoch &&
	                                                    F.Device->GetRuntimeState()->GetTopologyRevision() == Revision);
	TestTrue(TEXT("Old root/payload intact"), F.Device->GetRuntimeState()->GetTopology()->FindPart(Payload)->Id == Id);
	F.Device->Bindings.Pop();
	auto *Condition = NewObject<UDIVEPartsUnblockedCondition>(Demount);
	Condition->Holders.MatchMode = EDIVETargetMatchMode::ComponentName;
	Condition->Holders.MatchValues = {TEXT("Payload")};
	Demount->Condition = Condition;
	TestEqual(TEXT("Independent holder inside aggregate is detected as incompatible ownership"),
	          F.Device->RebindDevice(), EDIVEActionReason::TopologyMismatch);
	Demount->Condition = nullptr;
	Demount->DriveTarget.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
	TestEqual(TEXT("Ambiguous DriveTarget rejected"), F.Device->RebindDevice(), EDIVEActionReason::TopologyMismatch);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVETopologyRebindTest, "DIVE.Topology.DetachedMigrationAndExternalChange",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVETopologyRebindTest::RunTest(const FString &)
{
	FTopologyFixture F;
	if (!TestNotNull(TEXT("Game world required"), F.World))
		return false;
	auto *Cover = F.Part(TEXT("Cover"));
	auto *Payload = F.Part(TEXT("Payload"), Cover);
	auto *Demount = NewObject<UDIVEDemountPartAction>(F.Device);
	Demount->Disposition = EDIVEPartDisposition::Stash;
	auto *Install = NewObject<UDIVEInstallPartAction>(F.Device);
	auto &Binding = F.Bind(TEXT("Cover"), Cover, Demount);
	Binding.Actions.Add(Install);
	TestEqual(TEXT("Register"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	auto *State = F.Device->GetRuntimeState();
	const auto Id = State->GetTopology()->FindPart(Cover)->Id;
	const auto Epoch = State->GetDeviceEpoch();
	const auto FirstSequence = State->AllocateExecutionSequence();
	FDIVEActionContext Context;
	Context.SourceComponent = F.Device;
	Context.DeviceHost = F.Actor;
	Context.Target = Cover;
	Context.BindingId = TEXT("Cover");
	TestTrue(TEXT("Registered Demount executes"), F.Device->ExecuteAction(Demount, Context));
	TestTrue(TEXT("Payload stashed as compiled member"), Payload->bHiddenInGame);
	TestEqual(TEXT("Compatible rebind while detached"), F.Device->RebindDevice(), EDIVEActionReason::None);
	TestEqual(TEXT("Part identity preserved"), State->GetTopology()->FindPart(Payload)->Id, Id);
	TestTrue(TEXT("Epoch and sequence preserved"),
	         State->GetDeviceEpoch() == Epoch && State->AllocateExecutionSequence() > FirstSequence);
	TestTrue(TEXT("Committed disposition survives rebind"), State->FindInstallation(Cover)->bDemounted);
	TestTrue(TEXT("Install from registered baseline"), F.Device->ExecuteAction(Install, Context));
	TestEqual(TEXT("Payload restored under cover"), Payload->GetAttachParent(), static_cast<USceneComponent *>(Cover));
	auto *Press = NewObject<UDIVEMomentaryPressAction>(F.Device);
	F.Device->Bindings[0].Actions.Add(Press);
	TestEqual(TEXT("Rebind late test press"), F.Device->RebindDevice(), EDIVEActionReason::None);
	auto *Executor = F.Device->GetActionExecutor();
	auto Host = Executor->RegisterHost(F.Device);
	auto Result = Executor->Submit(Executor->PrepareInvocation(F.World, Host, Press, Context));
	TestEqual(TEXT("Gesture active"), Result.Status, EDIVEActionStatus::Active);
	Cover->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Executor->UpdateAction(Host, Result.Handle, {});
	TestEqual(TEXT("Unnotified detach cancels affected gesture"), Executor->GetActionResult(Host, Result.Handle).Reason,
	          EDIVEActionReason::TopologyMismatch);
	F.Device->NotifyExternalChange();
	TestEqual(TEXT("Dirty topology refuses prepare"),
	          Executor->PrepareInvocation(F.World, Host, Press, Context).Availability.Reason,
	          EDIVEActionReason::TopologyMismatch);
	Cover->AttachToComponent(F.Base, FAttachmentTransformRules::KeepRelativeTransform);
	TestEqual(TEXT("Successful rebind clears dirty state"), F.Device->RebindDevice(), EDIVEActionReason::None);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVETopologyHoldersTest, "DIVE.Topology.HoldersAndWeakRegistry",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVETopologyHoldersTest::RunTest(const FString &)
{
	FTopologyFixture F;
	if (!TestNotNull(TEXT("Game world required"), F.World))
		return false;
	auto *A = F.Part(TEXT("A"));
	auto *B = F.Part(TEXT("B"));
	auto *DemountA = NewObject<UDIVEDemountPartAction>(F.Device);
	auto *DemountB = NewObject<UDIVEDemountPartAction>(F.Device);
	auto *CA = NewObject<UDIVEPartsUnblockedCondition>(DemountA);
	auto *CB = NewObject<UDIVEPartsUnblockedCondition>(DemountB);
	CA->Holders.MatchMode = EDIVETargetMatchMode::ComponentName;
	CA->Holders.MatchValues = {TEXT("B")};
	CB->Holders.MatchMode = EDIVETargetMatchMode::ComponentName;
	CB->Holders.MatchValues = {TEXT("A")};
	DemountA->Condition = CA;
	DemountB->Condition = CB;
	F.Bind(TEXT("A"), A, DemountA);
	F.Bind(TEXT("B"), B, DemountB);
	TestEqual(TEXT("Holders cycle rejected"), F.Device->RegisterDevice(), EDIVEActionReason::TopologyMismatch);
	DemountB->Condition = nullptr;
	TestEqual(TEXT("Acyclic holders accepted"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	const auto *Topology = F.Device->GetRuntimeState()->GetTopology();
	TestTrue(TEXT("Forward/reverse adjacency"), Topology->FindPart(A)->Holders.Contains(Topology->FindPart(B)->Id) &&
	                                                Topology->FindPart(B)->HeldBy.Contains(Topology->FindPart(A)->Id));
	auto *Other = NewObject<UDIVEInspectableComponent>(F.Actor);
	F.Actor->AddInstanceComponent(Other);
	TestEqual(TEXT("Second device cannot register same primitives"), Other->RegisterDevice(),
	          EDIVEActionReason::TopologyMismatch);
	FDIVERegisteredPart Found;
	auto *Registry = F.World->GetSubsystem<UDIVEWorldRegistrySubsystem>();
	TestTrue(TEXT("Failure preserves original registry owner"),
	         Registry->Find(A, Found) && Found.Device.Get() == F.Device);
	TWeakObjectPtr<UDIVEInspectableComponent> WeakDevice(F.Device);
	TWeakObjectPtr<UPrimitiveComponent> WeakPrimitive(A);
	F.Actor->Destroy();
	F.Actor = nullptr;
	CollectGarbage(RF_NoFlags);
	TestFalse(TEXT("Registry does not keep device alive"), WeakDevice.IsValid());
	TestFalse(TEXT("Registry does not keep primitive alive"), WeakPrimitive.IsValid());
	TestFalse(TEXT("Stale lookup fails"), Registry->Find(WeakPrimitive.Get(), Found));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVETopologyCatalogTest, "DIVE.Topology.CatalogTransaction",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVETopologyCatalogTest::RunTest(const FString &)
{
	FTopologyFixture F;
	if (!TestNotNull(TEXT("Game world required"), F.World))
		return false;
	auto *Cover = F.Part(TEXT("Cover"));
	TStrongObjectPtr<UDIVEActionCatalogAsset> A(NewObject<UDIVEActionCatalogAsset>()),
	    B(NewObject<UDIVEActionCatalogAsset>()), Invalid(NewObject<UDIVEActionCatalogAsset>());
	FDIVEActionBinding Binding;
	Binding.BindingId = TEXT("Cover");
	Binding.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
	Binding.Targets.MatchValues = {TEXT("Cover")};
	auto *Demount = NewObject<UDIVEDemountPartAction>(A.Get());
	Demount->Disposition = EDIVEPartDisposition::Stash;
	Binding.Actions = {Demount, NewObject<UDIVEInstallPartAction>(A.Get())};
	A->Bindings = {Binding};
	TestEqual(TEXT("Catalog authored before register"), F.Device->SetActionCatalog(A.Get()), EDIVEActionReason::None);
	TestEqual(TEXT("Register catalog topology"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	auto *State = F.Device->GetRuntimeState();
	const auto Id = State->GetTopology()->FindPart(Cover)->Id;
	State->GetDrivenRest().CommitTurns(Cover, 0.375f);
	FDIVEActionContext Context;
	Context.SourceComponent = F.Device;
	Context.DeviceHost = F.Actor;
	Context.Target = Cover;
	Context.BindingId = TEXT("Cover");
	auto *RuntimeDemount = F.Device->FindActionInstance(UDIVEDemountPartAction::StaticClass(), TEXT("Cover"));
	TestTrue(TEXT("Demount with old catalog"), F.Device->ExecuteAction(RuntimeDemount, Context));
	B->Bindings = A->Bindings;
	TestEqual(TEXT("Compatible catalog replaces atomically while stashed"), F.Device->SetActionCatalog(B.Get()),
	          EDIVEActionReason::None);
	TestTrue(TEXT("Preserves part/rest/committed disposition"),
	         State->GetTopology()->FindPart(Cover)->Id == Id && State->FindInstallation(Cover)->bDemounted);
	TestEqual(TEXT("Committed control state migrates with catalog"), State->GetDrivenRest().Find(Cover)->CommittedTurns,
	          0.375f);
	const uint64 Revision = State->GetTopologyRevision();
	Invalid->Bindings = A->Bindings;
	Invalid->Bindings.Add(A->Bindings[0]);
	TestEqual(TEXT("Invalid catalog rejected"), F.Device->SetActionCatalog(Invalid.Get()),
	          EDIVEActionReason::TopologyMismatch);
	TestTrue(TEXT("Invalid replacement retains old catalog and snapshot"),
	         F.Device->ActionCatalog == B.Get() && State->GetTopologyRevision() == Revision &&
	             State->GetTopology()->FindPart(Cover)->Id == Id);
	TestTrue(TEXT("Old accepted configuration remains executable"),
	         F.Device->ExecuteAction(F.Device->FindActionInstance(UDIVEInstallPartAction::StaticClass(), TEXT("Cover")),
	                                 Context));
	TestFalse(TEXT("Template action never starts"), Demount->GetWorld() != nullptr);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVETopologyChildActorTest, "DIVE.Topology.ChildActorIdentityAndRetirement",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVETopologyChildActorTest::RunTest(const FString &)
{
	FTopologyFixture F;
	if (!TestNotNull(TEXT("Game world required"), F.World))
		return false;
	TArray<AActor *> Children;
	TArray<USphereComponent *> Primitives;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		auto *Actor = F.World->SpawnActor<AActor>();
		Children.Add(Actor);
		auto *Primitive = NewObject<USphereComponent>(Actor, TEXT("Mesh"));
		Actor->SetRootComponent(Primitive);
		Actor->AddInstanceComponent(Primitive);
		Primitive->RegisterComponent();
		Actor->AttachToActor(F.Actor, FAttachmentTransformRules::KeepRelativeTransform);
		Primitives.Add(Primitive);
	}
	TestEqual(TEXT("Register repeated mesh names across actors"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	auto *State = F.Device->GetRuntimeState();
	const auto *Topology = State->GetTopology();
	TestTrue(TEXT("Actor path disambiguates component identities"),
	         Topology->Components[0].Key != Topology->Components[1].Key &&
	             Topology->FindPart(Primitives[0])->Id != Topology->FindPart(Primitives[1])->Id);
	FDIVETargetQuery Query;
	Query.MatchMode = EDIVETargetMatchMode::ComponentName;
	Query.MatchValues = {TEXT("Mesh")};
	TArray<UPrimitiveComponent *> Matches;
	Topology->Resolve(Query, Matches);
	TestEqual(TEXT("Name query explicitly has two matches"), Matches.Num(), 2);
	Query.MatchValues = {FName(*Primitives[0]->GetPathName())};
	Topology->Resolve(Query, Matches);
	TestTrue(TEXT("Full actor/component key resolves uniquely"), Matches.Num() == 1 && Matches[0] == Primitives[0]);
	TStrongObjectPtr<UDIVETestActionScenario> Hooks(NewObject<UDIVETestActionScenario>());
	auto *Action = NewObject<UDIVETestReentrantAction>(F.Device);
	Action->Scenario = Hooks.Get();
	F.Bind(TEXT("Callback"), Primitives[0], Action);
	TestEqual(TEXT("Bind retirement action"), F.Device->RebindDevice(), EDIVEActionReason::None);
	TStrongObjectPtr<UDIVEActionExecutor> Executor(F.Device->GetActionExecutor());
	const auto Host = Executor->RegisterHost(F.Device);
	const auto Epoch = State->GetDeviceEpoch();
	Hooks->DuringBegin = [&] {
		F.Device->UnregisterDevice();
		TestTrue(TEXT("Epoch survives unfinished hook"), State->GetDeviceEpoch() == Epoch);
		TestEqual(TEXT("Re-registration inside retirement rejected"), F.Device->RegisterDevice(),
		          EDIVEActionReason::ReentrantCommand);
		TestFalse(TEXT("No replacement host during retirement"), Executor->RegisterHost(F.Device).HostId.IsValid());
	};
	FDIVEActionContext Context;
	Context.SourceComponent = F.Device;
	Context.DeviceHost = F.Actor;
	Context.Target = Primitives[0];
	Executor->Submit(Executor->PrepareInvocation(F.World, Host, Action, Context));
	TestEqual(TEXT("Cleanup exactly once"), Hooks->EndCount, 1);
	TestFalse(TEXT("Cleanup after Begin unwinds"), Hooks->bEndedInsideBegin);
	TestTrue(TEXT("Epoch retired after cleanup"), State->GetDeviceEpoch() != Epoch && !State->IsDeviceRegistered());
	for (auto *Actor : Children)
		Actor->Destroy();
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVETopologyBodyAliasTest, "DIVE.Topology.BodyAliasesAndLostParent",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVETopologyBodyAliasTest::RunTest(const FString &)
{
	FTopologyFixture F;
	if (!TestNotNull(TEXT("Game world required"), F.World))
		return false;
	auto *A = F.Part(TEXT("BodyA"));
	auto *B = F.Part(TEXT("BodyB"));
	A->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	A->SetSimulatePhysics(true);
	B->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	B->AttachToComponent(A, FAttachmentTransformRules(EAttachmentRule::KeepWorld, true));
	B->WeldTo(A);
	TestTrue(TEXT("Fixture creates a shared welded body"), A->GetBodyInstance() == B->GetBodyInstance());
	auto *Mount = NewObject<USceneComponent>(F.Actor);
	F.Actor->AddInstanceComponent(Mount);
	Mount->SetupAttachment(F.Base);
	Mount->RegisterComponent();
	auto *C = F.Part(TEXT("OnMount"), Mount);
	TestEqual(TEXT("Register body aliases"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	const auto *Topology = F.Device->GetRuntimeState()->GetTopology();
	const auto *PA = Topology->FindPart(A);
	const auto *PB = Topology->FindPart(B);
	bool bSharedResource = false;
	for (const auto &Resource : PA->Resources)
		bSharedResource |= PB->Resources.Contains(Resource);
	TestTrue(TEXT("Same physics body has common resource alias"), bSharedResource);
	const auto &Baseline = Topology->Components[Topology->ComponentIndex.FindChecked(A)];
	TestTrue(TEXT("Physics profile captured at registration"),
	         Baseline.Rest.bSimulating && Baseline.Rest.Mobility == A->Mobility &&
	             Baseline.Rest.CollisionProfile == A->GetCollisionProfileName());
	Mount->DestroyComponent();
	TestFalse(TEXT("Lost nonprimitive parent invalidates operation projection"),
	          F.Device->GetRuntimeState()->ValidateProjection(C));
	const auto Revision = F.Device->GetRuntimeState()->GetTopologyRevision();
	TestEqual(TEXT("Lost authored parent rejects rebind"), F.Device->RebindDevice(),
	          EDIVEActionReason::TopologyMismatch);
	TestEqual(TEXT("Failed parent rebind preserves revision"), F.Device->GetRuntimeState()->GetTopologyRevision(),
	          Revision);
	return true;
}
#endif
