// Copyright (c) 2026. All Rights Reserved.
#if WITH_DEV_AUTOMATION_TESTS
#include "Actions/DIVEBuiltInActions.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVEDriveMapping.h"
#include "DIVEInspectableComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEDeviceInstallationTest, "DIVE.DeviceState.InstallationLifetime",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FDIVEDeviceInstallationTest::RunTest(const FString&)
{
	UWorld* World = nullptr;
	if (GEngine) for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
	}
	if (!TestNotNull(TEXT("Real game world required; no skip"), World)) return false;
	AActor* Host = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Device spawned"), Host)) return false;
	USceneComponent* Root = NewObject<USceneComponent>(Host);
	Root->SetMobility(EComponentMobility::Movable);
	Host->SetRootComponent(Root);
	Host->AddInstanceComponent(Root);
	Root->RegisterComponent();
	UDIVEInspectableComponent* Device = NewObject<UDIVEInspectableComponent>(Host);
	Host->AddInstanceComponent(Device);
	Device->RegisterComponent();
	Device->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	auto MakePart = [&](FName Name, FVector Location)
	{
		USphereComponent* Part = NewObject<USphereComponent>(Host, Name);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Part->BodyInstance.bAutoWeld = false;
		Part->SetupAttachment(Root);
		Part->SetRelativeLocation(Location);
		Host->AddInstanceComponent(Part);
		Part->RegisterComponent();
		return Part;
	};
	USphereComponent* A = MakePart(TEXT("BoltA"), FVector::ZeroVector);
	USphereComponent* B = MakePart(TEXT("BoltB"), FVector(50,0,0));
	A->ComponentTags.Add(TEXT("Bolt"));
	B->ComponentTags.Add(TEXT("Bolt"));
	const FTransform SeatA = A->GetRelativeTransform(), SeatB = B->GetRelativeTransform();
	UDIVEThreadedDriveAction* Threaded = NewObject<UDIVEThreadedDriveAction>(Device);
	Threaded->Axis = EDIVEDriveAxis::Z;
	Threaded->TurnsToRelease = 1.f;
	Threaded->PitchCmPerTurn = 0.5f;
	Threaded->Disposition = EDIVEPartDisposition::Kinematic;
	UDIVEInstallPartAction* Install = NewObject<UDIVEInstallPartAction>(Device);
	FDIVEActionBinding Binding;
	Binding.BindingId = TEXT("Bolts");
	Binding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	Binding.Targets.MatchValues.Add(TEXT("Bolt"));
	Binding.Actions = {Threaded, Install};
	Device->Bindings.Add(Binding);
	auto Frame = [](const FVector& Center, float Angle)
	{
		FVector U, V;
		DIVE::BuildAxisPlaneBasis(FVector::UpVector, U, V);
		const float Radians = FMath::DegreesToRadians(Angle);
		FDIVEInteractionUpdate Update;
		Update.ViewLocation = Center + 10 * (U * FMath::Cos(Radians) + V * FMath::Sin(Radians)) + FVector(0,0,100);
		Update.PickRayDir = -FVector::UpVector;
		Update.DeltaTime = 0.016f;
		return Update;
	};
	auto ContextFor = [&](UPrimitiveComponent* Part)
	{
		FDIVEActionContext Context;
		Context.DeviceHost = Host;
		Context.SourceComponent = Device;
		Context.Target = Part;
		Context.BindingId = TEXT("Bolts");
		const auto Initial = Frame(Part->GetComponentLocation(),0);
		Context.ViewLocation = Initial.ViewLocation;
		Context.PickRayDir = Initial.PickRayDir;
		Context.PickHit.bBlockingHit = true;
		Context.PickHit.ImpactPoint = Initial.ViewLocation - FVector(0,0,100);
		return Context;
	};
	auto Release = [&](UPrimitiveComponent* Part)
	{
		const FVector Center = Part->GetComponentLocation();
		TestTrue(TEXT("Threaded operation begins"), Device->ExecuteAction(Threaded, ContextFor(Part)));
		Device->UpdateActiveInteraction(Frame(Center,0.f));
		for (int Angle = 90; Angle <= 360; Angle += 90) Device->UpdateActiveInteraction(Frame(Center, float(Angle)));
		Device->EndActiveInteraction(true);
		TestNull(TEXT("Full turn releases the bolt"), Part->GetAttachParent());
	};
	Release(A);
	Release(B);
	if (!TestNotNull(TEXT("First record captured"), Device->GetRuntimeState()->FindInstallation(A))
		|| !TestNotNull(TEXT("Second record captured"), Device->GetRuntimeState()->FindInstallation(B)))
	{
		Host->Destroy();
		return false;
	}
	TestTrue(TEXT("First record survives releasing second bolt"), Device->GetRuntimeState()->FindInstallation(A)->bDemounted);
	TestTrue(TEXT("Install first bolt"), Device->ExecuteAction(Install, ContextFor(A)));
	TestEqual(TEXT("First bolt parent restored"), A->GetAttachParent(), Root);
	TestTrue(TEXT("Install restores seated pose, not release displacement"), A->GetRelativeTransform().Equals(SeatA,0.001f));
	TestNull(TEXT("Installing A leaves B released"), B->GetAttachParent());
	TestTrue(TEXT("Second installation record remains live"), Device->GetRuntimeState()->FindInstallation(B)->bDemounted);

	// Replace the action object: progress/rest must belong to the device, not that object.
	Threaded = NewObject<UDIVEThreadedDriveAction>(Device);
	Threaded->Axis = EDIVEDriveAxis::Z;
	Threaded->TurnsToRelease = 1.f;
	Threaded->PitchCmPerTurn = 0.f; // The unwrap path must also start at zero after Install.
	Threaded->Disposition = EDIVEPartDisposition::Kinematic;
	Device->Bindings.Last().Actions[0] = Threaded;
	TestEqual(TEXT("Rebind replacement action without losing part state"), Device->RebindDevice(),
	          EDIVEActionReason::None);
	TestTrue(TEXT("Replacement action begins after seated Install"), Device->ExecuteAction(Threaded, ContextFor(A)));
	TestEqual(TEXT("Device committed screw progress reset"), Device->GetRuntimeState()->GetDrivenRest().Find(A)->CommittedTurns, 0.f);
	UDIVEThreadedDriveAction* RuntimeThreaded = Device->GetActiveActionExecution()
		? Cast<UDIVEThreadedDriveAction>(Device->GetActiveActionExecution()->GetAction()) : nullptr;
	if (!TestNotNull(TEXT("Replacement execution exposes its runtime strategy"), RuntimeThreaded)) { Host->Destroy(); return false; }
	TestTrue(TEXT("Install reset screw progress including zero-pitch path"), FMath::IsNearlyZero(RuntimeThreaded->MakeInteractionValue().Absolute, KINDA_SMALL_NUMBER));
	TestEqual(TEXT("Replacement action does not release immediately"), A->GetAttachParent(), Root);
	Device->EndActiveInteraction(false);
	TestTrue(TEXT("Second bolt independently installs"), Device->ExecuteAction(Install, ContextFor(B)));
	TestTrue(TEXT("Second seated pose preserved"), B->GetRelativeTransform().Equals(SeatB,0.001f));

	USphereComponent* Held = MakePart(TEXT("HeldCover"), FVector(150,0,0));
	USphereComponent* Holder = MakePart(TEXT("Holder"), FVector(160,0,0));
	UDIVEDemountPartAction* Demount = NewObject<UDIVEDemountPartAction>(Device);
	Demount->Disposition = EDIVEPartDisposition::Kinematic;
	UDIVEPartsUnblockedCondition* Unblocked = NewObject<UDIVEPartsUnblockedCondition>(Demount);
	Unblocked->Holders.MatchMode = EDIVETargetMatchMode::ComponentName;
	Unblocked->Holders.MatchValues = {TEXT("Holder")};
	Demount->Condition = Unblocked;
	UDIVEInstallPartAction* HeldInstall = NewObject<UDIVEInstallPartAction>(Device);
	UDIVEInstallPartAction* HolderInstall = NewObject<UDIVEInstallPartAction>(Device);
	FDIVEActionBinding HeldBinding;
	HeldBinding.BindingId = TEXT("HeldCover");
	HeldBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
	HeldBinding.Targets.MatchValues = {TEXT("HeldCover")};
	HeldBinding.Actions = {Demount,HeldInstall};
	Device->Bindings.Add(HeldBinding);
	FDIVEActionBinding HolderBinding;
	HolderBinding.BindingId = TEXT("Holder");
	HolderBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
	HolderBinding.Targets.MatchValues = {TEXT("Holder")};
	HolderBinding.Actions = {HolderInstall};
	Device->Bindings.Add(HolderBinding);
	TestEqual(TEXT("Register added cover and holder"), Device->RebindDevice(), EDIVEActionReason::None);
	TArray<UPrimitiveComponent*> HolderAggregate = {Holder};
	FDIVEPartInstallation* HolderRecord = Device->GetRuntimeState()->CaptureInstallation(Holder, TEXT("Holder"), HolderAggregate);
	if (!TestNotNull(TEXT("Holder record captured"), HolderRecord)) { Host->Destroy(); return false; }
	HolderRecord->bDemounted = true;
	DIVEDisassembly::ApplyDisposition(HolderAggregate, EDIVEPartDisposition::Kinematic);
	FDIVEActionContext HeldContext = ContextFor(Held), HolderContext = ContextFor(Holder);
	HeldContext.BindingId = TEXT("HeldCover");
	HolderContext.BindingId = TEXT("Holder");
	TestTrue(TEXT("Held part can be demounted after its fastener"), Device->ExecuteAction(Demount,HeldContext));
	TestFalse(TEXT("Inverse Holders blocks early fastener Install"), HolderInstall->CanExecute(HolderContext));
	TestFalse(TEXT("Early fastener operation is refused"), Device->ExecuteAction(HolderInstall,HolderContext));
	TestTrue(TEXT("Install the secured part first"), Device->ExecuteAction(HeldInstall,HeldContext));
	TestTrue(TEXT("Fastener Install is enabled after its secured part"), Device->ExecuteAction(HolderInstall,HolderContext));

	// An invalid member parent must reject the whole installation before any mutation.
	USphereComponent* C = MakePart(TEXT("Cover"), FVector(100,0,0));
	USphereComponent* Payload = MakePart(TEXT("Payload"), FVector(110,0,0));
	USceneComponent* Mount = NewObject<USceneComponent>(Host);
	Host->AddInstanceComponent(Mount);
	Mount->SetupAttachment(Root);
	Mount->RegisterComponent();
	Payload->AttachToComponent(Mount, FAttachmentTransformRules::KeepWorldTransform);
	auto *CoverDemount = NewObject<UDIVEDemountPartAction>(Device);
	FDIVEActionBinding CoverBinding;
	CoverBinding.BindingId = TEXT("Cover");
	CoverBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
	CoverBinding.Targets.MatchValues = {TEXT("Cover"), TEXT("Payload")};
	CoverBinding.Root.MatchMode = EDIVETargetMatchMode::ComponentName;
	CoverBinding.Root.MatchValues = {TEXT("Cover")};
	CoverBinding.Actions = {CoverDemount};
	Device->Bindings.Add(CoverBinding);
	TestEqual(TEXT("Register added aggregate before detach"), Device->RebindDevice(), EDIVEActionReason::None);
	TArray<UPrimitiveComponent*> Aggregate = {C,Payload};
	FDIVEPartInstallation* Record = Device->GetRuntimeState()->CaptureInstallation(C, TEXT("Cover"), Aggregate);
	if (!TestNotNull(TEXT("Cover aggregate captured"), Record)) { Host->Destroy(); return false; }
	Record->bDemounted = true;
	DIVEDisassembly::ApplyDisposition(Aggregate, EDIVEPartDisposition::Kinematic, FVector(0,0,20));
	const FTransform BeforeC = C->GetComponentTransform(), BeforePayload = Payload->GetComponentTransform();
	Mount->DestroyComponent();
	TestFalse(TEXT("Missing parent rejects complete aggregate"), Device->GetRuntimeState()->InstallPart(C));
	TestTrue(TEXT("Failed Install leaves first member unchanged"), C->GetComponentTransform().Equals(BeforeC));
	TestTrue(TEXT("Failed Install leaves payload unchanged"), Payload->GetComponentTransform().Equals(BeforePayload));
	TestNull(TEXT("Failed Install does not partially attach first member"), C->GetAttachParent());
	TestTrue(TEXT("Failed Install retains demounted state"), Device->GetRuntimeState()->FindInstallation(C)->bDemounted);
	Host->Destroy();
	return true;
}
#endif
