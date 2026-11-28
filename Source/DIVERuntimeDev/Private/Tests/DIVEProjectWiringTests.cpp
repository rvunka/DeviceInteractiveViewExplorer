#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "DIVEInspectableComponent.h"
#include "DIVEActionExecutor.h"
#include "DIVEPlayerComponent.h"
#include "DIVEMonitorSession.h"
#include "DIVECameraRig.h"
#include "Actions/DIVEBuiltInActions.h"
#include "Tests/DIVEActionValueSinkTestTypes.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "InputKeyEventArgs.h"
#include "Misc/Parse.h"
#include "UObject/StructOnScope.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEProjectWiringTest, "DIVEProject.MigratedPlayerWiring",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEProjectWiringTest::RunTest(const FString &)
{
	FString ClassPath;
	FParse::Value(FCommandLine::Get(), TEXT("DIVEAcceptancePawn="), ClassPath);
	if (!TestFalse(TEXT("Explicit project Pawn argument required"), ClassPath.IsEmpty()))
		return false;
	UWorld *World = nullptr;
	for (const auto &C : GEngine->GetWorldContexts())
		if (C.World() && (C.WorldType == EWorldType::Game || C.WorldType == EWorldType::PIE))
		{
			World = C.World();
			break;
		}
	if (!TestNotNull(TEXT("Real Game/PIE world required"), World))
		return false;
	auto *Class = LoadClass<APawn>(nullptr, *ClassPath);
	if (!TestNotNull(TEXT("Migrated project Pawn loads"), Class))
		return false;
	auto *GI = World->GetGameInstance();
	FString Error;
	auto *Local = GI->CreateLocalPlayer(-1, Error, false);
	if (!TestNotNull(TEXT("Independent native local player"), Local))
		return false;
	auto *PC = World->SpawnActor<APlayerController>();
	PC->SetPlayer(Local);
	PC->InitInputSystem();
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto *Pawn = World->SpawnActor<APawn>(Class, FTransform(FVector(1000000, 1000000, 1000000)), Spawn);
	if (!Pawn)
	{
		GI->RemoveLocalPlayer(Local);
		PC->Destroy();
		return false;
	}
	PC->Possess(Pawn);
	PC->SetViewTarget(Pawn);
	PC->PlayerCameraManager->UpdateCamera(0.f);
	auto *Player = Pawn->FindComponentByClass<UDIVEPlayerComponent>();
	bool Good = TestNotNull(TEXT("Actual Pawn owns DIVE feature root"), Player);
	if (Good)
	{
		Player->TickComponent(0.f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Explicit backend provider survives serialization"), IsValid(Player->PhysicalDriveProvider));
		TestTrue(TEXT("Actual Blueprint Acquire callback bound"), Player->AcquireInputLease.IsBound());
		TestTrue(TEXT("Actual Blueprint Release callback bound"), Player->ReleaseInputLease.IsBound());
		FString SetupError;
		TestEqual(TEXT("Explicit Rig and owner setup is valid"),
		          Player->PhysicalDriveProvider->ValidateSetup(Pawn, SetupError), EDIVEActionReason::None);
		TestNotNull(TEXT("Generated EnhancedInput component exists"), Pawn->InputComponent.Get());
		auto Key = [&](const FKey &K, EInputEvent Event) {
			const FInputKeyEventArgs Args(nullptr, FInputDeviceId::CreateFromInternalId(0), K, Event,
			                              Event == IE_Released ? 0.f : 1.f, false, FPlatformTime::Cycles64());
			PC->PlayerInput->InputKey(Args);
			// Exercise the controller-built stack, including project/legacy input components.
			PC->PlayerTick(1.f / 60.f);
		};
		auto *DeviceActor = World->SpawnActor<AActor>();
		auto *Base = NewObject<USceneComponent>(DeviceActor);
		DeviceActor->AddInstanceComponent(Base);
		DeviceActor->SetRootComponent(Base);
		Base->RegisterComponent();
		auto *Target = NewObject<USphereComponent>(DeviceActor, TEXT("ProjectButton"));
		Target->SetupAttachment(Base);
		Target->SetSphereRadius(20);
		Target->SetMobility(EComponentMobility::Movable);
		Target->BodyInstance.bAutoWeld = false;
		Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Target->SetCollisionResponseToAllChannels(ECR_Ignore);
		Target->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		DeviceActor->AddInstanceComponent(Target);
		Target->RegisterComponent();
		FVector Location;
		FRotator Rotation;
		PC->GetPlayerViewPoint(Location, Rotation);
		Target->SetWorldLocation(Location + Rotation.Vector() * 200);
		auto *Device = NewObject<UDIVEInspectableComponent>(DeviceActor);
		DeviceActor->AddInstanceComponent(Device);
		Device->RegisterComponent();
		Device->UnregisterDevice();
		Device->Bindings.Reset();
		auto *Press = NewObject<UDIVEMomentaryPressAction>(Device);
		FDIVEActionBinding B;
		B.BindingId = TEXT("ProjectInputButton");
		B.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
		B.Targets.MatchValues = {Target->GetFName()};
		B.PrimaryActionIndex = 0;
		B.Actions.Add(Press);
		Device->Bindings.Add(B);
		auto *Physical = NewObject<USphereComponent>(DeviceActor, TEXT("ProjectPhysicalPart"));
		Physical->SetupAttachment(Base);
		Physical->SetSphereRadius(20);
		Physical->SetMobility(EComponentMobility::Movable);
		Physical->BodyInstance.bAutoWeld = false;
		Physical->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Physical->SetCollisionObjectType(ECC_PhysicsBody);
		Physical->SetCollisionResponseToAllChannels(ECR_Block);
		DeviceActor->AddInstanceComponent(Physical);
		Physical->RegisterComponent();
		Physical->SetWorldLocation(Location + Rotation.Vector() * 200 + Rotation.RotateVector(FVector(0, 60, 0)));
		auto *Demount = NewObject<UDIVEDemountPartAction>(Device);
		Demount->Disposition = EDIVEPartDisposition::Release;
		auto *Install = NewObject<UDIVEInstallPartAction>(Device);
		FDIVEActionBinding PhysicalBinding;
		PhysicalBinding.BindingId = TEXT("ProjectPhysical");
		PhysicalBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
		PhysicalBinding.Targets.MatchValues = {Physical->GetFName()};
		PhysicalBinding.Root = PhysicalBinding.Targets;
		PhysicalBinding.Actions = {Demount, Install};
		Device->Bindings.Add(PhysicalBinding);
		TestEqual(TEXT("Procedural target registers"), Device->RegisterDevice(), EDIVEActionReason::None);
		TStrongObjectPtr<UDIVETestActionValueSink> Sink(NewObject<UDIVETestActionValueSink>());
		Device->OnActionValueChanged.AddDynamic(Sink.Get(), &UDIVETestActionValueSink::HandleValue);
		auto *Session = Local->GetSubsystem<UDIVEMonitorSession>();
		PC->bShowMouseCursor = false;
		Key(EKeys::F, IE_Pressed);
		Key(EKeys::F, IE_Released);
		TestTrue(TEXT("Enhanced Inspect action opens the owning monitor"), Session->IsSessionActive());
		if (Session->IsSessionActive())
		{
			TestTrue(TEXT("Host broker holds a real lease"), Player->GetInputLeaseToken().IsValid());
			Session->GetActiveCameraRig()->SetActorLocation(Location);
			Session->GetActiveCameraRig()->SetActorRotation(Rotation);
			PC->PlayerCameraManager->UpdateCamera(0.f);
			FVector2D Screen;
			PC->ProjectWorldLocationToScreen(Target->GetComponentLocation(), Screen);
			PC->SetMouseLocation(FMath::RoundToInt(Screen.X), FMath::RoundToInt(Screen.Y));
			Key(EKeys::LeftMouseButton, IE_Pressed);
			Key(EKeys::LeftMouseButton, IE_Released);
			TestEqual(TEXT("Enhanced primary delivers press and release once"), Sink->Normalized.Num(), 2);
			auto *Executor = Device->GetActionExecutor();
			const auto Host = Session->GetActionHost(Device);
			const auto PhysicalContext =
			    Device->MakeActionContext(FDIVEFocusTarget::FromPrimitive(Physical, NAME_None), Physical->GetFName(),
			                              Screen, FHitResult(), PhysicalBinding.BindingId);
			TestEqual(TEXT("Actual project drive fixture releases Part"),
			          Executor->Submit(Executor->PrepareInvocation(World, Host, Demount, PhysicalContext)).Status,
			          EDIVEActionStatus::Completed);
			Key(EKeys::Tab, IE_Pressed);
			Key(EKeys::Tab, IE_Released);
			TestEqual(TEXT("Enhanced mode switches to Physical"), Session->GetInteractionMode(),
			          EDIVESessionInteractionMode::Physical);
			PC->ProjectWorldLocationToScreen(Physical->GetComponentLocation(), Screen);
			PC->SetMouseLocation(FMath::RoundToInt(Screen.X), FMath::RoundToInt(Screen.Y));
			Key(EKeys::LeftMouseButton, IE_Pressed);
			TestTrue(TEXT("Actual project Rig performs physical grab"), Session->IsPawnPhysicalDriveActive());
			TestEqual(TEXT("Install is Busy while actual project Rig holds Part"),
			          Executor->PrepareInvocation(World, Host, Install, PhysicalContext).Availability.Reason,
			          EDIVEActionReason::Busy);
			Key(EKeys::LeftMouseButton, IE_Released);
			TestFalse(TEXT("Enhanced release closes actual drive"), Session->IsPawnPhysicalDriveActive());
			TestEqual(TEXT("Install succeeds after actual project Release"),
			          Executor->Submit(Executor->PrepareInvocation(World, Host, Install, PhysicalContext)).Status,
			          EDIVEActionStatus::Completed);
			Key(EKeys::BackSpace, IE_Pressed);
			Key(EKeys::BackSpace, IE_Released);
			TestFalse(TEXT("Enhanced Exit closes monitor"), Session->IsSessionActive());
			TestFalse(TEXT("Broker lease released"), Player->GetInputLeaseToken().IsValid());
			TestFalse(TEXT("Look input restored"), PC->IsLookInputIgnored());
			TestTrue(TEXT("Reopen before possession loss"), Device->RequestInspection(PC, FDIVESessionParams()));
			PC->UnPossess();
			Player->TickComponent(0.f, LEVELTICK_All, nullptr);
			TestFalse(TEXT("Possession loss closes session"), Session->IsSessionActive());
			TestFalse(TEXT("Possession cleanup restores captured old Controller"), PC->IsLookInputIgnored());
		}
		Session->EndSession();
		DeviceActor->Destroy();
	}
	PC->UnPossess();
	Pawn->Destroy();
	GI->RemoveLocalPlayer(Local);
	if (IsValid(PC))
		PC->Destroy();
	return true;
}
#endif
