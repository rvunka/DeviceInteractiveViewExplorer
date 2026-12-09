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
static bool RunProjectWiring(FAutomationTestBase &Test)
{
	FString ClassPath;
	FParse::Value(FCommandLine::Get(), TEXT("DIVEAcceptancePawn="), ClassPath);
	if (!Test.TestFalse(TEXT("Explicit project Pawn argument required"), ClassPath.IsEmpty()))
		return false;
	UWorld *World = nullptr;
	for (const auto &C : GEngine->GetWorldContexts())
		if (C.World() && (C.WorldType == EWorldType::Game || C.WorldType == EWorldType::PIE))
		{
			World = C.World();
			break;
		}
	if (!Test.TestNotNull(TEXT("Real Game/PIE world required"), World))
		return false;
	auto *Class = LoadClass<APawn>(nullptr, *ClassPath);
	if (!Test.TestNotNull(TEXT("Migrated project Pawn loads"), Class))
		return false;
	auto *GI = World->GetGameInstance();
	FString Error;
	auto *Local = GI->CreateLocalPlayer(-1, Error, false);
	if (!Test.TestNotNull(TEXT("Independent native local player"), Local))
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
	bool Good = Test.TestNotNull(TEXT("Actual Pawn owns DIVE feature root"), Player);
	if (Good)
	{
		Player->TickComponent(0.f, LEVELTICK_All, nullptr);
		Test.TestTrue(TEXT("Explicit backend provider survives serialization"), IsValid(Player->PhysicalDriveProvider));
		Test.TestTrue(TEXT("Actual Blueprint Acquire callback bound"), Player->AcquireInputLease.IsBound());
		Test.TestTrue(TEXT("Actual Blueprint Release callback bound"), Player->ReleaseInputLease.IsBound());
		FString SetupError;
		Test.TestEqual(TEXT("Explicit Rig and owner setup is valid"),
		               Player->PhysicalDriveProvider->ValidateSetup(Pawn, SetupError), EDIVEActionReason::None);
		Test.TestNotNull(TEXT("Generated EnhancedInput component exists"), Pawn->InputComponent.Get());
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
		Test.TestEqual(TEXT("Procedural target registers"), Device->RegisterDevice(), EDIVEActionReason::None);
		TStrongObjectPtr<UDIVETestActionValueSink> Sink(NewObject<UDIVETestActionValueSink>());
		Device->OnActionValueChanged.AddDynamic(Sink.Get(), &UDIVETestActionValueSink::HandleValue);
		auto *Session = Local->GetSubsystem<UDIVEMonitorSession>();
		PC->bShowMouseCursor = false;
		Key(EKeys::F, IE_Pressed);
		Key(EKeys::F, IE_Released);
		Test.TestTrue(TEXT("Enhanced Inspect action opens the owning monitor"), Session->IsSessionActive());
		if (Session->IsSessionActive())
		{
			Test.TestTrue(TEXT("Host broker holds a real lease"), Player->GetInputLeaseToken().IsValid());
			Session->GetActiveCameraRig()->SetActorLocation(Location);
			Session->GetActiveCameraRig()->SetActorRotation(Rotation);
			PC->PlayerCameraManager->UpdateCamera(0.f);
			FVector2D Screen;
			PC->ProjectWorldLocationToScreen(Target->GetComponentLocation(), Screen);
			PC->SetMouseLocation(FMath::RoundToInt(Screen.X), FMath::RoundToInt(Screen.Y));
			Key(EKeys::LeftMouseButton, IE_Pressed);
			Key(EKeys::LeftMouseButton, IE_Released);
			Test.TestEqual(TEXT("Enhanced primary delivers press and release once"), Sink->Normalized.Num(), 2);
			auto *Executor = Device->GetActionExecutor();
			const auto Host = Session->GetActionHost(Device);
			const auto PhysicalContext =
			    Device->MakeActionContext(FDIVEFocusTarget::FromPrimitive(Physical, NAME_None), Physical->GetFName(),
			                              Screen, FHitResult(), PhysicalBinding.BindingId);
			Test.TestEqual(TEXT("Actual project drive fixture releases Part"),
			               Executor->Submit(Executor->PrepareInvocation(World, Host, Demount, PhysicalContext)).Status,
			               EDIVEActionStatus::Completed);
			Key(EKeys::Tab, IE_Pressed);
			Key(EKeys::Tab, IE_Released);
			Test.TestEqual(TEXT("Enhanced mode switches to Physical"), Session->GetInteractionMode(),
			               EDIVESessionInteractionMode::Physical);
			PC->ProjectWorldLocationToScreen(Physical->GetComponentLocation(), Screen);
			PC->SetMouseLocation(FMath::RoundToInt(Screen.X), FMath::RoundToInt(Screen.Y));
			Key(EKeys::LeftMouseButton, IE_Pressed);
			Test.TestTrue(TEXT("Actual project Rig performs physical grab"), Session->IsPawnPhysicalDriveActive());
			Test.TestEqual(TEXT("Install is Busy while actual project Rig holds Part"),
			               Executor->PrepareInvocation(World, Host, Install, PhysicalContext).Availability.Reason,
			               EDIVEActionReason::Busy);
			Key(EKeys::LeftMouseButton, IE_Released);
			Test.TestFalse(TEXT("Enhanced release closes actual drive"), Session->IsPawnPhysicalDriveActive());
			Test.TestEqual(TEXT("Install succeeds after actual project Release"),
			               Executor->Submit(Executor->PrepareInvocation(World, Host, Install, PhysicalContext)).Status,
			               EDIVEActionStatus::Completed);
			Key(EKeys::BackSpace, IE_Pressed);
			Key(EKeys::BackSpace, IE_Released);
			Test.TestFalse(TEXT("Enhanced Exit closes monitor"), Session->IsSessionActive());
			Test.TestFalse(TEXT("Broker lease released"), Player->GetInputLeaseToken().IsValid());
			Test.TestFalse(TEXT("Look input restored"), PC->IsLookInputIgnored());
			Test.TestTrue(TEXT("Reopen before possession loss"), Device->RequestInspection(PC, FDIVESessionParams()));
			PC->UnPossess();
			Player->TickComponent(0.f, LEVELTICK_All, nullptr);
			Test.TestFalse(TEXT("Possession loss closes session"), Session->IsSessionActive());
			Test.TestFalse(TEXT("Possession cleanup restores captured old Controller"), PC->IsLookInputIgnored());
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEProjectWiringTest, "DIVEProject.MigratedPlayerWiring",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEProjectWiringTest::RunTest(const FString &)
{
	return RunProjectWiring(*this);
}

#if WITH_EDITOR
#include "Editor.h"
#include "Tests/AutomationEditorCommon.h"
#include "EngineUtils.h"
namespace
{
class FDIVEProjectPIECommand : public IAutomationLatentCommand
{
	FAutomationTestBase *Test;
	int32 Frames = 0;

  public:
	explicit FDIVEProjectPIECommand(FAutomationTestBase *InTest) : Test(InTest)
	{
	}
	bool Update() override
	{
		if (!GEditor->PlayWorld || !GEditor->PlayWorld->HasBegunPlay())
		{
			if (++Frames < 600)
				return false;
			Test->AddError(TEXT("Actual PIE world did not start"));
			return true;
		}
		bool Found = false;
		for (TActorIterator<APawn> It(GEditor->PlayWorld); It; ++It)
			if (It->GetName().Contains(TEXT("DIVEAcceptancePlacedPawn")))
			{
				Found = true;
				auto *Player = It->FindComponentByClass<UDIVEPlayerComponent>();
				auto *Provider = Player ? Player->PhysicalDriveProvider.Get() : nullptr;
				Test->TestTrue(TEXT("PIE duplication keeps provider owned by duplicated feature"),
				               Provider && Provider->IsIn(*It));
			}
		Test->TestTrue(TEXT("Editor-placed project Pawn survives PIE duplication"), Found);
		RunProjectWiring(*Test);
		return true;
	}
};
} // namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEProjectEditorPIETest, "DIVEProject.EditorPIE",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDIVEProjectEditorPIETest::RunTest(const FString &)
{
	FString PawnPath;
	FParse::Value(FCommandLine::Get(), TEXT("DIVEAcceptancePawn="), PawnPath);
	auto *Class = LoadClass<APawn>(nullptr, *PawnPath);
	if (!TestNotNull(TEXT("Explicit project Pawn loads before PIE"), Class))
		return false;
	auto *World = FAutomationEditorCommonUtils::CreateNewMap();
	FActorSpawnParameters Params;
	Params.Name = TEXT("DIVEAcceptancePlacedPawn");
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	TestNotNull(TEXT("Project Pawn placed in transient Editor map"),
	            World->SpawnActor<APawn>(Class, FTransform::Identity, Params));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FDIVEProjectPIECommand(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
#endif
