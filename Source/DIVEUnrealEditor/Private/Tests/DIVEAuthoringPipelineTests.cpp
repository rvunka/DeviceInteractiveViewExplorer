#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "DIVEAuthoringAnalysis.h"
#include "DIVEDeviceScan.h"
#include "DIVEInspectableComponent.h"
#include "DIVEActionExecutor.h"
#include "DIVEDeviceRuntimeState.h"
#include "Actions/DIVEBuiltInActions.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/DataValidation.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEAuthoringPipelineTest, "DIVE.Authoring.SharedPipeline",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDIVEAuthoringPipelineTest::RunTest(const FString &)
{
	UWorld *World = nullptr;
	for (const auto &C : GEngine->GetWorldContexts())
		if (C.World() && (C.WorldType == EWorldType::Editor || C.WorldType == EWorldType::PIE))
		{
			World = C.World();
			break;
		}
	if (!TestNotNull(TEXT("Editor/PIE world"), World))
		return false;
	auto *Actor = World->SpawnActor<AActor>();
	auto *Base = NewObject<USceneComponent>(Actor);
	Actor->AddInstanceComponent(Base);
	Actor->SetRootComponent(Base);
	Base->RegisterComponent();
	auto *Target = NewObject<USphereComponent>(Actor, TEXT("PreviewControl"));
	Actor->AddInstanceComponent(Target);
	Target->SetupAttachment(Base);
	Target->SetMobility(EComponentMobility::Movable);
	Target->BodyInstance.bAutoWeld = false;
	Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Target->RegisterComponent();
	auto *Device = NewObject<UDIVEInspectableComponent>(Actor);
	Actor->AddInstanceComponent(Device);
	Device->RegisterComponent();
	Device->UnregisterDevice();
	Device->Bindings.Reset();
	auto *Action = NewObject<UDIVERotaryDriveAction>(Device);
	FDIVEActionBinding Binding;
	Binding.BindingId = TEXT("Control");
	Binding.PrimaryActionIndex = 0;
	Binding.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
	Binding.Targets.MatchValues = {Target->GetFName()};
	Binding.Actions.Add(Action);
	Device->Bindings.Add(Binding);
	const auto *State = Device->GetRuntimeState();
	const auto Epoch = State->GetDeviceEpoch();
	const auto Revision = State->GetTopologyRevision();
	const auto Transform = Target->GetComponentTransform();
	FDataValidationContext Context;
	auto Analysis = FDIVEAuthoringAnalysis::Analyze(Device, Context);
	TestTrue(TEXT("Authoring compiles its single immutable snapshot"), Analysis.bCompiled);
	TestEqual(TEXT("One compiled control row"), Analysis.Rows.Num(), 1);
	TestFalse(TEXT("Preview does not register device"), State->IsDeviceRegistered());
	TestEqual(TEXT("Preview preserves epoch"), State->GetDeviceEpoch(), Epoch);
	TestEqual(TEXT("Preview preserves revision"), State->GetTopologyRevision(), Revision);
	TestTrue(TEXT("Preview preserves scene transform"), Target->GetComponentTransform().Equals(Transform));
	FDataValidationContext ValidContext;
	TestEqual(TEXT("DataValidation agrees on valid profile"), Device->IsDataValid(ValidContext),
	          EDataValidationResult::Valid);
	Target->BodyInstance.bAutoWeld = true;
	FDataValidationContext InvalidContext;
	Analysis = FDIVEAuthoringAnalysis::Analyze(Device, InvalidContext);
	TestEqual(TEXT("Preview exposes shared profile reason"), Analysis.Rows[0].Reason,
	          EDIVEActionReason::UnsupportedProfile);
	FDataValidationContext DeviceContext;
	TestEqual(TEXT("DataValidation rejects same unsupported profile"), Device->IsDataValid(DeviceContext),
	          EDataValidationResult::Invalid);
	const auto Scan = DIVEDeviceScan::ScanActor(Actor);
	TestTrue(TEXT("Scan uses same typed reason/field diagnostics"),
	         Scan.ToLogString().Contains(TEXT("UnsupportedProfile")));
	Target->BodyInstance.bAutoWeld = false;
	TestEqual(TEXT("Register runtime baseline"), Device->RegisterDevice(), EDIVEActionReason::None);
	const auto Host = Device->GetActionExecutor()->RegisterHost(Device);
	FDataValidationContext RuntimeContext;
	Analysis = FDIVEAuthoringAnalysis::Analyze(Device, RuntimeContext, Host);
	TestTrue(TEXT("Runtime Preview uses real Prepare availability"), Analysis.Rows[0].Availability.bEnabled);
	TestTrue(TEXT("Runtime Preview resolves effective primary"), Analysis.Rows[0].bEffectivePrimary);
	Actor->Destroy();
	return true;
}

#include "Tests/AutomationEditorCommon.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Editor.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/PlatformTime.h"
#include "DIVEPlayerComponent.h"
#include "DIVEMonitorSession.h"
#include "DIVEMonitorPresenter.h"
#include "UI/DIVEOutlinerWidget.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "UObject/UnrealType.h"
namespace
{
// The parameterized engine automation helper is not exported by installed UE 5.9.
class FDIVEStartProjectPIECommand : public IAutomationLatentCommand
{
	FAutomationTestBase *Test;
	TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
	double StartedAt = 0;
	bool bRequested = false;

  public:
	explicit FDIVEStartProjectPIECommand(FAutomationTestBase *InTest) : Test(InTest)
	{
	}
	bool Update() override
	{
		if (!GEditor)
		{
			Test->AddError(TEXT("Editor required to start PIE"));
			return true;
		}
		if (!bRequested)
		{
			Settings.Reset(NewObject<ULevelEditorPlaySettings>());
			Settings->SetPlayNumberOfClients(1);
			Settings->bLaunchSeparateServer = false;
			FRequestPlaySessionParams Params;
			Params.EditorPlaySettings = Settings.Get();
			StartedAt = FPlatformTime::Seconds();
			bRequested = true;
			GEditor->RequestPlaySession(Params);
		}
		if (GEditor->PlayWorld && GEditor->PlayWorld->HasBegunPlay())
			return true;
		if (FPlatformTime::Seconds() - StartedAt >= 30.0)
		{
			Test->AddError(TEXT("PIE did not begin play within 30 seconds"));
			return true;
		}
		return false;
	}
};
} // namespace
DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FDIVECheckPIESession, FAutomationTestBase *, Test);
bool FDIVECheckPIESession::Update()
{
	UWorld *World = nullptr;
	for (const auto &C : GEngine->GetWorldContexts())
		if (C.WorldType == EWorldType::PIE)
		{
			World = C.World();
			break;
		}
	if (!Test->TestNotNull(TEXT("Actual PIE world started"), World))
		return true;
	auto *PC = World->GetFirstPlayerController();
	APawn *Pawn = PC ? PC->GetPawn() : nullptr;
	auto *Player = Pawn ? Pawn->FindComponentByClass<UDIVEPlayerComponent>() : nullptr;
	if (!Test->TestNotNull(TEXT("Project Pawn supplies DIVE root in PIE"), Player))
		return true;
	Player->TickComponent(0.f, LEVELTICK_All, nullptr);
	Test->TestTrue(TEXT("Project broker acquisition bound"), Player->AcquireInputLease.IsBound());
	auto *Actor = World->SpawnActor<AActor>();
	auto *Base = NewObject<USceneComponent>(Actor);
	Actor->AddInstanceComponent(Base);
	Actor->SetRootComponent(Base);
	Base->RegisterComponent();
	auto *Part = NewObject<USphereComponent>(Actor);
	Part->SetMobility(EComponentMobility::Movable);
	Part->BodyInstance.bAutoWeld = false;
	Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Part->SetupAttachment(Base);
	Actor->AddInstanceComponent(Part);
	Part->RegisterComponent();
	auto *Device = NewObject<UDIVEInspectableComponent>(Actor);
	Actor->AddInstanceComponent(Device);
	Device->RegisterComponent();
	Device->UnregisterDevice();
	Device->Bindings.Reset();
	FDIVEActionBinding Binding;
	Binding.BindingId = TEXT("PIEPart");
	Binding.Targets.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
	Binding.PrimaryActionIndex = 0;
	Binding.Actions.Add(NewObject<UDIVEThreadedDriveAction>(Device));
	Device->Bindings.Add(Binding);
	Test->TestEqual(TEXT("PIE device registered"), Device->RegisterDevice(), EDIVEActionReason::None);
	auto *Session = UDIVEMonitorSession::ForController(PC);
	if (Test->TestNotNull(TEXT("PIE LocalPlayer session"), Session))
	{
		Test->TestTrue(TEXT("PIE inspection starts"), Device->RequestInspection(PC, FDIVESessionParams()));
		auto *Property = FindFProperty<FObjectPropertyBase>(Player->GetClass(), TEXT("Presenter"));
		auto *Presenter = CastChecked<UDIVEMonitorPresenter>(Property->GetObjectPropertyValue_InContainer(Player));
		Test->AddInfo(FString::Printf(TEXT("PIE Player=%s Presenter=%s Outer=%s"), *Player->GetPathName(),
		                              *Presenter->GetPathName(), *GetPathNameSafe(Presenter->GetOuter())));
		Test->TestTrue(TEXT("PIE presenter belongs to this Player"), Presenter->GetOuter() == Player);
		Test->TestTrue(TEXT("PIE input lease acquired"), Player->GetInputLeaseToken().IsValid());
		if (Test->TestNotNull(TEXT("PIE outliner attached"), Presenter->OutlinerWidget.Get()))
		{
			Presenter->OutlinerWidget->RefreshRows();
			Presenter->OutlinerWidget->FlushPendingRowsForTests();
		}
		Session->EndSession();
		Test->TestFalse(TEXT("PIE session closed"), Session->IsSessionActive());
		Test->TestFalse(TEXT("PIE input lease released"), Player->GetInputLeaseToken().IsValid());
	}
	Actor->Destroy();
	return true;
}
DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FDIVECheckPIEStartup, FAutomationTestBase *, Test);
bool FDIVECheckPIEStartup::Update()
{
	Test->TestTrue(TEXT("Standalone Editor host started a real PIE world"),
	               GEditor && GEditor->PlayWorld && GEditor->PlayWorld->HasBegunPlay());
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEPIEStartupTest, "DIVE.Authoring.PIEStartup",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDIVEPIEStartupTest::RunTest(const FString &)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Engine/Maps/Entry")));
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDIVEStartProjectPIECommand>(this));
	ADD_LATENT_AUTOMATION_COMMAND(FDIVECheckPIEStartup(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEPIESessionTest, "DIVE.Authoring.ProjectPIESession",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDIVEPIESessionTest::RunTest(const FString &)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Engine/Maps/Entry")));
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDIVEStartProjectPIECommand>(this));
	ADD_LATENT_AUTOMATION_COMMAND(FDIVECheckPIESession(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand);
	return true;
}
#endif
