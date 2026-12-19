#include "Misc/AutomationTest.h"
#include "UnrealClient.h"
#include "UObject/StrongObjectPtr.h"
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

namespace
{
class FDIVELiveResizeCommand : public IAutomationLatentCommand
{
	FAutomationTestBase *Test;
	TUniquePtr<FPresentationFixture> Fixture;
	TStrongObjectPtr<UDIVEContextMenuWidget> Menu;
	TStrongObjectPtr<UDIVEValueReadoutWidget> Readout;
	FIntPoint OriginalSize;
	int32 Frames = 0;

  public:
	explicit FDIVELiveResizeCommand(FAutomationTestBase *InTest) : Test(InTest)
	{
	}
	~FDIVELiveResizeCommand()
	{
		if (Menu)
			Menu->RemoveFromParent();
		if (Readout)
			Readout->RemoveFromParent();
		if (GEngine->GameViewport && GEngine->GameViewport->GetGameViewport() && OriginalSize.X > 0)
			GEngine->GameViewport->GetGameViewport()->ResizeFrame(OriginalSize.X, OriginalSize.Y,
			                                                      EWindowMode::Windowed);
	}
	bool Update() override
	{
		auto *Viewport = GEngine->GameViewport.Get();
		if (!Viewport || !Viewport->GetGameViewport() || !Viewport->Viewport)
		{
			Test->AddError(TEXT("Live offscreen viewport required"));
			return true;
		}
		if (!Fixture)
		{
			OriginalSize = Viewport->Viewport->GetSizeXY();
			Fixture = MakeUnique<FPresentationFixture>();
			if (!Fixture->PC)
			{
				Test->AddError(TEXT("Local owner required"));
				return true;
			}
			Menu.Reset(CreateWidget<UDIVEContextMenuWidget>(Fixture->PC));
			TArray<FDIVEContextMenuEntry> Entries;
			for (int32 I = 0; I < 40; ++I)
			{
				auto &Entry = Entries.AddDefaulted_GetRef();
				Entry.DisplayName = FText::FromString(
				    TEXT("Очень длинное авторское название операции, которое должно помещаться в ограниченное меню"));
				Entry.bEnabled = false;
				Entry.Reason = EDIVEActionReason::Busy;
			}
			Menu->SetEntries(Entries);
			Menu->AddToPlayerScreen(100);
			Menu->SetScreenPosition(FVector2D(OriginalSize) - FVector2D(1, 1));
			Readout.Reset(CreateWidget<UDIVEValueReadoutWidget>(Fixture->PC));
			Readout->AddToPlayerScreen(101);
			Readout->SetWorldAnchor(Fixture->Part);
			Readout->SetReadout(FText::FromString(TEXT("Длинное название измеряемого значения с пояснением единиц")),
			                    FDIVEInteractionValue());
		}
		++Frames;
		Readout->TickAnchor();
		if (Frames == 8)
			Viewport->GetGameViewport()->ResizeFrame(640, 360, EWindowMode::Windowed);
		if (Frames == 16 || Frames == 24)
		{
			const auto Size = Viewport->Viewport->GetSizeXY();
			Test->TestEqual(TEXT("Actual viewport resized while menu stayed open"), Size,
			                Frames == 16 ? FIntPoint(640, 360) : OriginalSize);
			const auto Owner = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(Fixture->PC);
			auto CheckBounds = [&](const TCHAR *Name, UWidget *Widget) {
				if (!Test->TestNotNull(Name, Widget))
					return;
				const auto Geometry = Widget->GetCachedGeometry();
				const auto Extent = Geometry.GetLocalSize();
				const FVector2D Min = Owner.AbsoluteToLocal(Geometry.LocalToAbsolute(FVector2D::ZeroVector));
				const FVector2D Max = Owner.AbsoluteToLocal(Geometry.LocalToAbsolute(Extent));
				Test->AddInfo(FString::Printf(TEXT("%s: min=%s max=%s owner=%s"), Name, *Min.ToString(),
				                              *Max.ToString(), *Owner.GetLocalSize().ToString()));
				Test->TestTrue(Name, Extent.X > 0 && Extent.Y > 0 && Min.X >= -0.5f && Min.Y >= -0.5f &&
				                         Max.X <= Owner.GetLocalSize().X + 0.5f &&
				                         Max.Y <= Owner.GetLocalSize().Y + 0.5f);
			};
			CheckBounds(TEXT("Long scroll menu remains inside owning split viewport"),
			            Menu->GetWidgetFromName(TEXT("OuterFrame")));
			CheckBounds(TEXT("Outliner remains inside owning split viewport"),
			            Fixture->Presenter->OutlinerWidget->GetWidgetFromName(TEXT("OutlinerViewportBounds")));
			CheckBounds(TEXT("Whole wrapped readout remains inside owning split viewport"),
			            Readout->GetWidgetFromName(TEXT("ReadoutBounds")));
			if (Frames == 16)
				Viewport->GetGameViewport()->ResizeFrame(OriginalSize.X, OriginalSize.Y, EWindowMode::Windowed);
			else
				return true;
		}
		return false;
	}
};
} // namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVELiveResizeTest, "DIVEAcceptance.UI.LiveResize",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVELiveResizeTest::RunTest(const FString &)
{
	ADD_LATENT_AUTOMATION_COMMAND(FDIVELiveResizeCommand(this));
	return true;
}
#endif
