#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "DIVEInspectableComponent.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVEActionExecutor.h"
#include "DIVECompiledDeviceTopology.h"
#include "DIVEAnchorComponent.h"
#include "DIVEPlayerComponent.h"
#include "DIVEMonitorPresenter.h"
#include "DIVEMonitorSession.h"
#include "DIVECameraRig.h"
#include "DIVEDisassembly.h"
#include "Actions/DIVEBuiltInActions.h"
#include "UI/DIVEOutlinerWidget.h"
#include "Components/ListView.h"
struct FDIVEOutlinerTestAccess
{
	static UListView *List(UDIVEOutlinerWidget *W)
	{
		return W->RowList;
	}
	static uint64 Builds(UDIVEOutlinerWidget *W)
	{
		return W ? W->FullModelBuilds : 0;
	}
	static uint64 Created(UDIVEOutlinerWidget *W)
	{
		return W ? W->CreatedEntryItems : 0;
	}
	static void Select(UDIVEOutlinerWidget *W, int32 Index)
	{
		W->SelectRow(Index, false);
	}
	static int32 Count(UDIVEOutlinerWidget *W)
	{
		return W->CachedRows.Num();
	}
};
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Serialization/JsonSerializer.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEWorkloadBenchmark, "DIVEBenchmark.Workloads",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEWorkloadBenchmark::RunTest(const FString &)
{
	FString Output;
	FParse::Value(FCommandLine::Get(), TEXT("DIVEBenchmarkOutput="), Output);
	if (!TestFalse(TEXT("Explicit benchmark output required"), Output.IsEmpty()))
		return false;
	UWorld *World = nullptr;
	for (const auto &C : GEngine->GetWorldContexts())
		if (C.World() && (C.WorldType == EWorldType::Game || C.WorldType == EWorldType::PIE))
		{
			World = C.World();
			break;
		}
	if (!TestNotNull(TEXT("Real Game/PIE benchmark world"), World))
		return false;
	auto *GI = World->GetGameInstance();
	FString Error;
	auto *Local = GI->CreateLocalPlayer(-1, Error, false);
	if (!Local)
		return false;
	auto *PC = World->SpawnActor<APlayerController>();
	PC->SetPlayer(Local);
	auto *Pawn = World->SpawnActor<APawn>();
	auto *PawnRoot = NewObject<USceneComponent>(Pawn);
	Pawn->AddInstanceComponent(PawnRoot);
	Pawn->SetRootComponent(PawnRoot);
	PawnRoot->RegisterComponent();
	Pawn->SetActorLocation(FVector(2000000, 2000000, 2000000));
	PC->Possess(Pawn);
	PC->SetViewTarget(Pawn);
	PC->PlayerCameraManager->UpdateCamera(0.f);
	auto *Player = NewObject<UDIVEPlayerComponent>(Pawn);
	Pawn->AddInstanceComponent(Player);
	Player->RegisterComponent();
	Player->TickComponent(0.f, LEVELTICK_All, nullptr);
	auto *Session = Local->GetSubsystem<UDIVEMonitorSession>();
	TArray<TSharedPtr<FJsonValue>> Workloads;
	for (int32 Count : {10, 100, 1000})
	{
		auto Work = MakeShared<FJsonObject>();
		Work->SetNumberField(TEXT("primitives"), Count);
		Work->SetNumberField(TEXT("structural_parts"), Count);
		Work->SetStringField(TEXT("action_class"), TEXT("ThreadedDrive"));
		Work->SetNumberField(TEXT("anchors"), Count / 10);
		Work->SetNumberField(TEXT("bindings"), Count / 10);
		Work->SetNumberField(TEXT("attachment_depth"), 2);
		Work->SetNumberField(TEXT("warmup"), 10);
		Work->SetNumberField(TEXT("samples"), 60);
		Work->SetNumberField(TEXT("active_tick_hz"), 60);
		Work->SetNumberField(TEXT("idle_tick_hz"), 1.0 / 0.15);
		auto *Actor = World->SpawnActor<AActor>();
		auto *Base = NewObject<USceneComponent>(Actor);
		Actor->AddInstanceComponent(Base);
		Actor->SetRootComponent(Base);
		Base->RegisterComponent();
		FVector View;
		FRotator Rotation;
		PC->GetPlayerViewPoint(View, Rotation);
		Actor->SetActorLocation(View + Rotation.Vector() * 300);
		auto *Device = NewObject<UDIVEInspectableComponent>(Actor);
		Actor->AddInstanceComponent(Device);
		Device->RegisterComponent();
		Device->UnregisterDevice();
		Device->Bindings.Reset();
		UPrimitiveComponent *Pick = nullptr;
		for (int32 Group = 0; Group < Count / 10; ++Group)
		{
			const FName Tag(*FString::Printf(TEXT("BenchGroup%d"), Group));
			auto *Anchor = NewObject<UDIVEAnchorComponent>(Actor);
			Anchor->PartId = Tag;
			Anchor->SetupAttachment(Base);
			Actor->AddInstanceComponent(Anchor);
			Anchor->RegisterComponent();
			FDIVEActionBinding Binding;
			Binding.BindingId = Tag;
			Binding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
			Binding.Targets.MatchValues = {Tag};
			Binding.PrimaryActionIndex = 0;
			Binding.Actions.Add(NewObject<UDIVEThreadedDriveAction>(Device));
			Device->Bindings.Add(Binding);
			for (int32 Index = 0; Index < 10; ++Index)
			{
				auto *Sphere = NewObject<USphereComponent>(Actor);
				Sphere->SetSphereRadius(1);
				Sphere->SetMobility(EComponentMobility::Movable);
				Sphere->BodyInstance.bAutoWeld = false;
				Sphere->SetupAttachment(Anchor);
				Sphere->SetRelativeLocation(
				    FVector(0, ((Group * 10 + Index) % 32) * 5, ((Group * 10 + Index) / 32) * 5));
				Sphere->ComponentTags.Add(Tag);
				Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
				Sphere->SetCollisionResponseToAllChannels(ECR_Ignore);
				Sphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
				Actor->AddInstanceComponent(Sphere);
				Sphere->RegisterComponent();
				if (!Pick)
					Pick = Sphere;
			}
		}
		TestEqual(TEXT("Benchmark snapshot registers"), Device->RegisterDevice(), EDIVEActionReason::None);
		auto Host = Device->GetActionExecutor()->RegisterHost(Device);
		auto Measure = [&](const TCHAR *Name, TFunctionRef<void()> Run, int32 MutationsPerSample = 0) {
			for (int32 I = 0; I < 10; ++I)
				Run();
			auto *MetricsPresenter =
			    Cast<UDIVEMonitorPresenter>(Player->GetDefaultSubobjectByName(TEXT("MonitorPresenter")));
			auto *MetricsOutliner = MetricsPresenter ? MetricsPresenter->OutlinerWidget.Get() : nullptr;
			const uint64 BeforeBuilds = FDIVEOutlinerTestAccess::Builds(MetricsOutliner);
			const uint64 BeforeCreated = FDIVEOutlinerTestAccess::Created(MetricsOutliner);
			FDIVECompiledDeviceTopology::ResetDiagnostics();
			TArray<double> Samples;
			for (int32 I = 0; I < 60; ++I)
			{
				const double Start = FPlatformTime::Seconds();
				Run();
				Samples.Add((FPlatformTime::Seconds() - Start) * 1000.0);
			}
			const auto Counters = FDIVECompiledDeviceTopology::GetDiagnostics();
			auto Data = MakeShared<FJsonObject>();
			TArray<TSharedPtr<FJsonValue>> Raw;
			for (double V : Samples)
				Raw.Add(MakeShared<FJsonValueNumber>(V));
			Data->SetArrayField(TEXT("raw_ms"), Raw);
			Samples.Sort();
			Data->SetNumberField(TEXT("p50_ms"), Samples[29]);
			Data->SetNumberField(TEXT("p95_ms"), Samples[56]);
			Data->SetNumberField(TEXT("model_builds"), FDIVEOutlinerTestAccess::Builds(MetricsOutliner) - BeforeBuilds);
			Data->SetNumberField(TEXT("created_entry_items"),
			                     FDIVEOutlinerTestAccess::Created(MetricsOutliner) - BeforeCreated);
			Data->SetNumberField(TEXT("compile_calls"), Counters.CompileCalls);
			Data->SetNumberField(TEXT("resolve_calls"), Counters.ResolveCalls);
			Data->SetNumberField(TEXT("uncached_query_scans"), Counters.UncachedQueryScans);
			Data->SetNumberField(TEXT("external_mutations_per_sample"), MutationsPerSample);
			if (FCString::Strncmp(Name, TEXT("local_"), 6) == 0)
			{
				TestEqual(TEXT("Local presentation does not rebuild the full model"),
				          FDIVEOutlinerTestAccess::Builds(MetricsOutliner) - BeforeBuilds, uint64(0));
				TestEqual(TEXT("Local presentation reuses all entry items"),
				          FDIVEOutlinerTestAccess::Created(MetricsOutliner) - BeforeCreated, uint64(0));
			}
			Work->SetObjectField(Name, Data);
		};
		Measure(TEXT("idle_feature_tick"), [&] { Player->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr); });
		const auto Target = FDIVEFocusTarget::FromPrimitive(Pick, Device->ResolveSemanticPartId(Pick));
		TArray<FDIVEContextMenuEntry> Menu;
		Measure(TEXT("menu_build"), [&] {
			Menu.Reset();
			Device->AppendConfiguredContextMenuEntries(Target, Menu, EDIVEActionPresentation::Session, Host);
		});
		TestTrue(TEXT("Measured menu contains a real action"), !Menu.IsEmpty());
		TArray<FDIVEOutlinerRow> Rows;
		Measure(TEXT("outliner_query_rebuild"), [&] {
			Rows.Reset();
			DIVEDisassembly::BuildOutlinerRows(Device, Actor, Rows);
		});
		TestTrue(TEXT("Measured outliner contains device rows"), Rows.Num() >= Count);
		TestTrue(TEXT("Benchmark monitor starts"), Device->RequestInspection(PC, FDIVESessionParams()));
		Session->GetActiveCameraRig()->SetActorLocation(View);
		Session->GetActiveCameraRig()->SetActorRotation(Rotation);
		PC->PlayerCameraManager->UpdateCamera(0.f);
		FVector2D Screen;
		PC->ProjectWorldLocationToScreen(Pick->GetComponentLocation(), Screen);
		PC->SetMouseLocation(FMath::RoundToInt(Screen.X), FMath::RoundToInt(Screen.Y));
		auto *Presenter =
		    CastChecked<UDIVEMonitorPresenter>(Player->GetDefaultSubobjectByName(TEXT("MonitorPresenter")));
		TestNotNull(TEXT("Real managed UMG outliner"), Presenter->OutlinerWidget.Get());
		if (Presenter->OutlinerWidget)
			Measure(TEXT("outliner_widget_rebuild"), [&] {
				Device->GetRuntimeState()->NotifyPresentationChanged();
				Presenter->OutlinerWidget->RefreshRows();
				Presenter->OutlinerWidget->FlushPendingRowsForTests();
			});
		if (auto *Outliner = Presenter->OutlinerWidget.Get())
		{
			int32 Selection = 1;
			Measure(TEXT("local_selection"), [&] {
				FDIVEOutlinerTestAccess::Select(Outliner, Selection);
				Selection = Selection == 1 ? 2 : 1;
			});
			Measure(
			    TEXT("local_presentation_update"),
			    [&] {
				    Device->GetRuntimeState()->NotifyPresentationChanged(Pick);
				    Outliner->RefreshRows();
				    Outliner->FlushPendingRowsForTests();
			    },
			    1);

			auto *List = FDIVEOutlinerTestAccess::List(Outliner);
			const int32 Total = FDIVEOutlinerTestAccess::Count(Outliner);
			AddInfo(FString::Printf(TEXT("Model=%d ListItems=%d Entries=%d"), Total, List->GetListItems().Num(),
			                        List->GetDisplayedEntryWidgets().Num()));
			TestTrue(TEXT("Outliner retains complete model"), Total >= Count);
			TestTrue(TEXT("Visible entries are actually realized"), List->GetDisplayedEntryWidgets().Num() > 0);
			if (Count >= 100)
				TestTrue(TEXT("Visible widgets are bounded by viewport"), List->GetDisplayedEntryWidgets().Num() < 50);
			List->ScrollIndexIntoView(Total - 1);
			Outliner->FlushPendingRowsForTests();
			bool bLast = false;
			for (auto *Entry : List->GetDisplayedEntryWidgets())
				if (auto *Row = Cast<UDIVEOutlinerRowWidget>(Entry))
				{
					TestTrue(TEXT("Pooled rows retain correct owner"), Row->OwnerWidget.Get() == Outliner);
					TestTrue(TEXT("Pooled row index valid"), Row->RowIndex >= 0 && Row->RowIndex < Total);
					bLast |= Row->RowIndex == Total - 1;
				}
			TestTrue(TEXT("Scroll realizes final model row"), bLast);
		}
		Measure(TEXT("active_feature_tick"), [&] { Player->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr); });
		Session->EndSession();
		Measure(
		    TEXT("external_invalidation_rebind"),
		    [&] {
			    Pick->AddLocalOffset(FVector(0, 0, 0.01));
			    Device->NotifyExternalChange();
			    Device->RebindDevice();
		    },
		    1);
		Workloads.Add(MakeShared<FJsonValueObject>(Work));
		Actor->Destroy();
	}
	PC->UnPossess();
	Pawn->Destroy();
	GI->RemoveLocalPlayer(Local);
	PC->Destroy();
	auto Result = MakeShared<FJsonObject>();
	Result->SetArrayField(TEXT("workloads"), Workloads);
	Result->SetStringField(TEXT("engine"), FEngineVersion::Current().ToString());
	Result->SetStringField(TEXT("cpu"), FPlatformMisc::GetCPUBrand());
	Result->SetStringField(TEXT("platform"), TEXT("Win64 Editor-Cmd -game, real offscreen viewport"));
	Result->SetStringField(
	    TEXT("scope"),
	    TEXT(
	        "Game-thread scoped CPU only; excludes render/GPU/frame scheduling; query and real UMG rebuild measured separately; row realization/prepass included, paint excluded; mutations only in explicit invalidation scope"));
	FString Json;
	FJsonSerializer::Serialize(Result, TJsonWriterFactory<>::Create(&Json));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Output), true);
	TestTrue(TEXT("Raw measurements saved"),
	         FFileHelper::SaveStringToFile(Json, *Output, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	return true;
}
#endif
