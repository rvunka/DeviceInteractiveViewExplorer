// Copyright (c) 2026. All Rights Reserved.
#if WITH_DEV_AUTOMATION_TESTS
#include "DIVEActionExecutor.h"
#include "DIVEDriveMapping.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVEInspectableComponent.h"
#include "DIVEResourceClaimsSubsystem.h"
#include "Actions/DIVEBuiltInActions.h"
#include "Tests/DIVEActionValueSinkTestTypes.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "DIVEMonitorSession.h"
#include "DIVEMonitorPresenter.h"
#include "DIVEPlayerComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/BodyInstance.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/GarbageCollection.h"
#include <type_traits>
#include <utility>

namespace
{

template <class T, class = void> struct THasPublicExecute : std::false_type
{
};
template <class T>
struct THasPublicExecute<
    T, std::void_t<decltype(std::declval<T *>()->Execute(std::declval<const FDIVEActionContext &>()))>> : std::true_type
{
};
static_assert(!THasPublicExecute<UDIVEDeviceAction>::value,
              "Execute is an extension hook, not a public native command");
bool TryReflectiveBegin(UDIVEContinuousDeviceAction *Action, const FDIVEActionContext &Context)
{
	struct FParameters
	{
		FDIVEActionContext Context;
		bool ReturnValue = false;
	} Parameters;
	Parameters.Context = Context;
	Action->ProcessEvent(Action->FindFunctionChecked(TEXT("BeginInteraction")), &Parameters);
	return Parameters.ReturnValue;
}
struct FClaimsFixture
{
	UWorld *World = nullptr;
	AActor *Actor = nullptr;
	USceneComponent *Base = nullptr;
	UDIVEInspectableComponent *Device = nullptr;
	FClaimsFixture()
	{
		if (GEngine)
			for (const auto &C : GEngine->GetWorldContexts())
				if (C.World() && C.World()->IsGameWorld())
				{
					World = C.World();
					break;
				}
		if (!World)
			return;
		Actor = World->SpawnActor<AActor>();
		Base = NewObject<USceneComponent>(Actor);
		Actor->SetRootComponent(Base);
		Actor->AddInstanceComponent(Base);
		Base->RegisterComponent();
		Device = NewObject<UDIVEInspectableComponent>(Actor);
		Actor->AddInstanceComponent(Device);
		Device->RegisterComponent();
		Device->UnregisterDevice();
		Device->Bindings.Reset();
	}
	~FClaimsFixture()
	{
		if (IsValid(Actor))
			Actor->Destroy();
	}
	USphereComponent *Part(FName Name, USceneComponent *Parent = nullptr)
	{
		auto *P = NewObject<USphereComponent>(Actor, Name);
		P->SetMobility(EComponentMobility::Movable);
		P->BodyInstance.bAutoWeld = false;
		P->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		P->SetupAttachment(Parent ? Parent : Base);
		Actor->AddInstanceComponent(P);
		P->RegisterComponent();
		return P;
	}
	FDIVEActionBinding &Bind(FName Id, UPrimitiveComponent *Target, UDIVEDeviceAction *Action)
	{
		FDIVEActionBinding B;
		B.BindingId = Id;
		B.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
		B.Targets.MatchValues = {Target->GetFName()};
		B.Actions = {Action};
		return Device->Bindings.Add_GetRef(B);
	}
	FDIVEActionContext Context(UPrimitiveComponent *Target) const
	{
		FDIVEActionContext C;
		C.SourceComponent = Device;
		C.DeviceHost = Actor;
		C.Target = Target;
		C.PickTarget = FDIVEFocusTarget::FromPrimitive(Target, NAME_None);
		return C;
	}
	FDIVEActionResult Start(const FDIVEActionHostHandle &Host, UDIVEDeviceAction *Action, UPrimitiveComponent *Target)
	{
		auto *E = Device->GetActionExecutor();
		return E->Submit(E->PrepareInvocation(World, Host, Action, Context(Target)));
	}
};
FDIVEHostCapabilities PhysicalCaps()
{
	FDIVEHostCapabilities C;
	C.Flags |= int32(EDIVEHostCapability::Physical);
	C.bPhysicalBackendAvailable = true;
	return C;
}
} // namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEClaimsAggregateTest, "DIVE.Claims.AggregateAndRollback",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEClaimsAggregateTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!TestNotNull(TEXT("Real game world"), F.World))
		return false;
	auto *Cover = F.Part(TEXT("Cover"));
	auto *Payload = F.Part(TEXT("Payload"), Cover);
	auto *Other = F.Part(TEXT("Other"));
	auto *Demount = NewObject<UDIVEDemountPartAction>(F.Device);
	Demount->Disposition = EDIVEPartDisposition::Kinematic;
	auto *Install = NewObject<UDIVEInstallPartAction>(F.Device);
	auto *Press = NewObject<UDIVEMomentaryPressAction>(F.Device);
	auto *Independent = NewObject<UDIVEMomentaryPressAction>(F.Device);
	auto &CoverBinding = F.Bind(TEXT("Cover"), Cover, Demount);
	CoverBinding.Actions.Add(Install);
	CoverBinding.Targets.MatchValues.Add(TEXT("Payload"));
	CoverBinding.Root.MatchMode = EDIVETargetMatchMode::ComponentName;
	CoverBinding.Root.MatchValues = {TEXT("Cover")};
	F.Bind(TEXT("PayloadControl"), Payload, Press);
	F.Bind(TEXT("Independent"), Other, Independent);
	TStrongObjectPtr<UDIVETestActionScenario> Hooks(NewObject<UDIVETestActionScenario>());
	auto *Failure = NewObject<UDIVETestReentrantAction>(F.Device);
	Failure->Scenario = Hooks.Get();
	Hooks->bBeginSucceeds = false;
	F.Bind(TEXT("Failure"), Payload, Failure);
	if (!TestEqual(TEXT("Register"), F.Device->RegisterDevice(), EDIVEActionReason::None))
		return false;
	auto *E = F.Device->GetActionExecutor();
	TStrongObjectPtr<UDIVETestProtocolSink> OwnerA(NewObject<UDIVETestProtocolSink>()),
	    OwnerB(NewObject<UDIVETestProtocolSink>());
	auto A = E->RegisterHostWithCapabilities(OwnerA.Get(), PhysicalCaps()), B = E->RegisterHost(OwnerB.Get());
	TestEqual(TEXT("Demount commits"), F.Start(A, Demount, Payload).Status, EDIVEActionStatus::Completed);
	auto Prepared = E->PrepareInvocation(F.World, A, Demount, F.Context(Payload));
	TestTrue(TEXT("Root resolved before availability; original pick preserved"),
	         Prepared.GetResolvedContext().Target == Cover &&
	             Prepared.GetResolvedContext().PickTarget.Primitive.Get() == Payload);
	const auto PartId = F.Device->GetRuntimeState()->GetTopology()->FindPart(Cover)->Id;
	auto Reservation = E->ReservePart(A, PartId);
	TestEqual(TEXT("Pre-grab reserve holds full part"), Reservation.Status, EDIVEActionStatus::Active);
	TestEqual(TEXT("Payload control blocked by aggregate"), F.Start(B, Press, Payload).Reason, EDIVEActionReason::Busy);
	TestEqual(TEXT("Install blocked by physical reservation"), F.Start(B, Install, Cover).Reason,
	          EDIVEActionReason::Busy);
	auto Parallel = F.Start(B, Independent, Other);
	TestEqual(TEXT("Independent control can run concurrently"), Parallel.Status, EDIVEActionStatus::Active);
	E->EndAction(A, Reservation.Handle);
	TestEqual(TEXT("Failed Begin is terminal"), F.Start(B, Failure, Payload).Reason, EDIVEActionReason::BeginFailed);
	TestEqual(TEXT("Failed Begin cleanup once"), Hooks->EndCount, 1);
	auto Control = F.Start(B, Press, Payload);
	TestEqual(TEXT("Failed Begin releases complete reservation"), Control.Status, EDIVEActionStatus::Active);
	TestEqual(TEXT("Aggregate cannot acquire while payload active"), E->ReservePart(A, PartId).Reason,
	          EDIVEActionReason::Busy);
	E->EndAction(B, Control.Handle);
	E->EndAction(B, Parallel.Handle);
	TestEqual(TEXT("Install after release"), F.Start(B, Install, Cover).Status, EDIVEActionStatus::Completed);
	TestEqual(TEXT("Repeated Install has explicit reason"), F.Start(B, Install, Cover).Reason,
	          EDIVEActionReason::AlreadySeated);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEClaimsWorldAliasTest, "DIVE.Claims.CrossDeviceBodyAlias",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEClaimsWorldAliasTest::RunTest(const FString &)
{
	FClaimsFixture A, B;
	if (!TestNotNull(TEXT("Game world"), A.World))
		return false;
	auto *PA = A.Part(TEXT("BodyA"));
	auto *PB = B.Part(TEXT("BodyB"));
	PA->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PB->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PA->SetSimulatePhysics(true);
	PB->SetSimulatePhysics(true);
	// Deliberately malformed host: physically shared body without sharing component attachment/ownership.
	FBodyInstance *Parent = PA->GetBodyInstance();
	FBodyInstance *Child = PB->GetBodyInstance();
	if (!TestTrue(TEXT("Engine weld creates real cross-device body alias"),
	              Parent->Weld(Child, PB->GetComponentTransform())))
		return false;
	TestTrue(TEXT("Both components resolve same body"), PA->GetBodyInstance() == PB->GetBodyInstance());
	auto *PressA = NewObject<UDIVEMomentaryPressAction>(A.Device);
	auto *PressB = NewObject<UDIVEMomentaryPressAction>(B.Device);
	A.Bind(TEXT("A"), PA, PressA);
	B.Bind(TEXT("B"), PB, PressB);
	TestEqual(TEXT("Register disjoint component index A"), A.Device->RegisterDevice(), EDIVEActionReason::None);
	TestEqual(TEXT("Register disjoint component index B"), B.Device->RegisterDevice(), EDIVEActionReason::None);
	auto *EA = A.Device->GetActionExecutor();
	auto *EB = B.Device->GetActionExecutor();
	auto HA = EA->RegisterHost(A.Device), HB = EB->RegisterHost(B.Device);
	auto First = A.Start(HA, PressA, PA);
	TestEqual(TEXT("First device owns body"), First.Status, EDIVEActionStatus::Active);
	TestEqual(TEXT("Second executor cannot mutate alias"), B.Start(HB, PressB, PB).Reason, EDIVEActionReason::Busy);
	EB->ReleaseHost(HB);
	TestEqual(TEXT("Foreign host cleanup does not release first owner"), EA->GetActionResult(HA, First.Handle).Status,
	          EDIVEActionStatus::Active);
	EA->EndAction(HA, First.Handle);
	HB = EB->RegisterHost(B.Device);
	auto Second = B.Start(HB, PressB, PB);
	TestEqual(TEXT("Body transfers after owner releases"), Second.Status, EDIVEActionStatus::Active);
	EB->EndAction(HB, Second.Handle);
	Parent->UnWeld(Child);
	PB->RecreatePhysicsState();
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEClaimsCapabilityTest, "DIVE.Claims.CapabilitiesAndMutationGate",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEClaimsCapabilityTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!TestNotNull(TEXT("Game world"), F.World))
		return false;
	auto *P = F.Part(TEXT("Control"));
	auto *Press = NewObject<UDIVEMomentaryPressAction>(F.Device);
	F.Bind(TEXT("Press"), P, Press);
	TestEqual(TEXT("Register"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	auto *E = F.Device->GetActionExecutor();
	TStrongObjectPtr<UDIVETestProtocolSink> ReadOwner(NewObject<UDIVETestProtocolSink>()),
	    WriteOwner(NewObject<UDIVETestProtocolSink>());
	FDIVEHostCapabilities ReadCaps;
	ReadCaps.Flags = 0;
	auto Read = E->RegisterHostWithCapabilities(ReadOwner.Get(), ReadCaps), Write = E->RegisterHost(WriteOwner.Get());
	auto Availability = E->PrepareInvocation(F.World, Read, Press, F.Context(P));
	TestEqual(TEXT("Readonly host denied before Begin"), Availability.Availability.Reason,
	          EDIVEActionReason::CapabilityDenied);
	TestEqual(TEXT("Submit shares reason"), E->Submit(Availability).Reason, EDIVEActionReason::CapabilityDenied);
	TArray<FDIVEContextMenuEntry> Menu;
	F.Device->AppendConfiguredContextMenuEntries(F.Context(P).PickTarget, Menu, EDIVEActionPresentation::World, Read);
	TestTrue(TEXT("Menu shares reason"), Menu.ContainsByPredicate([&](const FDIVEContextMenuEntry &Entry) {
		return Entry.Action == Press && !Entry.bEnabled && Entry.Reason == EDIVEActionReason::CapabilityDenied;
	}));
	UDIVEDeviceAction *Primary = nullptr;
	FName Target, Binding;
	TestFalse(TEXT("Primary respects readonly capabilities"),
	          F.Device->TryResolvePrimaryAction(F.Context(P).PickTarget, Primary, Target, Binding, Read));
	auto Result = F.Start(Write, Press, P);
	TestEqual(TEXT("Authorized host starts"), Result.Status, EDIVEActionStatus::Active);
	auto *Strategy = Cast<UDIVEContinuousDeviceAction>(E->GetExecution(Write, Result.Handle)->GetAction());
	TestFalse(TEXT("Direct template Begin denied"), TryReflectiveBegin(Press, F.Context(P)));
	TestFalse(TEXT("Direct active-strategy Begin denied"), TryReflectiveBegin(Strategy, F.Context(P)));
	struct FEndParameters
	{
		bool bCommit = false;
	} EndParameters;
	Strategy->ProcessEvent(Strategy->FindFunctionChecked(TEXT("EndInteraction")), &EndParameters);
	TestEqual(TEXT("Direct End cannot close someone else's handle"), E->GetActionResult(Write, Result.Handle).Status,
	          EDIVEActionStatus::Active);
	TestFalse(TEXT("Mutable hooks are not Blueprint call nodes"), UDIVEContinuousDeviceAction::StaticClass()
	                                                                  ->FindFunctionByName(TEXT("BeginInteraction"))
	                                                                  ->HasAnyFunctionFlags(FUNC_BlueprintCallable));
	auto *Unbound = NewObject<UDIVEMomentaryPressAction>(F.Device);
	TestEqual(TEXT("Unbound source cannot bypass Prepare"), F.Start(Write, Unbound, P).Reason,
	          EDIVEActionReason::InvalidAction);
	auto *Instant = NewObject<UDIVETestInstantAction>(F.Device);
	TStrongObjectPtr<UDIVETestActionScenario> Hooks(NewObject<UDIVETestActionScenario>());
	Instant->Scenario = Hooks.Get();
	struct FExecuteParameters
	{
		FDIVEActionContext Context;
		bool ReturnValue = false;
	} ExecuteParameters;
	ExecuteParameters.Context = F.Context(P);
	Instant->ProcessEvent(Instant->FindFunctionChecked(TEXT("Execute")), &ExecuteParameters);
	TestFalse(TEXT("Reflective Execute denied; public native Execute is compile-time inaccessible"),
	          ExecuteParameters.ReturnValue);
	TestEqual(TEXT("No external hook ran"), Hooks->BeginCount, 0);
	E->EndAction(Write, Result.Handle);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEClaimsStructuralTest, "DIVE.Claims.StructuralReasonsAndStalePrepare",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEClaimsStructuralTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!TestNotNull(TEXT("Game world"), F.World))
		return false;
	auto *Cover = F.Part(TEXT("Cover"));
	auto *Bolt = F.Part(TEXT("Bolt"));
	auto *Demount = NewObject<UDIVEDemountPartAction>(F.Device);
	Demount->Disposition = EDIVEPartDisposition::Kinematic;
	auto *Condition = NewObject<UDIVEPartsUnblockedCondition>(Demount);
	Condition->Holders.MatchMode = EDIVETargetMatchMode::ComponentName;
	Condition->Holders.MatchValues = {TEXT("Bolt")};
	Demount->Condition = Condition;
	auto *InstallCover = NewObject<UDIVEInstallPartAction>(F.Device);
	auto *InstallBolt = NewObject<UDIVEInstallPartAction>(F.Device);
	auto *Threaded = NewObject<UDIVEThreadedDriveAction>(F.Device);
	Threaded->Disposition = EDIVEPartDisposition::Kinematic;
	F.Bind(TEXT("Cover"), Cover, Demount).Actions.Add(InstallCover);
	F.Bind(TEXT("Bolt"), Bolt, Threaded).Actions.Add(InstallBolt);
	TestEqual(TEXT("Register"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	auto *E = F.Device->GetActionExecutor();
	auto H = E->RegisterHost(F.Device);
	TestEqual(TEXT("Explicit Holders reason"), F.Start(H, Demount, Cover).Reason, EDIVEActionReason::BlockedByHolders);
	auto *State = F.Device->GetRuntimeState();
	State->FindInstallation(Bolt)->bDemounted = true;
	Bolt->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	State->NotifyStateChanged();
	auto Stale = E->PrepareInvocation(F.World, H, Demount, F.Context(Cover));
	TestTrue(TEXT("Menu preparation initially enabled"), Stale.Availability.bEnabled);
	TestEqual(TEXT("Install fastener while cover seated"), F.Start(H, InstallBolt, Bolt).Status,
	          EDIVEActionStatus::Completed);
	TestEqual(TEXT("Stale preparation is recomputed before mutation"), E->Submit(Stale).Reason,
	          EDIVEActionReason::BlockedByHolders);
	TestEqual(TEXT("Repeated seated Install"), F.Start(H, InstallCover, Cover).Reason,
	          EDIVEActionReason::AlreadySeated);
	Bolt->BodyInstance.bAutoWeld = true;
	const auto Before = Bolt->GetComponentTransform();
	TestEqual(TEXT("Unsupported control profile rejected"), F.Start(H, Threaded, Bolt).Reason,
	          EDIVEActionReason::UnsupportedProfile);
	TestTrue(TEXT("Prepare does not silently unweld/change profile or pose"),
	         Bolt->BodyInstance.bAutoWeld && Bolt->GetComponentTransform().Equals(Before));
	Bolt->BodyInstance.bAutoWeld = false;
	F.Base->DestroyComponent();
	TestEqual(TEXT("Lost authored parent reported as MissingRest"), F.Start(H, InstallCover, Cover).Reason,
	          EDIVEActionReason::MissingRest);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEClaimsReservationTest, "DIVE.Claims.ReservationLifetime",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEClaimsReservationTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!TestNotNull(TEXT("Game world"), F.World))
		return false;
	auto *A = F.Part(TEXT("A"));
	auto *B = F.Part(TEXT("B"));
	auto *Press = NewObject<UDIVEMomentaryPressAction>(F.Device);
	F.Bind(TEXT("B"), B, Press);
	TestEqual(TEXT("Register"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	auto *E = F.Device->GetActionExecutor();
	TStrongObjectPtr<UDIVETestProtocolSink> Owner(NewObject<UDIVETestProtocolSink>()),
	    Other(NewObject<UDIVETestProtocolSink>());
	auto H = E->RegisterHostWithCapabilities(Owner.Get(), PhysicalCaps()), H2 = E->RegisterHost(Other.Get());
	E->OnActionEvent.AddDynamic(Owner.Get(), &UDIVETestProtocolSink::HandleEvent);
	auto Id = F.Device->GetRuntimeState()->GetTopology()->FindPart(A)->Id;
	FDIVEHostCapabilities NoBackend = PhysicalCaps();
	NoBackend.bPhysicalBackendAvailable = false;
	auto Missing = E->RegisterHostWithCapabilities(F.Device, NoBackend);
	TestEqual(TEXT("Physical request without backend has explicit reason"), E->ReservePart(Missing, Id).Reason,
	          EDIVEActionReason::MissingBackend);
	auto Reservation = E->ReservePart(H, Id);
	TestEqual(TEXT("Reservation active"), Reservation.Status, EDIVEActionStatus::Active);
	TestEqual(TEXT("Acquisition event once"), Owner->Count(EDIVEActionEventType::ReservationStarted), 1);
	auto Independent = F.Start(H2, Press, B);
	TestEqual(TEXT("Other host starts independent control"), Independent.Status, EDIVEActionStatus::Active);
	E->ReleaseHost(H);
	TestEqual(TEXT("Host cleanup releases own reservation"), Owner->Count(EDIVEActionEventType::ReservationEnded), 1);
	TestEqual(TEXT("Other host remains active"), E->GetActionResult(H2, Independent.Handle).Status,
	          EDIVEActionStatus::Active);
	H = E->RegisterHostWithCapabilities(Owner.Get(), PhysicalCaps());
	auto Retry = E->ReservePart(H, Id);
	TestEqual(TEXT("Resource released for a new host lifetime"), Retry.Status, EDIVEActionStatus::Active);
	auto LeaseEnd = E->EndAction(H, Retry.Handle, false, EDIVEActionReason::LeaseLost);
	TestTrue(TEXT("Backend loss releases its reservation with explicit reason"),
	         LeaseEnd.Status == EDIVEActionStatus::Cancelled && LeaseEnd.Reason == EDIVEActionReason::LeaseLost);
	auto Final = E->ReservePart(H, Id);
	E->EndAction(H, Retry.Handle, false, EDIVEActionReason::LeaseLost);
	TestEqual(TEXT("Late End of old reservation cannot release successor"), E->GetActionResult(H, Final.Handle).Status,
	          EDIVEActionStatus::Active);
	A->DestroyComponent();
	E->UpdateAction(H, Final.Handle, {});
	TestEqual(TEXT("Reservation watches target lifetime"), E->GetActionResult(H, Final.Handle).Reason,
	          EDIVEActionReason::TargetLost);
	E->EndAction(H2, Independent.Handle);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEClaimsAtomicServiceTest, "DIVE.Claims.AtomicArbiterAndWeakOwners",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEClaimsAtomicServiceTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!TestNotNull(TEXT("Game world"), F.World))
		return false;
	auto *Arbiter = F.World->GetSubsystem<UDIVEResourceClaimsSubsystem>();
	TStrongObjectPtr<UDIVETestProtocolSink> A(NewObject<UDIVETestProtocolSink>()),
	    B(NewObject<UDIVETestProtocolSink>()), C(NewObject<UDIVETestProtocolSink>());
	FDIVEResourceClaimRequest One, Two, Free;
	One.DeviceEpoch = FGuid::NewGuid();
	One.Keys = {TEXT("claims-test/shared")};
	Two.DeviceEpoch = FGuid::NewGuid();
	Two.Keys = {TEXT("claims-test/free"), TEXT("claims-test/shared")};
	Free.DeviceEpoch = Two.DeviceEpoch;
	Free.Keys = {TEXT("claims-test/free")};
	TestTrue(TEXT("First claim acquired"), Arbiter->TryAcquire(One, A.Get()));
	TestFalse(TEXT("Conflicting request fails atomically"), Arbiter->TryAcquire(Two, B.Get()));
	TestTrue(TEXT("Rejected request leaves no partial key"), Arbiter->TryAcquire(Free, C.Get()));
	Arbiter->Release(B.Get());
	TestFalse(TEXT("Wrong receipt cannot free another owner"), Arbiter->CanAcquire(One));
	FDIVEResourceClaimRequest Whole = One;
	Whole.Keys.Reset();
	Whole.bWholeDevice = true;
	TestFalse(TEXT("Whole-device claim conflicts with active control"), Arbiter->TryAcquire(Whole, B.Get()));
	Arbiter->Release(A.Get());
	Arbiter->Release(C.Get());
	TestTrue(TEXT("Whole-device acquisition after cleanup"), Arbiter->TryAcquire(Whole, B.Get()));
	TestFalse(TEXT("Whole-device owner excludes all controls of same epoch"), Arbiter->TryAcquire(One, A.Get()));
	Arbiter->Release(B.Get());
	TWeakObjectPtr<UDIVETestProtocolSink> Weak;
	{
		auto *Ephemeral = NewObject<UDIVETestProtocolSink>();
		Weak = Ephemeral;
		TestTrue(TEXT("Weak owner claim acquired"), Arbiter->TryAcquire(One, Ephemeral));
	}
	CollectGarbage(RF_NoFlags);
	TestFalse(TEXT("Arbiter cannot keep owner alive"), Weak.IsValid());
	TestTrue(TEXT("Stale owner does not strand resource"), Arbiter->TryAcquire(One, A.Get()));
	Arbiter->Release(A.Get());
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEDeclaredResourcesTest, "DIVE.Claims.DeclaredResourceScopes",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEDeclaredResourcesTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!TestNotNull(TEXT("Game world"), F.World))
		return false;
	auto *A = F.Part(TEXT("A"));
	auto *B = F.Part(TEXT("B"));
	auto *C = F.Part(TEXT("C"));
	auto *PressA = NewObject<UDIVEMomentaryPressAction>(F.Device);
	auto *PressB = NewObject<UDIVEMomentaryPressAction>(F.Device);
	auto *PressC = NewObject<UDIVEMomentaryPressAction>(F.Device);
	F.Bind(TEXT("A"), A, PressA);
	F.Bind(TEXT("B"), B, PressB);
	F.Bind(TEXT("C"), C, PressC);
	TStrongObjectPtr<UDIVETestActionScenario> Hooks(NewObject<UDIVETestActionScenario>());
	auto *Compound = NewObject<UDIVETestReentrantAction>(F.Device);
	Compound->Scenario = Hooks.Get();
	FDIVETargetQuery Additional;
	Additional.MatchMode = EDIVETargetMatchMode::ComponentName;
	Additional.MatchValues = {TEXT("B")};
	Compound->AdditionalResources = {Additional};
	F.Bind(TEXT("Compound"), A, Compound);
	auto *Whole = NewObject<UDIVETestReentrantAction>(F.Device);
	Whole->Scenario = Hooks.Get();
	Whole->ResourceScope = EDIVEActionResourceScope::Device;
	F.Bind(TEXT("Whole"), A, Whole);
	TestEqual(TEXT("Register declared resources"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	auto *E = F.Device->GetActionExecutor();
	auto H = E->RegisterHost(F.Device);
	auto First = F.Start(H, PressB, B);
	auto Blocked = E->PrepareInvocation(F.World, H, Compound, F.Context(A));
	TestEqual(TEXT("Additional resource participates in availability"), Blocked.Availability.Reason,
	          EDIVEActionReason::Busy);
	Blocked.Resources.Reset();
	Blocked.Availability.bEnabled = true;
	TestEqual(TEXT("Tampering with public preparation cannot bypass authoritative resource set"),
	          E->Submit(Blocked).Reason, EDIVEActionReason::Busy);
	auto Unreserved = F.Start(H, PressA, A);
	TestEqual(TEXT("Failure did not partially acquire first target"), Unreserved.Status, EDIVEActionStatus::Active);
	E->EndAction(H, Unreserved.Handle);
	E->EndAction(H, First.Handle);
	auto Composite = F.Start(H, Compound, A);
	TestEqual(TEXT("Compound starts once all resources available"), Composite.Status, EDIVEActionStatus::Active);
	TestEqual(TEXT("Compound owns declared second part"), F.Start(H, PressB, B).Reason, EDIVEActionReason::Busy);
	auto Parallel = F.Start(H, PressC, C);
	TestEqual(TEXT("Unrelated control remains independent"), Parallel.Status, EDIVEActionStatus::Active);
	TestEqual(TEXT("Whole-device request sees existing controls"), F.Start(H, Whole, A).Reason,
	          EDIVEActionReason::Busy);
	B->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	E->UpdateAction(H, Composite.Handle, {});
	TestEqual(TEXT("Update watches declared secondary resource projection"),
	          E->GetActionResult(H, Composite.Handle).Reason, EDIVEActionReason::TopologyMismatch);
	TestTrue(TEXT("Unexpected mutation latches dirty topology"), F.Device->GetRuntimeState()->IsTopologyDirty());
	E->EndAction(H, Parallel.Handle);
	B->AttachToComponent(F.Base, FAttachmentTransformRules::KeepRelativeTransform);
	TestEqual(TEXT("Explicit rebind clears mutation latch"), F.Device->RebindDevice(), EDIVEActionReason::None);
	auto DeviceWide = F.Start(H, Whole, A);
	TestEqual(TEXT("Explicit whole-device scope acquired"), DeviceWide.Status, EDIVEActionStatus::Active);
	TestEqual(TEXT("Whole-device scope excludes all new control owners"), F.Start(H, PressB, B).Reason,
	          EDIVEActionReason::Busy);
	E->EndAction(H, DeviceWide.Handle);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVESinglePreparationPredicateTest, "DIVE.Claims.SinglePredicatePreparation",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVESinglePreparationPredicateTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!TestNotNull(TEXT("Game world"), F.World))
		return false;
	auto *P = F.Part(TEXT("Control"));
	auto *Press = NewObject<UDIVEMomentaryPressAction>(F.Device);
	TStrongObjectPtr<UDIVETestActionScenario> Counter(NewObject<UDIVETestActionScenario>());
	auto *Condition = NewObject<UDIVETestCountingCondition>(Press);
	Condition->Scenario = Counter.Get();
	Press->Condition = Condition;
	F.Bind(TEXT("Press"), P, Press);
	TestEqual(TEXT("Register"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	auto *E = F.Device->GetActionExecutor();
	auto H = E->RegisterHost(F.Device);
	auto Prepared = E->PrepareInvocation(F.World, H, Press, F.Context(P));
	TestTrue(TEXT("Preparation enabled"), Prepared.Availability.bEnabled);
	TestEqual(TEXT("Legacy display/CanExecute reuse one authoritative condition result"), Counter->ConditionCount, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVECyclesTest, "DIVE.Controls.AggregateCyclesAndProfiles",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVECyclesTest::RunTest(const FString &)
{
	for (auto Mode : {EDIVEPartDisposition::Release, EDIVEPartDisposition::Kinematic, EDIVEPartDisposition::Stash})
	{
		FClaimsFixture F;
		if (!TestNotNull(TEXT("Game world"), F.World))
			return false;
		auto *Root = F.Part(TEXT("CycleCover"));
		auto *Payload = F.Part(TEXT("CyclePayload"), Root);
		Root->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Payload->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Root->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Payload->SetEnableGravity(false);
		Payload->SetRelativeLocation(FVector(15, 7, 3));
		const FTransform PayloadRest = Payload->GetRelativeTransform();
		auto *Demount = NewObject<UDIVEDemountPartAction>(F.Device);
		Demount->Disposition = Mode;
		auto *Install = NewObject<UDIVEInstallPartAction>(F.Device);
		auto &Binding = F.Bind(TEXT("Cycle"), Root, Demount);
		Binding.Actions.Add(Install);
		Binding.Targets.MatchValues.Add(Payload->GetFName());
		Binding.Root.MatchMode = EDIVETargetMatchMode::ComponentName;
		Binding.Root.MatchValues = {Root->GetFName()};
		auto *RootPress = NewObject<UDIVEMomentaryPressAction>(F.Device);
		Binding.Actions.Add(RootPress);
		auto *PayloadPress = NewObject<UDIVEMomentaryPressAction>(F.Device);
		F.Bind(TEXT("CyclePayloadPress"), Payload, PayloadPress);
		if (!TestEqual(TEXT("Register cycle"), F.Device->RegisterDevice(), EDIVEActionReason::None))
			return false;
		auto *Executor = F.Device->GetActionExecutor();
		auto Host = Executor->RegisterHost(F.Device);
		for (int Cycle = 0; Cycle < 2; ++Cycle)
		{
			TestEqual(TEXT("Demount commits"), F.Start(Host, Demount, Payload).Status, EDIVEActionStatus::Completed);
			TestEqual(TEXT("Payload remains attached to assembly root"), Payload->GetAttachParent(),
			          static_cast<USceneComponent *>(Root));
			TestTrue(TEXT("Payload local rest preserved"), Payload->GetRelativeTransform().Equals(PayloadRest));
			if (Mode == EDIVEPartDisposition::Release)
				TestTrue(TEXT("Release shares physical body"), Payload->GetBodyInstance() == Root->GetBodyInstance());
			if (Mode == EDIVEPartDisposition::Release)
			{
				auto First = F.Start(Host, RootPress, Root);
				TestEqual(TEXT("Root control can start"), First.Status, EDIVEActionStatus::Active);
				TestEqual(TEXT("Runtime weld alias protects payload control"),
				          F.Start(Host, PayloadPress, Payload).Reason, EDIVEActionReason::Busy);
				Executor->EndAction(Host, First.Handle);
			}
			if (Mode == EDIVEPartDisposition::Stash)
				TestTrue(TEXT("Whole aggregate stashed"), Root->bHiddenInGame && Payload->bHiddenInGame);
			TestEqual(TEXT("Install commits"), F.Start(Host, Install, Root).Status, EDIVEActionStatus::Completed);
			TestTrue(TEXT("Payload rest restored"), Payload->GetRelativeTransform().Equals(PayloadRest));
			TestFalse(TEXT("Install removes runtime weld"), Payload->IsWelded());
			TestFalse(TEXT("Root returns kinematic"), Root->IsSimulatingPhysics());
			TestFalse(TEXT("Payload gravity restored"), Payload->IsGravityEnabled());
			TestEqual(TEXT("Custom collision response restored"), Root->GetCollisionResponseToChannel(ECC_Camera),
			          ECR_Ignore);
			TestEqual(TEXT("Repeat Install readonly"), F.Start(Host, Install, Root).Reason,
			          EDIVEActionReason::AlreadySeated);
		}
	}
	FDIVEInteractionValue V;
	V.Absolute = 230;
	V.AbsoluteMin = 220;
	V.AbsoluteMax = 240;
	V.bHasDomainRange = true;
	auto Text = DIVE::FormatInteractionValueReadout(FText::FromString(TEXT("Voltage")), V).ToString();
	TestTrue(TEXT("Readout includes current and endpoints"),
	         Text.Contains(TEXT("230")) && Text.Contains(TEXT("220")) && Text.Contains(TEXT("240")));
	TestFalse(TEXT("Readout never divides by span"), Text.Contains(TEXT("/ 20")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEPerPlayerSessionsTest, "DIVE.Session.PerLocalPlayerOwnership",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEPerPlayerSessionsTest::RunTest(const FString &)
{
	FClaimsFixture A, B;
	if (!TestNotNull(TEXT("Game world"), A.World))
		return false;
	auto *VisibleA = A.Part(TEXT("PlayerViewA"));
	auto *VisibleB = A.Part(TEXT("PlayerViewB"));
	VisibleA->SetHiddenInGame(false);
	VisibleB->SetHiddenInGame(false);
	auto *First = UDIVEMonitorSession::ForUniqueLocalPlayer(A.World);
	if (!TestNotNull(TEXT("First local session"), First))
		return false;
	auto *GI = A.World->GetGameInstance();
	FString Error;
	auto *Second = GI->CreateLocalPlayer(-1, Error, false);
	if (!TestNotNull(TEXT("Second real LocalPlayer"), Second))
		return false;
	auto *SecondController = A.World->SpawnActor<APlayerController>();
	SecondController->SetPlayer(Second);
	auto *Other = Second->GetSubsystem<UDIVEMonitorSession>();
	TestTrue(TEXT("Distinct session instances"), Other && Other != First);
	TestNull(TEXT("Legacy call cannot guess owner"), UDIVEMonitorSession::ForUniqueLocalPlayer(A.World));
	TestTrue(TEXT("First opens device A"),
	         A.Device->RequestInspection(First->GetSessionController(), FDIVESessionParams()));
	TestTrue(TEXT("Second opens device B"),
	         B.Device->RequestInspection(Other->GetSessionController(), FDIVESessionParams()));
	TestTrue(TEXT("Both sessions active"), First->IsSessionActive() && Other->IsSessionActive());
	TestTrue(TEXT("Different camera rigs"), First->GetActiveCameraRig() != Other->GetActiveCameraRig());
	TestTrue(TEXT("Second can inspect the same device independently"),
	         A.Device->RequestInspection(Other->GetSessionController(), FDIVESessionParams()));
	TestTrue(TEXT("First isolates A"),
	         First->ToggleIsolationForTarget(FDIVEFocusTarget::FromPrimitive(VisibleA, NAME_None)));
	TestTrue(TEXT("Second isolates B"),
	         Other->ToggleIsolationForTarget(FDIVEFocusTarget::FromPrimitive(VisibleB, NAME_None)));
	TestTrue(TEXT("Per-player hidden sets differ"),
	         First->GetSessionController()->HiddenPrimitiveComponents.Contains(VisibleB) &&
	             !First->GetSessionController()->HiddenPrimitiveComponents.Contains(VisibleA) &&
	             Other->GetSessionController()->HiddenPrimitiveComponents.Contains(VisibleA) &&
	             !Other->GetSessionController()->HiddenPrimitiveComponents.Contains(VisibleB));
	TestFalse(TEXT("Isolation never globally hides A"), VisibleA->bHiddenInGame);
	TestFalse(TEXT("Isolation never globally hides B"), VisibleB->bHiddenInGame);
	Other->ClearIsolation();
	TestTrue(TEXT("Second returns to B"),
	         B.Device->RequestInspection(Other->GetSessionController(), FDIVESessionParams()));
	First->EndSession();
	TestTrue(TEXT("Ending first leaves second untouched"), Other->IsSessionActive());
	B.Device->UnregisterDevice();
	TestFalse(TEXT("Unregister closes owning player"), Other->IsSessionActive());
	GI->RemoveLocalPlayer(Second);
	if (IsValid(SecondController))
		SecondController->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEThreadedCyclesTest, "DIVE.Controls.FractionalThreadedCycles",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEThreadedCyclesTest::RunTest(const FString &)
{
	for (auto Mode : {EDIVEPartDisposition::Release, EDIVEPartDisposition::Kinematic, EDIVEPartDisposition::Stash})
	{
		FClaimsFixture F;
		if (!F.World)
			return false;
		auto *Cover = F.Part(TEXT("ThreadCover"));
		auto *Payload = F.Part(TEXT("ThreadPayload"), Cover);
		auto *BoltA = F.Part(TEXT("ThreadBoltA"), Cover);
		auto *BoltB = F.Part(TEXT("ThreadBoltB"), Cover);
		for (auto *P : {Cover, Payload, BoltA, BoltB})
			P->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		BoltA->SetRelativeLocation(FVector(30, 0, 0));
		BoltB->SetRelativeLocation(FVector(-30, 0, 0));
		const auto RestA = BoltA->GetRelativeTransform(), RestB = BoltB->GetRelativeTransform();
		auto *Thread = NewObject<UDIVEThreadedDriveAction>(F.Device);
		Thread->TurnsToRelease = 0.375f;
		Thread->PitchCmPerTurn = 2.f;
		Thread->Disposition = Mode;
		auto *InstallBolt = NewObject<UDIVEInstallPartAction>(F.Device);
		auto &Bolts = F.Bind(TEXT("ThreadBolts"), BoltA, Thread);
		Bolts.Targets.MatchValues.Add(BoltB->GetFName());
		Bolts.Actions.Add(InstallBolt);
		auto *Demount = NewObject<UDIVEDemountPartAction>(F.Device);
		Demount->Disposition = Mode;
		auto *Condition = NewObject<UDIVEPartsUnblockedCondition>(Demount);
		Condition->Holders.MatchMode = EDIVETargetMatchMode::ComponentName;
		Condition->Holders.MatchValues = {BoltA->GetFName(), BoltB->GetFName()};
		Demount->Condition = Condition;
		auto *InstallCover = NewObject<UDIVEInstallPartAction>(F.Device);
		auto &Part = F.Bind(TEXT("ThreadCover"), Cover, Demount);
		Part.Actions.Add(InstallCover);
		if (!TestEqual(TEXT("Compile two bolts in one binding"), F.Device->RegisterDevice(), EDIVEActionReason::None))
			return false;
		auto *E = F.Device->GetActionExecutor();
		auto H = E->RegisterHost(F.Device);
		TStrongObjectPtr<UDIVETestProtocolSink> Events(NewObject<UDIVETestProtocolSink>());
		E->OnActionEvent.AddDynamic(Events.Get(), &UDIVETestProtocolSink::HandleEvent);
		for (int Cycle = 0; Cycle < 2; ++Cycle)
		{
			TestEqual(TEXT("Seated bolts block cover"), F.Start(H, Demount, Cover).Reason,
			          EDIVEActionReason::BlockedByHolders);
			for (auto *Bolt : {BoltA, BoltB})
			{
				const FVector Center = Bolt->GetComponentLocation();
				auto Started = F.Start(H, Thread, Bolt);
				TestEqual(TEXT("Thread begins"), Started.Status, EDIVEActionStatus::Active);
				FVector U, V;
				DIVE::BuildAxisPlaneBasis(FVector::UpVector, U, V);
				for (float Angle : {0.f, 90.f, 135.f})
				{
					FDIVEInteractionUpdate Frame;
					Frame.ViewLocation = Center + FVector(0, 0, 100);
					const float Rad = FMath::DegreesToRadians(Angle);
					const FVector Rim = Center + 10.f * (U * FMath::Cos(Rad) + V * FMath::Sin(Rad));
					Frame.PickRayDir = (Rim - Frame.ViewLocation).GetSafeNormal();
					E->UpdateAction(H, Started.Handle, Frame);
				}
				TestTrue(TEXT("Fractional turn releases bolt"),
				         F.Device->GetRuntimeState()->FindInstallation(Bolt)->bDemounted);
				TestEqual(TEXT("Thread self-completes exactly at release"),
				          E->GetActionResult(H, Started.Handle).Status, EDIVEActionStatus::Completed);
			}
			TestEqual(TEXT("Unblocked cover demounts"), F.Start(H, Demount, Cover).Status,
			          EDIVEActionStatus::Completed);
			TestEqual(TEXT("Bolt Install waits for held cover"), F.Start(H, InstallBolt, BoltA).Reason,
			          EDIVEActionReason::BlockedByHolders);
			TestEqual(TEXT("Cover Install"), F.Start(H, InstallCover, Cover).Status, EDIVEActionStatus::Completed);
			for (auto *Bolt : {BoltA, BoltB})
				TestEqual(TEXT("Bolt Install"), F.Start(H, InstallBolt, Bolt).Status, EDIVEActionStatus::Completed);
			TestTrue(TEXT("First bolt baseline preserved"), BoltA->GetRelativeTransform().Equals(RestA));
			TestTrue(TEXT("Second bolt baseline preserved"), BoltB->GetRelativeTransform().Equals(RestB));
			TestTrue(TEXT("Committed screw progress reset"),
			         FMath::IsNearlyZero(F.Device->GetRuntimeState()->GetDrivenRest().Find(BoltA)->CommittedTurns));
		}
		TestEqual(TEXT("Two bolts x two cycles: four starts"), Events->Count(EDIVEActionEventType::GestureStarted), 4);
		TestEqual(TEXT("Two bolts x two cycles: four ends"), Events->Count(EDIVEActionEventType::GestureEnded), 4);
		TestEqual(TEXT("Exactly begin/intermediate/release values"), Events->Count(EDIVEActionEventType::ValueChanged),
		          12);
		TestEqual(TEXT("Two complete discrete assembly cycles"), Events->Count(EDIVEActionEventType::InstantCommitted),
		          8);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEInputOwnershipTest, "DIVE.Session.InputLeaseAndPossession",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEInputOwnershipTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!F.World)
		return false;
	auto *GI = F.World->GetGameInstance();
	FString Error;
	auto *Local = GI->CreateLocalPlayer(-1, Error, false);
	if (!TestNotNull(TEXT("Native local input user"), Local))
		return false;
	auto *PC = F.World->SpawnActor<APlayerController>();
	PC->SetPlayer(Local);
	auto *Session = Local->GetSubsystem<UDIVEMonitorSession>();
	APawn *Previous = nullptr;
	auto *Pawn = F.World->SpawnActor<APawn>();
	PC->Possess(Pawn);
	auto *Player = NewObject<UDIVEPlayerComponent>(Pawn);
	Pawn->AddInstanceComponent(Player);
	Player->RegisterComponent();
	TStrongObjectPtr<UDIVETestInputBroker> Broker(NewObject<UDIVETestInputBroker>()),
	    Other(NewObject<UDIVETestInputBroker>());
	Broker->Controller = PC;
	Other->Controller = PC;
	Player->AcquireInputLease.BindDynamic(Broker.Get(), &UDIVETestInputBroker::Acquire);
	Player->ReleaseInputLease.BindDynamic(Broker.Get(), &UDIVETestInputBroker::Release);
	PC->bShowMouseCursor = true;
	TestTrue(TEXT("Session with host broker starts"),
	         Session->TryBeginSession(F.Actor, F.Device, FDIVESessionParams()));
	auto Token = Player->GetInputLeaseToken();
	TestTrue(TEXT("Explicit lease token issued"), Token.IsValid());
	TestEqual(TEXT("Acquire once"), Broker->Acquired, 1);
	Player->ReleaseInputLease.BindDynamic(Other.Get(), &UDIVETestInputBroker::Release);
	Session->EndSession();
	TestEqual(TEXT("Captured callback restores exact host policy"), Broker->Released, 1);
	TestEqual(TEXT("Changing configuration cannot replace old restore owner"), Other->Released, 0);
	TestFalse(TEXT("Callback UI flags are not overwritten by old snapshot"), PC->bShowMouseCursor);
	TestTrue(TEXT("Restart for revocation"), Session->TryBeginSession(F.Actor, F.Device, FDIVESessionParams()));
	PC->bShowMouseCursor = false;
	Player->RevokeInputLease(Player->GetInputLeaseToken());
	TestFalse(TEXT("Revocation closes monitor"), Session->IsSessionActive());
	TestFalse(TEXT("Old owner does not overwrite successor cursor"), PC->bShowMouseCursor);
	TestEqual(TEXT("Revoked lease never restores over successor"), Other->Released, 0);
	TestTrue(TEXT("Restart before possession loss"), Session->TryBeginSession(F.Actor, F.Device, FDIVESessionParams()));
	PC->UnPossess();
	Player->TickComponent(0.f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Local control loss closes captured old session"), Session->IsSessionActive());
	PC->Possess(Pawn);
	Player->TickComponent(0.f, LEVELTICK_All, nullptr);
	Broker->bAccept = false;
	TestFalse(TEXT("Denied host lease cancels session construction"),
	          Session->TryBeginSession(F.Actor, F.Device, FDIVESessionParams()));
	TestFalse(TEXT("Denied host has no active monitor"), Session->IsSessionActive());
	Broker->bAccept = true;
	Broker->DuringAcquire = [&] { Player->RevokeInputLease(Player->GetInputLeaseToken()); };
	TestFalse(TEXT("Revocation inside Acquire cancels start"),
	          Session->TryBeginSession(F.Actor, F.Device, FDIVESessionParams()));
	TestFalse(TEXT("Acquire callback cannot leave look input ignored"), PC->IsLookInputIgnored());
	TestFalse(TEXT("Acquire callback cannot leave move input ignored"), PC->IsMoveInputIgnored());
	Broker->DuringAcquire = nullptr;
	TestTrue(TEXT("Clean restart after callback revocation"),
	         Session->TryBeginSession(F.Actor, F.Device, FDIVESessionParams()));
	Session->EndSession();
	TestFalse(TEXT("Balanced look ignore counter after restart"), PC->IsLookInputIgnored());
	// A release callback may synchronously capture a new lease on the same presenter.
	auto *Presenter = CastChecked<UDIVEMonitorPresenter>(Player->GetDefaultSubobjectByName(TEXT("MonitorPresenter")));
	Player->ReleaseInputLease.BindDynamic(Broker.Get(), &UDIVETestInputBroker::Release);
	Presenter->CapturePreSessionInputState(PC);
	bool Recapture = true;
	Broker->DuringRelease = [&] {
		if (Recapture)
		{
			Recapture = false;
			Presenter->CapturePreSessionInputState(PC);
		}
	};
	const int32 BeforeRelease = Broker->Released;
	Presenter->RestorePreSessionInputState(PC);
	TestTrue(TEXT("Release callback keeps new lease token"), Player->GetInputLeaseToken().IsValid());
	Presenter->RestorePreSessionInputState(PC);
	TestEqual(TEXT("Old release cannot unbind successor callback"), Broker->Released, BeforeRelease + 2);
	Broker->DuringRelease = nullptr;
	PC->UnPossess();
	Pawn->Destroy();
	GI->RemoveLocalPlayer(Local);
	if (IsValid(PC))
		PC->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEMovingParentTest, "DIVE.Controls.MovingParentLocalFrame",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEMovingParentTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!F.World)
		return false;
	auto *Body = F.Part(TEXT("MovingBody"));
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetSimulatePhysics(true);
	auto *Knob = F.Part(TEXT("LocalKnob"), Body);
	auto *Action = NewObject<UDIVERotaryDriveAction>(F.Device);
	Action->bLimitAngle = true;
	Action->MinAngleDegrees = -90;
	Action->MaxAngleDegrees = 90;
	F.Bind(TEXT("LocalKnob"), Knob, Action);
	if (!TestEqual(TEXT("Register moving parent"), F.Device->RegisterDevice(), EDIVEActionReason::None))
		return false;
	const FVector Velocity(3, 4, 5);
	Body->SetPhysicsLinearVelocity(Velocity);
	const FVector Angular(0.2, 0.1, 0.3);
	Body->SetPhysicsAngularVelocityInRadians(Angular);
	auto *E = F.Device->GetActionExecutor();
	auto H = E->RegisterHost(F.Device);
	auto Started = F.Start(H, Action, Knob);
	TestEqual(TEXT("Kinematic child can move on simulating parent"), Started.Status, EDIVEActionStatus::Active);
	TestTrue(TEXT("Begin preserves parent linear velocity"), Body->GetPhysicsLinearVelocity().Equals(Velocity));
	TestTrue(TEXT("Begin preserves parent angular velocity"),
	         Body->GetPhysicsAngularVelocityInRadians().Equals(Angular));
	auto Frame = [&](float Angle) {
		FDIVEInteractionUpdate U;
		const FTransform T = Body->GetComponentTransform();
		FVector X, Y;
		DIVE::BuildAxisPlaneBasis(FVector::UpVector, X, Y);
		float R = FMath::DegreesToRadians(Angle);
		U.ViewLocation = T.TransformPosition(FVector(0, 0, 100));
		U.PickRayDir =
		    (T.TransformPosition(10 * (X * FMath::Cos(R) + Y * FMath::Sin(R))) - U.ViewLocation).GetSafeNormal();
		U.ViewRotation = T.GetRotation().Rotator();
		return U;
	};
	E->UpdateAction(H, Started.Handle, Frame(0));
	Body->SetWorldTransform(FTransform(FRotator(20, 70, 10), FVector(100, 70, 30)), false, nullptr,
	                        ETeleportType::TeleportPhysics);
	E->UpdateAction(H, Started.Handle, Frame(45));
	TestTrue(TEXT("World parent motion does not change local gesture"),
	         FMath::IsNearlyEqual(Knob->GetRelativeRotation().Yaw, 45.f, 0.05f));
	E->EndAction(H, Started.Handle, true);
	auto Again = F.Start(H, Action, Knob);
	TestEqual(TEXT("Repeat gesture starts"), Again.Status, EDIVEActionStatus::Active);
	TestTrue(TEXT("Committed range does not expand on regrab"),
	         FMath::IsNearlyEqual(Knob->GetRelativeRotation().Yaw, 45.f, 0.05f));
	E->EndAction(H, Again.Handle, false);
	TestTrue(TEXT("Cancel returns to gesture start"),
	         FMath::IsNearlyEqual(Knob->GetRelativeRotation().Yaw, 45.f, 0.05f));
	TestTrue(TEXT("Parent remains simulating"), Body->IsSimulatingPhysics());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEQueuedMonitorTest, "DIVE.Session.QueuedReopen",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEQueuedMonitorTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!F.World)
		return false;
	auto *S = UDIVEMonitorSession::ForUniqueLocalPlayer(F.World);
	if (!S)
		return false;
	TStrongObjectPtr<UDIVETestActionValueSink> Events(NewObject<UDIVETestActionValueSink>());
	F.Device->OnSessionLifecycle.AddDynamic(Events.Get(), &UDIVETestActionValueSink::HandleLifecycle);
	bool Reopen = true;
	Events->DuringLifecycle = [&](bool Active) {
		if (!Active && Reopen)
		{
			Reopen = false;
			const auto Result = S->RequestInspection(F.Actor, F.Device, FDIVESessionParams());
			TestEqual(TEXT("Callback start is queued"), Result.Status, EDIVEActionStatus::Queued);
			TestFalse(TEXT("Callback cannot overwrite ending session"), S->IsSessionActive());
		}
	};
	TestTrue(TEXT("Initial session starts"), S->TryBeginSession(F.Actor, F.Device, FDIVESessionParams()));
	S->EndSession();
	TestTrue(TEXT("Reopen applies after old cleanup"), S->IsSessionActive());
	TestEqual(TEXT("Reopen publishes second start"), Events->LifecycleStartedCount, 2);
	S->EndSession();
	TestFalse(TEXT("Final End closes reopened session"), S->IsSessionActive());
	TestEqual(TEXT("Exactly balanced lifecycle events"), Events->LifecycleStartedCount, Events->LifecycleEndedCount);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEInstallRollbackTest, "DIVE.Controls.InstallApplyRollback",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEInstallRollbackTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!F.World)
		return false;
	auto *Root = NewObject<UDIVETestInstallFaultSphere>(F.Actor, TEXT("FaultRoot"));
	Root->SetMobility(EComponentMobility::Movable);
	Root->BodyInstance.bAutoWeld = false;
	Root->SetupAttachment(F.Base);
	Root->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	F.Actor->AddInstanceComponent(Root);
	Root->RegisterComponent();
	auto *Payload = F.Part(TEXT("FaultPayload"), Root);
	Payload->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Payload->SetRelativeLocation(FVector(20, 0, 0));
	auto *Demount = NewObject<UDIVEDemountPartAction>(F.Device);
	Demount->Disposition = EDIVEPartDisposition::Release;
	auto *Install = NewObject<UDIVEInstallPartAction>(F.Device);
	auto &B = F.Bind(TEXT("FaultPart"), Root, Demount);
	B.Actions.Add(Install);
	TestEqual(TEXT("Register rollback fixture"), F.Device->RegisterDevice(), EDIVEActionReason::None);
	auto *E = F.Device->GetActionExecutor();
	auto H = E->RegisterHost(F.Device);
	TestEqual(TEXT("Release before fault"), F.Start(H, Demount, Root).Status, EDIVEActionStatus::Completed);
	Root->SetWorldLocation(FVector(100, 200, 300), false, nullptr, ETeleportType::TeleportPhysics);
	Root->SetPhysicsLinearVelocity(FVector(7, 8, 9));
	Root->SetPhysicsAngularVelocityInRadians(FVector(0.1, 0.2, 0.3));
	const auto Before = Root->GetComponentTransform();
	const auto PayloadBefore = Payload->GetComponentTransform();
	const auto V = Root->GetPhysicsLinearVelocity(), W = Root->GetPhysicsAngularVelocityInRadians();
	auto *State = F.Device->GetRuntimeState();
	const auto Revision = State->GetStateRevision();
	Root->SeatParent = F.Base;
	Root->Payload = Payload;
	Root->bFailNextSeat = true;
	AddExpectedMessagePlain(TEXT("will not allow"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains,
	                        1);
	const auto Failed = F.Start(H, Install, Root);
	TestEqual(TEXT("Mid-apply failure is terminal failure"), Failed.Status, EDIVEActionStatus::Failed);
	TestTrue(TEXT("Part remains Demounted"), State->FindInstallation(Root)->bDemounted);
	TestEqual(TEXT("Failure does not commit state revision"), State->GetStateRevision(), Revision);
	TestTrue(TEXT("Whole root pose rolled back"), Root->GetComponentTransform().Equals(Before));
	TestTrue(TEXT("Whole payload pose rolled back"), Payload->GetComponentTransform().Equals(PayloadBefore));
	TestTrue(TEXT("Assembly weld rolled back"), Root->GetBodyInstance() == Payload->GetBodyInstance());
	TestTrue(TEXT("Linear velocity rolled back"), Root->GetPhysicsLinearVelocity().Equals(V));
	TestTrue(TEXT("Angular velocity rolled back"), Root->GetPhysicsAngularVelocityInRadians().Equals(W));
	TestEqual(TEXT("Retry succeeds after rollback"), F.Start(H, Install, Root).Status, EDIVEActionStatus::Completed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVERootDriveOwnershipTest, "DIVE.Session.RootDriveOwnership",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVERootDriveOwnershipTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!F.World)
		return false;
	TStrongObjectPtr<UDIVEPlayerComponent> Player(NewObject<UDIVEPlayerComponent>());
	auto *First = NewObject<UDIVETestDriveProvider>(Player.Get());
	auto *Second = NewObject<UDIVETestDriveProvider>(Player.Get());
	Player->PhysicalDriveProvider = First;
	FDIVEPawnPhysicalDriveContext Context;
	Context.HitComponent = F.Part(TEXT("RootDriveTarget"));
	First->DuringCanBegin = [&] {
		TestEqual(TEXT("Root rejects recursive Begin"), Player->BeginPhysicalDrive(Context).Reason,
		          EDIVEActionReason::ReentrantCommand);
	};
	const auto Began = Player->BeginPhysicalDrive(Context);
	First->DuringCanBegin = nullptr;
	TestEqual(TEXT("Root starts explicit provider"), Began.Status, EDIVEActionStatus::Active);
	TestEqual(TEXT("Repeated Begin refuses overlap"), Player->BeginPhysicalDrive(Context).Reason,
	          EDIVEActionReason::Busy);
	Player->PhysicalDriveProvider = Second;
	TestEqual(TEXT("Changing configured provider cannot start overlapping drive"),
	          Player->BeginPhysicalDrive(Context).Reason, EDIVEActionReason::Busy);
	const auto Ended = Player->EndPhysicalDrive(false);
	TestTrue(TEXT("End retains original handle after rejected Begin and provider replacement"),
	         Ended.Handle.Matches(Began.Handle));
	TestEqual(TEXT("End reaches original provider"), Ended.Status, EDIVEActionStatus::Cancelled);
	TestEqual(TEXT("Original provider lease released"), First->PrepareDrive(Context).Reason, EDIVEActionReason::None);
	TestEqual(TEXT("Replacement can start after release"), Player->BeginPhysicalDrive(Context).Status,
	          EDIVEActionStatus::Active);
	Player->EndPhysicalDrive(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEDriveCallbackTest, "DIVE.Session.DriveCallbackOwnership",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEDriveCallbackTest::RunTest(const FString &)
{
	FClaimsFixture F;
	if (!F.World)
		return false;
	TStrongObjectPtr<UDIVETestDriveProvider> Provider(NewObject<UDIVETestDriveProvider>());
	FDIVEPawnPhysicalDriveContext Context;
	Context.HitComponent = F.Part(TEXT("DriveTarget"));
	Provider->DuringCanBegin = [&] {
		TestEqual(TEXT("CanBegin callback cannot recursively begin a second drive"),
		          Provider->BeginDrive(Context).Reason, EDIVEActionReason::ReentrantCommand);
	};
	auto Began = Provider->BeginDrive(Context);
	Provider->DuringCanBegin = nullptr;
	TestEqual(TEXT("Neutral provider begins"), Began.Status, EDIVEActionStatus::Active);
	auto Updated = Provider->UpdateDrive(Began.Handle, FDIVEInteractionUpdate());
	TestEqual(TEXT("Revoked update never reports Active"), Updated.Status, EDIVEActionStatus::Cancelled);
	TestEqual(TEXT("Revoked update reports lease loss"), Updated.Reason, EDIVEActionReason::LeaseLost);
	Began = Provider->BeginDrive(Context);
	Provider->DuringEnd = [&] {
		TestEqual(TEXT("Backend cleanup cannot begin overlapping drive"), Provider->BeginDrive(Context).Reason,
		          EDIVEActionReason::Busy);
	};
	TestEqual(TEXT("Old drive completes"), Provider->EndDrive(Began.Handle).Status, EDIVEActionStatus::Completed);
	Provider->DuringEnd = nullptr;
	auto Restart = Provider->BeginDrive(Context);
	TestEqual(TEXT("Drive can restart after cleanup"), Restart.Status, EDIVEActionStatus::Active);
	Provider->EndDrive(Restart.Handle);
	TStrongObjectPtr<UDIVETestDriveProvider> Successor(NewObject<UDIVETestDriveProvider>());
	Provider->OnDriveEnded.AddDynamic(Provider.Get(), &UDIVETestDriveProvider::HandleDriveEnded);
	Provider->DuringDriveEnded = [&] { Successor->ShutdownOnPawn(); };
	Restart = Provider->BeginDrive(Context);
	auto Transferred = Provider->TransferDrive(Restart.Handle, Successor.Get());
	TestEqual(TEXT("Transfer callback may close successor without reporting Active"), Transferred.Status,
	          EDIVEActionStatus::Cancelled);
	Provider->DuringDriveEnded = nullptr;
	Restart = Successor->BeginDrive(Context);
	TestEqual(TEXT("Successor restarts after callback cleanup"), Restart.Status, EDIVEActionStatus::Active);
	Successor->EndDrive(Restart.Handle);

	return true;
}
#endif
