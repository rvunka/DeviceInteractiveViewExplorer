#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Actions/DIVEBuiltInActions.h"
#include "DIVEActionExecutor.h"
#include "DIVEInspectableComponent.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVEPlayerComponent.h"
#include "DIVEMonitorPresenter.h"
#include "DIVEMonitorSession.h"
#include "UI/DIVEOutlinerWidget.h"
#include "UI/DIVEContextMenuWidget.h"
#include "UI/DIVESessionChromeWidget.h"
#include "UI/DIVEValueReadoutWidget.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/ListView.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "InputCoreTypes.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/GameViewportClient.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

namespace
{
struct FPresentationFixture
{
	UWorld *World = nullptr;
	ULocalPlayer *Local = nullptr;
	APlayerController *PC = nullptr;
	APawn *Pawn = nullptr;
	AActor *Actor = nullptr;
	USceneComponent *Base = nullptr;
	UDIVEInspectableComponent *Device = nullptr;
	UDIVEPlayerComponent *Player = nullptr;
	UDIVEMonitorSession *Session = nullptr;
	UDIVEMonitorPresenter *Presenter = nullptr;
	USphereComponent *Part = nullptr;
	float PreviousScale = 1.f;
	FPresentationFixture()
	{
		auto *Settings = GetMutableDefault<UUserInterfaceSettings>();
		PreviousScale = Settings->ApplicationScale;
		float Scale = PreviousScale;
		if (FParse::Value(FCommandLine::Get(), TEXT("DIVEAcceptanceScale="), Scale))
			Settings->ApplicationScale = Scale;
		for (const auto &C : GEngine->GetWorldContexts())
			if (C.World() && C.World()->IsGameWorld())
			{
				World = C.World();
				break;
			}
		if (!World || !World->GetGameInstance())
			return;
		FString Error;
		Local = World->GetGameInstance()->CreateLocalPlayer(-1, Error, false);
		if (!Local)
			return;
		PC = World->SpawnActor<APlayerController>();
		PC->SetPlayer(Local);
		Pawn = World->SpawnActor<APawn>();
		auto *Root = NewObject<USceneComponent>(Pawn);
		Pawn->AddInstanceComponent(Root);
		Pawn->SetRootComponent(Root);
		Root->RegisterComponent();
		PC->Possess(Pawn);
		PC->SetViewTarget(Pawn);
		PC->PlayerCameraManager->UpdateCamera(0.f);
		Player = NewObject<UDIVEPlayerComponent>(Pawn);
		Pawn->AddInstanceComponent(Player);
		Player->RegisterComponent();
		Player->TickComponent(0.f, LEVELTICK_All, nullptr);
		Presenter = CastChecked<UDIVEMonitorPresenter>(Player->GetDefaultSubobjectByName(TEXT("MonitorPresenter")));
		Actor = World->SpawnActor<AActor>();
		Base = NewObject<USceneComponent>(Actor);
		Actor->AddInstanceComponent(Base);
		Actor->SetRootComponent(Base);
		Base->RegisterComponent();
		Part = AddPart(TEXT("FirstPart"));
		Device = NewObject<UDIVEInspectableComponent>(Actor);
		Actor->AddInstanceComponent(Device);
		Device->RegisterComponent();
		Device->UnregisterDevice();
		Device->Bindings.Reset();
		FDIVEActionBinding Binding;
		Binding.BindingId = TEXT("PresentationParts");
		Binding.Targets.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
		Binding.PrimaryActionIndex = 0;
		Binding.Actions.Add(NewObject<UDIVEThreadedDriveAction>(Device));
		Binding.Actions.Add(NewObject<UDIVEInstallPartAction>(Device));
		Device->Bindings.Add(Binding);
		if (Device->RegisterDevice() != EDIVEActionReason::None)
			return;
		Session = Local->GetSubsystem<UDIVEMonitorSession>();
		Device->RequestInspection(PC, FDIVESessionParams());
	}
	USphereComponent *AddPart(FName Name)
	{
		auto *P = NewObject<USphereComponent>(Actor, Name);
		P->SetMobility(EComponentMobility::Movable);
		P->BodyInstance.bAutoWeld = false;
		P->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		P->SetupAttachment(Base);
		Actor->AddInstanceComponent(P);
		P->RegisterComponent();
		return P;
	}
	~FPresentationFixture()
	{
		GetMutableDefault<UUserInterfaceSettings>()->ApplicationScale = PreviousScale;
		auto *Settings = GetMutableDefault<UUserInterfaceSettings>();
		PreviousScale = Settings->ApplicationScale;
		float Scale = PreviousScale;
		if (FParse::Value(FCommandLine::Get(), TEXT("DIVEAcceptanceScale="), Scale))
			Settings->ApplicationScale = Scale;
		if (Session)
			Session->EndSession();
		if (Actor)
			Actor->Destroy();
		if (Pawn)
			Pawn->Destroy();
		if (Local)
			World->GetGameInstance()->RemoveLocalPlayer(Local);
		if (PC)
			PC->Destroy();
	}
};

void Layout(UUserWidget *Widget)
{
	auto Slate = Widget->TakeWidget();
	for (int32 I = 0; I < 3; ++I)
	{
		Widget->ForceLayoutPrepass();
		Slate->Tick(FGeometry::MakeRoot(FVector2D(1280, 720), FSlateLayoutTransform()), FPlatformTime::Seconds(),
		            1.f / 60.f);
	}
	Widget->ForceLayoutPrepass();
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEBaselineListTest, "DIVEBaseline.UI.TitleAndLiveRebind",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEBaselineListTest::RunTest(const FString &)
{
	FPresentationFixture F;
	if (!TestTrue(TEXT("Native session started"), F.Session && F.Session->IsSessionActive()))
		return false;
	auto *UI = F.Presenter->OutlinerWidget.Get();
	Layout(UI);
	UI->FlushPendingRowsForTests();
	auto *List = Cast<UListView>(UI->GetWidgetFromName(TEXT("OutlinerRows")));
	if (!TestNotNull(TEXT("List exists"), List))
		return false;
	UTextBlock *Label = nullptr;
	TArray<UWidget *> Children;
	UI->WidgetTree->GetAllWidgets(Children);
	for (auto *Child : Children)
		if (auto *Nested = Cast<UUserWidget>(Child))
			if (auto *Text = Cast<UTextBlock>(Nested->GetWidgetFromName(TEXT("TitleLabel"))))
				Label = Text;
	if (TestNotNull(TEXT("Native title exists"), Label))
		TestTrue(TEXT("Native localized title is readable"), Label->GetText().ToString().StartsWith(TEXT("Детали")));
	const int32 Before = List->GetListItems().Num();
	F.AddPart(TEXT("LiveAddedPart"));
	TestEqual(TEXT("Rebind accepted"), F.Device->RebindDevice(), EDIVEActionReason::None);
	UI->RefreshRows();
	UI->FlushPendingRowsForTests();
	TestEqual(TEXT("Open list reflects the successful rebind"), List->GetListItems().Num(), Before + 1);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEBaselineMenuTest, "DIVEBaseline.UI.OverflowAndReasons",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEBaselineMenuTest::RunTest(const FString &)
{
	FPresentationFixture F;
	if (!TestNotNull(TEXT("Real controller"), F.PC))
		return false;
	auto *Menu = CreateWidget<UDIVEContextMenuWidget>(F.PC);
	TArray<FDIVEContextMenuEntry> Entries;
	for (int32 I = 0; I < 40; ++I)
	{
		auto &E = Entries.AddDefaulted_GetRef();
		E.DisplayName = FText::FromString(TEXT("Action"));
		E.bEnabled = false;
		E.Reason = EDIVEActionReason::Busy;
	}
	Menu->SetEntries(Entries);
	Menu->AddToPlayerScreen();
	Layout(Menu);
	auto *Frame = Menu->GetWidgetFromName(TEXT("OuterFrame"));
	const FVector2D View =
	    UWidgetLayoutLibrary::GetViewportSize(F.PC) * F.Local->Size / UWidgetLayoutLibrary::GetViewportScale(F.PC);
	TestTrue(TEXT("Menu fits owning viewport"), Frame && Frame->GetDesiredSize().Y <= View.Y);
	TestNotNull(TEXT("Long menu can scroll"), Menu->GetWidgetFromName(TEXT("EntryScroll")));
	bool FoundReason = false;
	TArray<UWidget *> Widgets;
	Menu->WidgetTree->GetAllWidgets(Widgets);
	for (auto *W : Widgets)
		if (auto *Text = Cast<UTextBlock>(W))
			FoundReason |= Text->GetText().ToString().Contains(TEXT("Деталь занята"));
	TestTrue(TEXT("Disabled reason is visible"), FoundReason);
	Menu->RemoveFromParent();
	return true;
}
#endif
