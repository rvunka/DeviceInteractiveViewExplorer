#include "DIVEAcceptanceFixture.h"
#include "DIVEActionExecutor.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVEInspectableComponent.h"
#include "DIVEPlayerComponent.h"
#include "DIVEMonitorSession.h"
#include "DIVEMonitorPresenter.h"
#include "DIVEGRIPPhysicalDriveProvider.h"
#include "Actions/DIVEBuiltInActions.h"
#include "Components/SphereComponent.h"
#include "Components/SceneComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

bool DIVEAcceptanceBridgeSmoke(UWorld *, APlayerController *, APawn *, UDIVEPlayerComponent *, TSharedRef<FJsonObject>);

namespace
{
bool Smoke(float)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("DIVEAcceptanceSmoke")))
		return false;
	UWorld *World = nullptr;
	for (const auto &Context : GEngine->GetWorldContexts())
		if (Context.World() && Context.World()->IsGameWorld())
		{
			World = Context.World();
			break;
		}
	auto *PC = World ? World->GetFirstPlayerController() : nullptr;
	static int32 WaitFrames = 0;
	if (!PC && ++WaitFrames < 600)
		return true;
	auto Report = MakeShared<FJsonObject>();
	bool Passed = PC != nullptr;
	auto Check = [&](const TCHAR *Name, bool OK) {
		Report->SetBoolField(Name, OK);
		Passed &= OK;
	};
	UClass *DeviceBP =
	    LoadClass<ADIVEAcceptanceFixture>(nullptr, TEXT("/Game/DIVEAcceptance/BP_Device_V2.BP_Device_V2_C"));
	UClass *PressBP = LoadClass<UDIVEDeviceAction>(nullptr, TEXT("/Game/DIVEAcceptance/BP_Press_V2.BP_Press_V2_C"));
	Check(TEXT("cooked_device_blueprint"),
	      DeviceBP && DeviceBP->FindFunctionByName(TEXT("SubmitThroughBlueprint")) &&
	          DeviceBP->FindFunctionByName(TEXT("SubmitThroughBlueprint"))->Script.Num() > 0);
	Check(TEXT("cooked_action_hook"), PressBP && PressBP->FindFunctionByName(TEXT("BeginInteraction")) &&
	                                      PressBP->FindFunctionByName(TEXT("BeginInteraction"))->Script.Num() > 0);
	if (PC && DeviceBP && PressBP)
	{
		auto *Fixture = World->SpawnActor<ADIVEAcceptanceFixture>(DeviceBP);
		auto *Device = Fixture->Inspectable.Get();
		auto *Action = Device->FindActionInstance(TSubclassOf<UDIVEDeviceAction>(PressBP), TEXT("Press"));
		Check(TEXT("authored_bp_action_survived_cook"), Action != nullptr);
		if (Action)
		{
			auto *Executor = Device->GetActionExecutor();
			const auto Host = Executor->RegisterHost(Fixture);
			const auto Context =
			    Device->MakeActionContext(FDIVEFocusTarget::FromPrimitive(Fixture->Target, NAME_None), TEXT("Target"),
			                              FVector2D::ZeroVector, FHitResult(), TEXT("Press"));
			const auto Result =
			    Fixture->SubmitThroughBlueprint(Executor, Executor->PrepareInvocation(World, Host, Action, Context));
			Check(TEXT("typed_submit_from_bp"), Result.Status == EDIVEActionStatus::Active);
			Executor->EndAction(Host, Result.Handle, true);
			Check(TEXT("legacy_counters"), Fixture->Executed == 1 && Fixture->ValueEvents == 2);
			Check(TEXT("typed_counters"), Fixture->Started == 1 && Fixture->Ended == 1 && Fixture->TypedValues == 2);
			Executor->ReleaseHost(Host);
		}
		auto *Pawn = World->SpawnActor<APawn>();
		auto *Root = NewObject<USceneComponent>(Pawn);
		Pawn->AddInstanceComponent(Root);
		Pawn->SetRootComponent(Root);
		Root->RegisterComponent();
		PC->Possess(Pawn);
		auto *Player = NewObject<UDIVEPlayerComponent>(Pawn);
		Pawn->AddInstanceComponent(Player);
		Player->RegisterComponent();
		Player->TickComponent(0.f, LEVELTICK_All, nullptr);
		Check(TEXT("monitor_started"), Device->RequestInspection(PC, FDIVESessionParams()));
		auto *Presenter =
		    CastChecked<UDIVEMonitorPresenter>(Player->GetDefaultSubobjectByName(TEXT("MonitorPresenter")));
		Check(TEXT("cooked_outliner_asset_loaded"), Presenter->OutlinerWidget != nullptr);
		auto *Session = UDIVEMonitorSession::ForController(PC);
		Passed &= DIVEAcceptanceBridgeSmoke(World, PC, Pawn, Player, Report);
		if (Session)
			Session->EndSession();
		Check(TEXT("monitor_ended"), Session && !Session->IsSessionActive());
		// Exercise device-owned installation state twice in cooked runtime.
		auto *Assembly = World->SpawnActor<AActor>();
		auto *Base = NewObject<USceneComponent>(Assembly, TEXT("Base"));
		Assembly->SetRootComponent(Base);
		Assembly->AddInstanceComponent(Base);
		Base->RegisterComponent();
		auto *Cover = NewObject<USphereComponent>(Assembly, TEXT("Cover"));
		Assembly->AddInstanceComponent(Cover);
		Cover->SetHiddenInGame(false);
		Cover->BodyInstance.bAutoWeld = false;
		Cover->SetupAttachment(Base);
		Cover->SetRelativeLocation(FVector(12, 23, 34));
		Cover->RegisterComponent();
		auto *InstallDevice = NewObject<UDIVEInspectableComponent>(Assembly);
		Assembly->AddInstanceComponent(InstallDevice);
		InstallDevice->RegisterComponent();
		InstallDevice->UnregisterDevice();
		auto *Demount = NewObject<UDIVEDemountPartAction>(InstallDevice);
		Demount->Disposition = EDIVEPartDisposition::Stash;
		auto *Install = NewObject<UDIVEInstallPartAction>(InstallDevice);
		FDIVEActionBinding Binding;
		Binding.BindingId = TEXT("Cover");
		Binding.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
		Binding.Targets.MatchValues.Add(Cover->GetFName());
		Binding.Actions = {Demount, Install};
		InstallDevice->Bindings = {Binding};
		Check(TEXT("installation_device_registered"), InstallDevice->RegisterDevice() == EDIVEActionReason::None);
		FDIVEActionContext Context;
		Context.SourceComponent = InstallDevice;
		Context.DeviceHost = Assembly;
		Context.Target = Cover;
		Context.BindingId = TEXT("Cover");
		auto *InstallExecutor = InstallDevice->GetActionExecutor();
		const auto InstallHost = InstallExecutor->RegisterHost(Assembly);
		auto ExecuteInstallAction = [&](UDIVEDeviceAction *Action, const FString &Key) {
			const auto Result =
			    InstallExecutor->Submit(InstallExecutor->PrepareInvocation(World, InstallHost, Action, Context));
			Report->SetStringField(Key + TEXT("_reason"),
			                       StaticEnum<EDIVEActionReason>()->GetNameStringByValue(int64(Result.Reason)));
			Report->SetStringField(Key + TEXT("_status"),
			                       StaticEnum<EDIVEActionStatus>()->GetNameStringByValue(int64(Result.Status)));
			Report->SetStringField(Key + TEXT("_location"), Cover->GetRelativeLocation().ToString());
			Report->SetBoolField(Key + TEXT("_visible"), !Cover->bHiddenInGame);
			Report->SetBoolField(Key + TEXT("_parent"), Cover->GetAttachParent() == Base);
			return Result.Status == EDIVEActionStatus::Completed;
		};
		for (int32 Cycle = 0; Cycle < 2; ++Cycle)
		{
			Check(*FString::Printf(TEXT("demount_%d"), Cycle),
			      ExecuteInstallAction(Demount, FString::Printf(TEXT("demount_%d"), Cycle)) && Cover->bHiddenInGame);
			Check(*FString::Printf(TEXT("install_%d"), Cycle),
			      ExecuteInstallAction(Install, FString::Printf(TEXT("install_%d"), Cycle)) && !Cover->bHiddenInGame &&
			          Cover->GetAttachParent() == Base &&
			          Cover->GetRelativeLocation().Equals(FVector(12, 23, 34), 0.01));
		}
		InstallExecutor->ReleaseHost(InstallHost);
		Assembly->Destroy();
		Fixture->Destroy();
		Pawn->Destroy();
	}
	Report->SetBoolField(TEXT("passed"), Passed);
	FString Output, Json;
	FParse::Value(FCommandLine::Get(), TEXT("DIVEAcceptanceOutput="), Output);
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json));
	Passed &= !Output.IsEmpty() &&
	          FFileHelper::SaveStringToFile(Json, *Output, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FPlatformMisc::RequestExitWithStatus(true, Passed ? 0 : 1);
	return false;
}
struct FRegisterSmoke
{
	FRegisterSmoke()
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Smoke));
	}
} RegisterSmoke;
} // namespace
