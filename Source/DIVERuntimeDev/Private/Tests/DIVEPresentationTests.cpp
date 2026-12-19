#include "Misc/AutomationTest.h"
#include "Tests/DIVEActionValueSinkTestTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Layout/WidgetPath.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/GarbageCollection.h"
#include "Engine/Font.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Actions/DIVEBuiltInActions.h"
#include "DIVEActionExecutor.h"
#include "DIVECameraRig.h"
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
#include "Components/Button.h"
#include "DIVEControlProfile.h"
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
#include "Widgets/Text/STextBlock.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/GameViewportClient.h"
#include "Misc/Parse.h"
#include "Misc/CoreDelegates.h"
#include "Misc/ScopeExit.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Slate/WidgetRenderer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TextureResource.h"
#include "RenderingThread.h"
#include "ImageUtils.h"
#include "Widgets/SOverlay.h"

struct FDIVEPresentationTestAccess
{
	static void Place(UDIVEValueReadoutWidget *W, FVector2D Point)
	{
		W->SetChipSlatePosition(Point);
	}
	static FVector2D Position(UDIVEValueReadoutWidget *W)
	{
		return W->ChipSlot->GetPosition();
	}
	static FVector2D Size(UDIVEValueReadoutWidget *W)
	{
		return W->ChipBounds->GetDesiredSize();
	}
};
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
		Slate->Tick(UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(Widget->GetOwningPlayer()),
		            FPlatformTime::Seconds(), 1.f / 60.f);
	}
	Widget->ForceLayoutPrepass();
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEOutlinerPresentationTest, "DIVE.UI.OutlinerLiveRevisionAndNavigation",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEOutlinerPresentationTest::RunTest(const FString &)
{
	FPresentationFixture F;
	if (!TestNotNull(TEXT("Real monitor presenter"), F.Presenter) ||
	    !TestTrue(TEXT("Session started"), F.Session && F.Session->IsSessionActive()))
		return false;
	auto *UI = F.Presenter->OutlinerWidget.Get();
	if (!TestNotNull(TEXT("Managed outliner"), UI))
		return false;
	Layout(UI);
	UI->FlushPendingRowsForTests();
	auto *List = CastChecked<UListView>(UI->GetWidgetFromName(TEXT("OutlinerRows")));
	const int32 Before = List->GetListItems().Num();
	const auto OriginalItems = List->GetListItems();
	UTextBlock *Label = nullptr;
	TArray<UWidget *> Children;
	UI->WidgetTree->GetAllWidgets(Children);
	for (auto *Child : Children)
		if (auto *Nested = Cast<UUserWidget>(Child))
			if (auto *Text = Cast<UTextBlock>(Nested->GetWidgetFromName(TEXT("TitleLabel"))))
				Label = Text;
	if (TestNotNull(TEXT("Native title label exists"), Label))
		TestTrue(TEXT("Native localized title is readable"), Label->GetText().ToString().StartsWith(TEXT("Детали")));
	auto *Added = F.AddPart(TEXT("AddedAfterOpen"));
	TestEqual(TEXT("Live rebind accepted"), F.Device->RebindDevice(), EDIVEActionReason::None);
	UI->RefreshRows();
	UI->FlushPendingRowsForTests();
	TestEqual(TEXT("Open outliner sees topology publication"), List->GetListItems().Num(), Before + 1);
	TestTrue(TEXT("Existing row model identities survive rebind"), List->GetListItems().Contains(OriginalItems.Last()));
	const auto BeforeLocal = List->GetListItems();
	F.Device->GetRuntimeState()->NotifyStateChanged(F.Part);
	UI->RefreshRows();
	TestTrue(TEXT("Local status update retains complete list identity"), List->GetListItems() == BeforeLocal);
	auto *Search = CastChecked<UEditableTextBox>(UI->GetWidgetFromName(TEXT("PartSearch")));
	StaticCastSharedRef<SEditableTextBox>(Search->TakeWidget())->SetText(FText::FromString(TEXT("AddedAfter")));
	TestEqual(TEXT("Search finds a live-added part without manual scrolling"), List->GetListItems().Num(), 1);
	FSlateApplication::Get().SetUserFocus(0, List->TakeWidget(), EFocusCause::SetDirectly);
	const FKeyEvent Down(EKeys::Down, FModifierKeysState(), 0, false, 0, 0);
	TestTrue(TEXT("Keyboard navigation consumed by UI"), FSlateApplication::Get().ProcessKeyDownEvent(Down));
	TestFalse(TEXT("Navigation does not begin a world gesture"), F.Session->IsSessionGestureActive());
	const FKeyEvent Escape(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0);
	FSlateApplication::Get().ProcessKeyDownEvent(Escape);
	TestEqual(TEXT("Clearing search restores the full projection"), List->GetListItems().Num(), Before + 1);
	TestTrue(TEXT("New part remains registered"),
	         F.Device->GetRuntimeState()->GetTopology()->FindPart(Added) != nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEMenuStyleLifetimeTest, "DIVE.UI.MenuStyleFontLifetime",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEMenuStyleLifetimeTest::RunTest(const FString &)
{
	FPresentationFixture F;
	if (!F.PC)
		return false;
	TStrongObjectPtr<UDIVEContextMenuWidget> Menu(CreateWidget<UDIVEContextMenuWidget>(F.PC));
	Menu->SetEntries({});
	TWeakObjectPtr<UFont> Font(NewObject<UFont>());
	FDIVEContextMenuStyle Style;
	Style.RowFont = Font.Get();
	Menu->SetStyle(Style);
	CollectGarbage(RF_NoFlags);
	TestTrue(TEXT("Empty menu retains its custom font before rows are created"), Font.IsValid());
	Style.RowFont = nullptr;
	Menu->SetStyle(Style);
	CollectGarbage(RF_NoFlags);
	TestFalse(TEXT("Replacing the style releases the unused custom font"), Font.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEContextMenuPresentationTest, "DIVE.UI.MenuOverflowAndReadableReasons",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEContextMenuPresentationTest::RunTest(const FString &)
{
	FPresentationFixture F;
	if (!TestNotNull(TEXT("Real local controller"), F.PC))
		return false;
	auto *Menu = CreateWidget<UDIVEContextMenuWidget>(F.PC);
	TArray<FDIVEContextMenuEntry> Entries;
	for (int32 I = 0; I < 40; ++I)
	{
		auto &Entry = Entries.AddDefaulted_GetRef();
		Entry.DisplayName = FText::FromString(FString::Printf(TEXT("Action %d"), I));
		Entry.bEnabled = false;
		Entry.Reason = EDIVEActionReason::Busy;
	}
	Menu->SetEntries(Entries);
	Menu->SetScreenPosition(FVector2D(1270, 710));
	Menu->AddToPlayerScreen(50);
	Layout(Menu);
	auto *Frame = Menu->GetWidgetFromName(TEXT("OuterFrame"));
	const FVector2D Viewport =
	    UWidgetLayoutLibrary::GetViewportSize(F.PC) * F.Local->Size / UWidgetLayoutLibrary::GetViewportScale(F.PC);
	TestTrue(TEXT("Long menu fits the owning player viewport height"), Frame->GetDesiredSize().Y <= Viewport.Y - 10.f);
	auto *Scroll = Cast<UScrollBox>(Menu->GetWidgetFromName(TEXT("EntryScroll")));
	TestNotNull(TEXT("Every action is reachable through scrolling"), Scroll);
	if (Scroll)
	{
		Scroll->ScrollToEnd();
		auto *Rows = Cast<UPanelWidget>(Scroll->GetChildAt(0));
		TestTrue(TEXT("Scroll retains all forty action rows"), Rows && Rows->GetChildrenCount() == 40);
	}
	bool ReasonVisible = false;
	TArray<UWidget *> Widgets;
	Menu->WidgetTree->GetAllWidgets(Widgets);
	for (auto *W : Widgets)
		if (auto *Text = Cast<UTextBlock>(W))
			ReasonVisible |= Text->GetText().ToString().Contains(TEXT("Деталь занята"));
	TestTrue(TEXT("Disabled reason is visible without hovering a disabled button"), ReasonVisible);
	Menu->RemoveFromParent();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEOperationFeedbackTest, "DIVE.UI.StaleMenuReportsExecutionRefusal",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEOperationFeedbackTest::RunTest(const FString &)
{
	FPresentationFixture F;
	if (!TestTrue(TEXT("Monitor session exists"), F.Session && F.Session->IsSessionActive()))
		return false;
	TestTrue(
	    TEXT("Menu opened before competing claim"),
	    F.Session->OpenContextMenuForPick(FDIVEFocusTarget::FromPrimitive(F.Part, NAME_None), FVector2D(300, 200)));
	auto *Executor = F.Device->GetActionExecutor();
	FDIVEHostCapabilities Capabilities;
	Capabilities.Flags |= int32(EDIVEHostCapability::Physical);
	Capabilities.bPhysicalBackendAvailable = true;
	const auto Other = Executor->RegisterHostWithCapabilities(F.Actor, Capabilities);
	const auto *Part = F.Device->GetRuntimeState()->GetTopology()->FindPart(F.Part);
	const auto Claim = Executor->ReservePart(Other, Part->Id);
	TestTrue(TEXT("Competing owner reserves the displayed part"), Claim.Handle.IsSet());
	const auto Binding = F.Device->Bindings[0];
	TestFalse(TEXT("Stale enabled menu cannot bypass the new claim"),
	          F.Session->ExecuteContextMenuAction(Binding.Actions[0], F.Part->GetFName(), Binding.BindingId));
	auto *Feedback = F.Presenter->SessionChromeWidget
	                     ? Cast<UTextBlock>(F.Presenter->SessionChromeWidget->GetWidgetFromName(TEXT("Feedback")))
	                     : nullptr;
	if (TestNotNull(TEXT("Owner sees operation feedback"), Feedback))
		TestFalse(TEXT("Refusal is not silent"), Feedback->GetText().IsEmpty());
	Executor->ReleaseHost(Other);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEReadoutBoundsTest, "DIVE.UI.ReadoutBounds",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEReadoutBoundsTest::RunTest(const FString &)
{
	FPresentationFixture F;
	if (!TestNotNull(TEXT("Local controller"), F.PC))
		return false;
	auto *W = CreateWidget<UDIVEValueReadoutWidget>(F.PC);
	W->AddToPlayerScreen(40);
	W->SetReadout(FText::FromString(TEXT("Long authored label: pressure measurement")), FDIVEInteractionValue());
	Layout(W);
	const FVector2D View =
	    UWidgetLayoutLibrary::GetViewportSize(F.PC) * F.Local->Size / UWidgetLayoutLibrary::GetViewportScale(F.PC);
	for (FVector2D Point : {FVector2D(-100, -100), FVector2D(View.X + 100, View.Y + 100), FVector2D(View.X - 1, 1)})
	{
		FDIVEPresentationTestAccess::Place(W, Point);
		const auto P = FDIVEPresentationTestAccess::Position(W);
		const auto Size = FDIVEPresentationTestAccess::Size(W);
		TestTrue(TEXT("Entire readout remains inside owning viewport"),
		         P.X >= 0 && P.Y - Size.Y >= -0.1f && P.X + Size.X <= View.X + 0.1f && P.Y <= View.Y + 0.1f);
	}
	W->RemoveFromParent();
	return true;
}

namespace
{
class FDIVEVisualCommand : public IAutomationLatentCommand
{
	FAutomationTestBase *Test;
	TUniquePtr<FPresentationFixture> Fixture;
	int32 Frames = 0;
	FString Output;
	TWeakObjectPtr<UGameViewportClient> CapturedViewport;
	bool PreviousLighting = true;

  public:
	explicit FDIVEVisualCommand(FAutomationTestBase *InTest) : Test(InTest)
	{
	}
	~FDIVEVisualCommand()
	{
		if (auto *Viewport = CapturedViewport.Get())
			Viewport->EngineShowFlags.SetLighting(PreviousLighting);
	}
	virtual bool Update() override
	{
		if (!Fixture)
		{
			// UE 5.8 SSGI asserts on multi-view AO; this UI-only capture does not
			// validate scene lighting. Restore the viewport flag when done.
			if (auto *Viewport = GEngine->GameViewport.Get())
			{
				CapturedViewport = Viewport;
				PreviousLighting = Viewport->EngineShowFlags.Lighting;
				Viewport->EngineShowFlags.SetLighting(false);
			}
			Fixture = MakeUnique<FPresentationFixture>();
			if (!Fixture->Session || !Fixture->Session->IsSessionActive())
			{
				Test->AddError(TEXT("Visual fixture failed to start"));
				return true;
			}
			FParse::Value(FCommandLine::Get(), TEXT("DIVEAcceptanceScreenshot="), Output);
			if (Output.IsEmpty())
			{
				Test->AddError(TEXT("Explicit screenshot output required"));
				return true;
			}
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Output), true);
			Fixture->Player->ChromeStyle.ModeSwitchHint = NSLOCTEXT("DIVE", "VisualModeHint", "Tab: switch mode");
			Fixture->Player->ChromeStyle.ExitHint = NSLOCTEXT("DIVE", "VisualExitHint", "Backspace: exit");
			Fixture->Presenter->ShowSessionChrome();
			for (int32 I = 0; I < 20; ++I)
				Fixture->AddPart(FName(*FString::Printf(TEXT("Part_%02d"), I)));
			Test->TestEqual(TEXT("Visual live rebind accepted"), Fixture->Device->RebindDevice(),
			                EDIVEActionReason::None);
			Fixture->Presenter->OutlinerWidget->RefreshRows();
			const FVector2D View = UWidgetLayoutLibrary::GetViewportSize(Fixture->PC);
			Test->TestTrue(TEXT("Visual menu opens"),
			               Fixture->Session->OpenContextMenuForPick(
			                   FDIVEFocusTarget::FromPrimitive(Fixture->Part, NAME_None), View * 0.6f));
		}
		if (++Frames == 8)
		{
			Test->TestTrue(TEXT("Visual menu remains open"), Fixture->Session->IsContextMenuOpen());
			auto *Menu = Fixture->Presenter->ContextMenuWidget.Get();
			auto *Frame = Menu ? Menu->GetWidgetFromName(TEXT("OuterFrame")) : nullptr;
			const FVector2D ActualSize = Frame ? Frame->GetCachedGeometry().GetLocalSize() : FVector2D::ZeroVector;
			Test->AddInfo(FString::Printf(TEXT("Rendered menu bounds: %s"), *ActualSize.ToString()));
			Test->TestTrue(TEXT("Menu has visible clickable extent after real layout"),
			               ActualSize.X > 90.f && ActualSize.Y >= 26.f);
			// Capture actual UMG trees independently of RenderOffscreen desktop output.
			// Actual player-screen layout is asserted above before reparenting.
			const FVector2D View = UWidgetLayoutLibrary::GetViewportSize(Fixture->PC);
			const float Scale = UWidgetLayoutLibrary::GetViewportScale(Fixture->PC);
			auto Composition = SNew(SOverlay);
			for (UUserWidget *Widget : {static_cast<UUserWidget *>(Fixture->Presenter->OutlinerWidget.Get()),
			                            static_cast<UUserWidget *>(Fixture->Presenter->SessionChromeWidget.Get()),
			                            static_cast<UUserWidget *>(Menu)})
			{
				Composition->AddSlot()[Widget->TakeWidget()];
			}
			FWidgetRenderer Renderer(true);
			auto *Target = FWidgetRenderer::CreateTargetFor(View, TF_Bilinear, true);
			Renderer.DrawWidget(Target, Composition, Scale, View, 0.f);
			FlushRenderingCommands();
			TArray<FColor> Pixels;
			const bool Read = Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
			int32 VisiblePixels = 0;
			for (const FColor &Pixel : Pixels)
				VisiblePixels += Pixel.R > 8 || Pixel.G > 8 || Pixel.B > 8;
			Test->TestTrue(TEXT("UI capture contains rendered widget pixels"), Read && VisiblePixels > 1000);
			TArray64<uint8> Png;
			if (Read)
				FImageUtils::PNGCompressImageArray(Target->SizeX, Target->SizeY, Pixels, Png);
			Test->TestTrue(TEXT("UI composition saved"), !Png.IsEmpty() && FFileHelper::SaveArrayToFile(Png, *Output));
			Test->AddInfo(FString::Printf(TEXT("UI composition: %s; effective DPI=%f"), *Output, Scale));
			Fixture.Reset();
			return true;
		}
		if (Frames > 240)
		{
			Test->AddError(TEXT("UI screenshot was not produced"));
			Fixture.Reset();
			return true;
		}
		return false;
	}
};
} // namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEVisualPresentationTest, "DIVE.UI.VisualFrame",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEVisualPresentationTest::RunTest(const FString &)
{
	ADD_LATENT_AUTOMATION_COMMAND(FDIVEVisualCommand(this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVELiveChromeStyleTest, "DIVE.UI.DynamicChromeStyle",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVELiveChromeStyleTest::RunTest(const FString &)
{
	FPresentationFixture F;
	if (!TestNotNull(TEXT("Presenter"), F.Presenter))
		return false;
	auto *Chrome = F.Presenter->SessionChromeWidget.Get();
	if (!TestNotNull(TEXT("Existing chrome"), Chrome))
		return false;
	Layout(Chrome);
	auto *Hint = Cast<UTextBlock>(Chrome->GetWidgetFromName(TEXT("ModeHint")));
	if (!TestNotNull(TEXT("Existing hint label"), Hint))
		return false;
	auto RenderedText = StaticCastSharedRef<STextBlock>(Hint->TakeWidget());
	auto Style = F.Player->ChromeStyle;
	Style.ModeSwitchHint = FText::FromString(TEXT("Host updated bindings"));
	Chrome->SetStyle(Style);
	TestTrue(TEXT("Already attached Slate text receives new host hints"),
	         RenderedText->GetText().ToString().Contains(TEXT("Host updated bindings")));
	return true;
}

namespace
{
class FDIVEOverflowClickCommand : public IAutomationLatentCommand
{
	FAutomationTestBase *Test;
	TUniquePtr<FPresentationFixture> Fixture;
	TStrongObjectPtr<UDIVEContextMenuWidget> Menu;
	TStrongObjectPtr<UDIVETestActionValueSink> Sink;
	int32 Frames = 0;
	bool PreviousLighting = true;
	TWeakObjectPtr<UGameViewportClient> Viewport;

  public:
	explicit FDIVEOverflowClickCommand(FAutomationTestBase *InTest) : Test(InTest)
	{
	}
	~FDIVEOverflowClickCommand()
	{
		if (Menu)
			Menu->RemoveFromParent();
		Fixture.Reset();
		if (Viewport.IsValid())
			Viewport->EngineShowFlags.SetLighting(PreviousLighting);
	}
	bool Update() override
	{
		if (!Fixture)
		{
			Viewport = GEngine->GameViewport;
			PreviousLighting = Viewport->EngineShowFlags.Lighting;
			Viewport->EngineShowFlags.SetLighting(false);
			Fixture = MakeUnique<FPresentationFixture>();
			if (!Fixture->PC)
			{
				Test->AddError(TEXT("Overflow fixture has no player"));
				return true;
			}
			Menu.Reset(CreateWidget<UDIVEContextMenuWidget>(Fixture->PC));
			Sink.Reset(NewObject<UDIVETestActionValueSink>());
			Menu->OnEntrySelected.AddDynamic(Sink.Get(), &UDIVETestActionValueSink::HandleMenuSelection);
			TArray<FDIVEContextMenuEntry> Entries;
			for (int32 Index = 0; Index < 40; ++Index)
			{
				auto &Entry = Entries.AddDefaulted_GetRef();
				Entry.DisplayName = FText::FromString(FString::Printf(TEXT("Long authored action %02d"), Index));
				Entry.Action = Fixture->Device->Bindings[0].Actions[0];
				Entry.bEnabled = true;
			}
			Menu->SetEntries(Entries);
			Menu->AddToPlayerScreen(100);
			Menu->SetScreenPosition(UWidgetLayoutLibrary::GetViewportSize(Fixture->PC) * 0.8f);
		}
		++Frames;
		auto *Scroll = Cast<UScrollBox>(Menu->GetWidgetFromName(TEXT("EntryScroll")));
		if (!Scroll)
		{
			Test->AddError(TEXT("Overflow menu has no scroll container"));
			return true;
		}
		if (Frames == 4)
		{
			auto UpdatedStyle = Fixture->Player->OutlinerStyle;
			UpdatedStyle.FontSize = 17;
			Fixture->Presenter->OutlinerWidget->SetStyle(UpdatedStyle);
			auto *Search =
			    Cast<UEditableTextBox>(Fixture->Presenter->OutlinerWidget->GetWidgetFromName(TEXT("PartSearch")));
			Test->TestEqual(TEXT("Live search style updates before subsequent Slate paint"),
			                Search->GetWidgetStyle().TextStyle.Font.Size, 17.f);
			Scroll->ScrollToEnd();
		}
		if (Frames < 12)
			return false;
		UButton *Last = nullptr;
		TArray<UWidget *> Widgets;
		Menu->WidgetTree->GetAllWidgets(Widgets);
		for (auto *Widget : Widgets)
			if (auto *Button = Cast<UButton>(Widget);
			    Button && Cast<UTextBlock>(Button->GetContent()) &&
			    Cast<UTextBlock>(Button->GetContent())->GetText().ToString() == TEXT("Long authored action 39"))
				Last = Button;
		if (!Test->TestNotNull(TEXT("Fortieth real button exists"), Last))
			return true;
		const auto Geometry = Last->GetCachedGeometry();
		const FVector2D Center = Geometry.LocalToAbsolute(Geometry.GetLocalSize() * 0.5f);
		Test->TestTrue(TEXT("Last action is inside the visible scroll viewport"),
		               Scroll->GetCachedGeometry().IsUnderLocation(Center));
		const auto User = Fixture->Local->GetSlateUser();
		const uint32 UserIndex = User ? User->GetUserIndex() : 0;
		auto &Slate = FSlateApplication::Get();
		auto Path = Slate.LocateWindowUnderMouse(Center, Slate.GetInteractiveTopLevelWindows(), false, UserIndex);
		Test->TestTrue(TEXT("Real hit-test path reaches the final button"),
		               Path.ContainsWidget(Last->GetCachedWidget().Get()));
		const FPointerEvent Down(UserIndex, 0, Center, Center, TSet<FKey>{EKeys::LeftMouseButton},
		                         EKeys::LeftMouseButton, 0, FModifierKeysState());
		const FPointerEvent Up(UserIndex, 0, Center, Center, TSet<FKey>{}, EKeys::LeftMouseButton, 0,
		                       FModifierKeysState());
		const FPointerEvent Move(UserIndex, 0, Center, Center, TSet<FKey>{}, FKey(), 0, FModifierKeysState());
		Slate.RoutePointerMoveEvent(Path, Move, false);
		Test->TestTrue(TEXT("Menu consumes pointer down"), Slate.RoutePointerDownEvent(Path, Down).IsEventHandled());
		Test->TestTrue(TEXT("Menu consumes pointer up"), Slate.RoutePointerUpEvent(Path, Up).IsEventHandled());
		Test->TestEqual(TEXT("Final menu action delivered exactly once"), Sink->MenuSelections, 1);
		Test->TestFalse(TEXT("Menu click did not begin a world gesture behind it"),
		                Fixture->Session->IsSessionGestureActive());
		return true;
	}
};
} // namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEOverflowClickTest, "DIVE.UI.FinalOverflowActionClick",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEOverflowClickTest::RunTest(const FString &)
{
	ADD_LATENT_AUTOMATION_COMMAND(FDIVEOverflowClickCommand(this));
	return true;
}

namespace
{
class FDIVEMenuFocusRefreshCommand : public IAutomationLatentCommand
{
	FAutomationTestBase *Test;
	TUniquePtr<FPresentationFixture> Fixture;
	TStrongObjectPtr<UDIVEContextMenuWidget> Menu;
	TArray<FDIVEContextMenuEntry> Entries;
	TWeakObjectPtr<UGameViewportClient> Viewport;
	bool PreviousLighting = true;
	int32 Frames = 0;

  public:
	explicit FDIVEMenuFocusRefreshCommand(FAutomationTestBase *InTest) : Test(InTest)
	{
	}
	~FDIVEMenuFocusRefreshCommand()
	{
		if (Menu)
			Menu->RemoveFromParent();
		Fixture.Reset();
		if (Viewport.IsValid())
			Viewport->EngineShowFlags.SetLighting(PreviousLighting);
	}
	bool Update() override
	{
		if (!Fixture)
		{
			Viewport = GEngine->GameViewport;
			PreviousLighting = Viewport->EngineShowFlags.Lighting;
			Viewport->EngineShowFlags.SetLighting(false);
			Fixture = MakeUnique<FPresentationFixture>();
			if (!Fixture->PC)
			{
				Test->AddError(TEXT("Focus fixture has no player"));
				return true;
			}
			Menu.Reset(CreateWidget<UDIVEContextMenuWidget>(Fixture->PC));
			auto &Entry = Entries.AddDefaulted_GetRef();
			Entry.Action = Fixture->Device->Bindings[0].Actions[0];
			Entry.BindingId = TEXT("FocusedOperation");
			Entry.DisplayName = FText::FromString(TEXT("Original"));
			Entry.bEnabled = true;
			Menu->SetEntries(Entries);
			Menu->AddToPlayerScreen(100);
		}
		if (++Frames < 8)
			return false;
		auto FindButton = [&]() -> UButton * {
			TArray<UWidget *> Widgets;
			Menu->WidgetTree->GetAllWidgets(Widgets);
			for (auto *Widget : Widgets)
				if (auto *Button = Cast<UButton>(Widget); Button && Cast<UTextBlock>(Button->GetContent()))
					return Button;
			return nullptr;
		};
		auto *Before = FindButton();
		if (!Test->TestNotNull(TEXT("Action button exists"), Before))
			return true;
		Before->SetUserFocus(Fixture->PC);
		Test->TestTrue(TEXT("Owner focuses existing action"), Before->HasUserFocus(Fixture->PC));
		Entries[0].DisplayName = FText::FromString(TEXT("Updated"));
		Menu->SetEntries(Entries);
		auto *After = FindButton();
		Test->TestTrue(TEXT("New projection retains operation focus"),
		               After && After != Before && After->HasUserFocus(Fixture->PC));
		Entries[0].bEnabled = false;
		Entries[0].Reason = EDIVEActionReason::Busy;
		Menu->SetEntries(Entries);
		Test->TestTrue(TEXT("Disabled focused operation returns focus to menu"), Menu->HasUserFocus(Fixture->PC));
		return true;
	}
};
} // namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEMenuFocusRefreshTest, "DIVE.UI.MenuFocusSurvivesRefresh",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEMenuFocusRefreshTest::RunTest(const FString &)
{
	ADD_LATENT_AUTOMATION_COMMAND(FDIVEMenuFocusRefreshCommand(this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEOutlinerAvailabilityTeardownTest, "DIVE.UI.OutlinerAvailabilityTeardown",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEOutlinerAvailabilityTeardownTest::RunTest(const FString &)
{
	for (bool Restart : {false, true})
	{
		FPresentationFixture F;
		if (!TestTrue(TEXT("Monitor starts"), F.Session && F.Session->IsSessionActive()))
			return false;
		auto *Demount = NewObject<UDIVEDemountPartAction>(F.Device);
		Demount->Disposition = EDIVEPartDisposition::Stash;
		F.Session->EndSession();
		F.Device->UnregisterDevice();
		F.Device->Bindings[0].Actions = {Demount, NewObject<UDIVEInstallPartAction>(F.Device)};
		TestEqual(TEXT("Register stash test operation"), F.Device->RegisterDevice(), EDIVEActionReason::None);
		TestTrue(TEXT("Restart monitor for stash profile"), F.Device->RequestInspection(F.PC, FDIVESessionParams()));
		auto Context =
		    F.Device->MakeActionContext(FDIVEFocusTarget::FromPrimitive(F.Part, NAME_None), F.Part->GetFName(),
		                                FVector2D::ZeroVector, FHitResult(), F.Device->Bindings[0].BindingId);
		auto *Executor = F.Device->GetActionExecutor();
		const auto Result = Executor->Submit(
		    Executor->PrepareInvocation(F.World, F.Session->GetActionHost(F.Device), Demount, Context));
		TestEqual(TEXT("Stash operation completes"), Result.Status, EDIVEActionStatus::Completed);
		TArray<FDIVEOutlinerRow> StashRows;
		DIVEDisassembly::BuildOutlinerRows(F.Device, F.Actor, StashRows);
		const auto *Stashed = StashRows.FindByPredicate([&](const auto &Row) { return Row.Primitive == F.Part; });
		TestTrue(TEXT("Part has actual Stash state"), Stashed && Stashed->bStashed);
		auto *Install =
		    F.Device->FindActionInstance(UDIVEInstallPartAction::StaticClass(), F.Device->Bindings[0].BindingId);
		if (!TestNotNull(TEXT("Registered Install definition"), Install))
			return false;
		auto *Condition = NewObject<UDIVETestCallbackCondition>(Install);
		Install->Condition = Condition;
		TStrongObjectPtr<UDIVETestActionScenario> Scenario(NewObject<UDIVETestActionScenario>());
		Condition->Scenario = Scenario.Get();
		int32 Calls = 0;
		Scenario->DuringCondition = [&] {
			++Calls;
			F.Session->EndSession();
			if (Restart)
				F.Device->RequestInspection(F.PC, FDIVESessionParams());
		};
		auto *UI = F.Presenter->OutlinerWidget.Get();
		UI->RefreshRows();
		auto *List = Cast<UListView>(UI->GetWidgetFromName(TEXT("OutlinerRows")));
		const auto Items = List->GetListItems();
		for (auto *Item : Items)
			if (auto *Data = Cast<UDIVEOutlinerEntryData>(Item))
			{
				auto *Row = CreateWidget<UDIVEOutlinerRowWidget>(F.PC);
				Row->OwnerWidget = Data->Owner;
				Row->RowIndex = Data->Index;
				Row->RefreshPresentation();
				if (Calls)
					break;
			}
		TestEqual(TEXT("Availability callback executed once"), Calls, 1);
		TestEqual(TEXT("Presentation respects callback session lifetime"), F.Session->IsSessionActive(), Restart);
		Scenario->DuringCondition = nullptr;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEEdgeGestureRegression, "DIVE.UI.EdgeGestureAndInputCancel",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEEdgeGestureRegression::RunTest(const FString &)
{
	for (float Radius : {0.2f, 2.f, 10.f})
		for (float Side : {-1.f, 1.f})
		{
			FPresentationFixture F;
			if (!TestTrue(TEXT("Session active"), F.Session && F.Session->IsSessionActive()))
				return false;
			F.Session->EndSession();
			F.Device->UnregisterDevice();
			auto *Rotary = NewObject<UDIVERotaryDriveAction>(F.Device);
			Rotary->Axis = EDIVEDriveAxis::Y;
			F.Device->Bindings[0].Actions = {Rotary};
			TestEqual(TEXT("Register rotary profile"), F.Device->RegisterDevice(), EDIVEActionReason::None);
			TestTrue(TEXT("Reopen"), F.Device->RequestInspection(F.PC, FDIVESessionParams()));
			auto Context =
			    F.Device->MakeActionContext(FDIVEFocusTarget::FromPrimitive(F.Part, NAME_None), F.Part->GetFName(), {},
			                                FHitResult(), F.Device->Bindings[0].BindingId);
			const FVector Center = F.Part->GetComponentLocation();
			Context.PickHit.bBlockingHit = true;
			Context.PickHit.ImpactPoint = Center + FVector(Side * Radius, 0, 0);
			Context.bHasViewSample = true;
			Context.ViewLocation = Center + FVector(-100, .1, 0);
			Context.ViewRotation = FRotator::ZeroRotator;
			Context.PickRayDir = (Context.PickHit.ImpactPoint - Context.ViewLocation).GetSafeNormal();
			const auto Before = F.Part->GetRelativeRotation().Quaternion();
			TestTrue(TEXT("Start side gesture"), F.Session->TryBeginContinuousAction(Rotary, Context));
			FDIVEInteractionUpdate Update;
			Update.ViewLocation = Context.ViewLocation;
			Update.ViewRotation = Context.ViewRotation;
			Update.PickRayDir = FVector(1, 1, 1).GetSafeNormal();
			Update.ScreenDelta = FVector2D(.04, -2);
			F.Session->UpdateActiveInteraction(Update);
			const auto Delta = (Before.Inverse() * F.Part->GetRelativeRotation().Quaternion()).Rotator();
			TestTrue(TEXT("Small side drag cannot jump by a half revolution"), FMath::Abs(Delta.Pitch) < 2.f);
			TestTrue(TEXT("Grabbed surface follows upward drag on either rim"),
			         (Before.Inverse() * F.Part->GetRelativeRotation().Quaternion())
			                 .RotateVector(FVector(Side * Radius, 0, 0))
			                 .Z > 0.f);
			F.Player->HandlePrimaryActionCanceled();
			TestFalse(TEXT("Canceled input closes gesture"), F.Session->IsSessionGestureActive());
			TestTrue(TEXT("Canceled input restores pose"),
			         Before.Equals(F.Part->GetRelativeRotation().Quaternion(), .001f));
		}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEGestureGeometryMatrix, "DIVE.UI.GestureGeometryMatrix",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEGestureGeometryMatrix::RunTest(const FString &)
{
	for (const auto Axis : {EDIVEDriveAxis::X, EDIVEDriveAxis::Y, EDIVEDriveAxis::Z})
		for (const float Radius : {0.2f, 1.f, 10.f})
			for (const float Side : {-1.f, 1.f})
				for (const bool Scaled : {false, true})
					for (const int32 Fps : {30, 60, 120, 144})
						for (const float EdgeOffset : {-0.01f, 0.f, 0.01f})
						{
							FPresentationFixture F;
							if (!F.Session || !F.Session->IsSessionActive())
								return false;
							F.Session->EndSession();
							F.Device->UnregisterDevice();
							F.Base->SetWorldScale3D(Scaled ? FVector(2, 1, 1) : FVector::OneVector);
							auto *Rotary = NewObject<UDIVERotaryDriveAction>(F.Device);
							Rotary->Axis = Axis;
							Rotary->bLimitAngle = false;
							F.Device->Bindings[0].Actions = {Rotary};
							if (!TestEqual(TEXT("Geometry profile registers"), F.Device->RegisterDevice(),
							               EDIVEActionReason::None))
								return false;
							F.Device->RequestInspection(F.PC, FDIVESessionParams());
							const FVector A = Axis == EDIVEDriveAxis::X   ? FVector::ForwardVector
							                  : Axis == EDIVEDriveAxis::Y ? FVector::RightVector
							                                              : FVector::UpVector;
							const FVector Rim =
							    (Axis == EDIVEDriveAxis::X ? FVector::RightVector : FVector::ForwardVector) * Radius *
							    Side;
							const auto Frame = F.Base->GetComponentTransform();
							const FVector Center = F.Part->GetComponentLocation();
							auto Context =
							    F.Device->MakeActionContext(FDIVEFocusTarget::FromPrimitive(F.Part), F.Part->GetFName(),
							                                {}, FHitResult(), F.Device->Bindings[0].BindingId);
							Context.PickHit.bBlockingHit = true;
							Context.PickHit.ImpactPoint = Center + Frame.TransformVector(Rim);
							Context.bHasViewSample = true;
							Context.ViewLocation = Center - Frame.TransformVector(Rim).GetSafeNormal() * 100.f +
							                       Frame.TransformVector(A) * EdgeOffset;
							Context.ViewRotation = (Center - Context.ViewLocation).Rotation();
							Context.PickRayDir = (Context.PickHit.ImpactPoint - Context.ViewLocation).GetSafeNormal();
							const auto Baseline = F.Part->GetRelativeTransform();
							if (!TestTrue(TEXT("Edge geometry Begin"),
							              F.Session->TryBeginContinuousAction(Rotary, Context)))
								return false;
							const FVector Tangent = Frame.TransformVector(FVector::CrossProduct(A, Rim));
							const FVector Right = Context.ViewRotation.RotateVector(FVector::RightVector);
							const FVector Up = Context.ViewRotation.RotateVector(FVector::UpVector);
							const FVector2D Direction =
							    FVector2D(FVector::DotProduct(Tangent, Right), -FVector::DotProduct(Tangent, Up))
							        .GetSafeNormal();
							for (int32 Step = 0; Step < Fps; ++Step)
							{
								FDIVEInteractionUpdate Update;
								Update.ViewLocation = Context.ViewLocation;
								Update.ViewRotation = Context.ViewRotation;
								// Deliberately jump the ray to the opposite rim. Screen motion remains consistent.
								Update.PickRayDir =
								    (Center - Frame.TransformVector(Rim) - Update.ViewLocation).GetSafeNormal();
								Update.ScreenDelta = Direction * (60.f / Fps);
								Update.DeltaTime = 1.f / Fps;
								F.Session->UpdateActiveInteraction(Update);
							}
							TestTrue(
							    TEXT(
							        "Edge X/Y/Z near/far and scale produce the same 15 degree gesture across frame rates and both sides of the edge plane"),
							    F.Part->GetRelativeRotation().Quaternion().Equals(
							        FQuat(A, FMath::DegreesToRadians(15.f)), .001f));
							F.Player->HandlePrimaryActionCanceled();
							TestTrue(TEXT("Geometry Cancel restores the complete baseline"),
							         F.Part->GetRelativeTransform().Equals(Baseline, .001f));

							// Face-on mapping follows the pointer's angular path, independent of physical radius.
							Context.bHasViewSample = true;
							Context.ViewLocation = Center - Frame.TransformVector(A).GetSafeNormal() * 100.f * Side;
							Context.ViewRotation = (Center - Context.ViewLocation).Rotation();
							Context.PickRayDir = (Context.PickHit.ImpactPoint - Context.ViewLocation).GetSafeNormal();
							if (!TestTrue(TEXT("Face geometry Begin"),
							              F.Session->TryBeginContinuousAction(Rotary, Context)))
								return false;
							FDIVEInteractionUpdate Update;
							Update.ViewLocation = Context.ViewLocation;
							Update.ViewRotation = Context.ViewRotation;
							Update.PickRayDir = Context.PickRayDir;
							F.Session->UpdateActiveInteraction(Update);
							for (int32 Step = 1; Step <= Fps; ++Step)
							{
								const FVector Point =
								    Center +
								    Frame.TransformVector(
								        FQuat(A, FMath::DegreesToRadians(10.f * Step / Fps)).RotateVector(Rim));
								Update.PickRayDir = (Point - Update.ViewLocation).GetSafeNormal();
								Update.ScreenDelta = FVector2D(0, -100.f / Fps);
								Update.DeltaTime = 1.f / Fps;
								F.Session->UpdateActiveInteraction(Update);
							}
							TestTrue(
							    TEXT("Face X/Y/Z front/back, radius, nonuniform scale and fps preserve 10 degree path"),
							    F.Part->GetRelativeRotation().Quaternion().Equals(
							        FQuat(A, FMath::DegreesToRadians(10.f)), .001f));
							F.Player->HandlePrimaryActionCanceled();
						}
	FPresentationFixture F;
	F.Base->SetRelativeScale3D(FVector(-1, 1, 1));
	TestFalse(TEXT("Negative scale is rejected"), DIVE::IsKinematicControlProfile(F.Part));
	F.Part->SetRelativeScale3D(FVector(-1, 1, 1));
	TestFalse(TEXT("Two mirrored transforms remain unsupported even when world scale is positive"),
	          DIVE::IsKinematicControlProfile(F.Part));
	F.Part->SetRelativeScale3D(FVector::OneVector);
	F.Base->SetRelativeScale3D(FVector(0, 1, 1));
	TestFalse(TEXT("Zero scale is rejected"), DIVE::IsKinematicControlProfile(F.Part));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEKeyboardChromeControls, "DIVE.UI.KeyboardSearchAndChromeControls",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEKeyboardChromeControls::RunTest(const FString &)
{
	FPresentationFixture F;
	if (!F.Session || !F.Session->IsSessionActive())
		return false;
	auto *Outliner = F.Presenter->OutlinerWidget.Get();
	auto *Chrome = F.Presenter->SessionChromeWidget.Get();
	Layout(Outliner);
	Layout(Chrome);
	auto *Search = CastChecked<UEditableTextBox>(Outliner->GetWidgetFromName(TEXT("PartSearch")));
	auto *Reset = CastChecked<UButton>(Outliner->GetWidgetFromName(TEXT("ResetFilter")));
	const int32 User = F.Local->GetSlateUser()->GetUserIndex();
	auto Press = [&](UWidget *Widget) {
		FSlateApplication::Get().SetUserFocus(User, Widget->TakeWidget(), EFocusCause::SetDirectly);
		const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), User, false, 0, 0);
		FSlateApplication::Get().ProcessKeyDownEvent(Enter);
		FSlateApplication::Get().ProcessKeyUpEvent(Enter);
	};
	StaticCastSharedRef<SEditableTextBox>(Search->TakeWidget())->SetText(FText::FromString(TEXT("NoSuchPart")));
	TestEqual(TEXT("No-match reset is reachable"), Reset->GetVisibility(), ESlateVisibility::Visible);
	FSlateApplication::Get().SetUserFocus(User, Search->TakeWidget(), EFocusCause::SetDirectly);
	F.Player->HandleExitSession();
	TestTrue(TEXT("Text focus suppresses world exit"), F.Session->IsSessionActive());
	Press(Reset);
	TestTrue(TEXT("Keyboard button clears search"), Search->GetText().IsEmpty());
	TestEqual(TEXT("Reset hides when all filters are cleared"), Reset->GetVisibility(), ESlateVisibility::Collapsed);
	auto *Physical = CastChecked<UButton>(Chrome->GetWidgetFromName(TEXT("PhysicalCommand")));
	Press(Physical);
	TestEqual(TEXT("Keyboard command selects Physical"), F.Session->GetInteractionMode(),
	          EDIVESessionInteractionMode::Physical);
	Press(CastChecked<UButton>(Chrome->GetWidgetFromName(TEXT("InteractCommand"))));
	TestEqual(TEXT("Keyboard command selects Interact"), F.Session->GetInteractionMode(),
	          EDIVESessionInteractionMode::Interact);
	Press(CastChecked<UButton>(Chrome->GetWidgetFromName(TEXT("ExitCommand"))));
	TestFalse(TEXT("Keyboard exit ends this session"), F.Session->IsSessionActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEMenuKeyboardRouting, "DIVE.UI.MenuKeyboardRoutingAndFocusReturn",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEMenuKeyboardRouting::RunTest(const FString &)
{
	FPresentationFixture F;
	if (!F.Session || !F.Session->IsSessionActive())
		return false;
	F.Session->EndSession();
	F.Device->UnregisterDevice();
	auto *First = NewObject<UDIVENotifyAction>(F.Device);
	auto *Last = NewObject<UDIVENotifyAction>(F.Device);
	First->DisplayName = FText::FromString(TEXT("First"));
	Last->DisplayName = FText::FromString(TEXT("Last"));
	F.Device->Bindings[0].Actions = {First, NewObject<UDIVEInstallPartAction>(F.Device), Last};
	if (!TestEqual(TEXT("Keyboard menu profile registers"), F.Device->RegisterDevice(), EDIVEActionReason::None))
		return false;
	F.Device->RequestInspection(F.PC, FDIVESessionParams());
	auto *Search = CastChecked<UEditableTextBox>(F.Presenter->OutlinerWidget->GetWidgetFromName(TEXT("PartSearch")));
	const int32 User = F.Local->GetSlateUser()->GetUserIndex();
	auto Key = [&](FKey Value) {
		FKeyEvent Event(Value, FModifierKeysState(), User, false, 0, 0);
		FSlateApplication::Get().ProcessKeyDownEvent(Event);
		FSlateApplication::Get().ProcessKeyUpEvent(Event);
	};
	FSlateApplication::Get().SetUserFocus(User, Search->TakeWidget(), EFocusCause::SetDirectly);
	const auto BeforeFocus = FSlateApplication::Get().GetUserFocusedWidget(User);
	if (!TestTrue(TEXT("Keyboard menu opens"),
	              F.Session->OpenContextMenuForPick(FDIVEFocusTarget::FromPrimitive(F.Part), FVector2D(250, 200))))
		return false;
	auto *Menu = F.Presenter->ContextMenuWidget.Get();
	Layout(Menu);
	TArray<UWidget *> Widgets;
	Menu->WidgetTree->GetAllWidgets(Widgets);
	UDIVEContextMenuActionButton *A = nullptr, *B = nullptr;
	for (auto *Widget : Widgets)
		if (auto *Button = Cast<UDIVEContextMenuActionButton>(Widget))
		{
			if (Button->Action == First)
				A = Button;
			if (Button->Action == Last)
				B = Button;
		}
	if (!TestNotNull(TEXT("First menu action"), A) || !TestNotNull(TEXT("Last menu action"), B))
		return false;
	TestTrue(TEXT("Opening focuses the first enabled action"), A->HasUserFocus(F.PC));
	Key(EKeys::Down);
	TestTrue(TEXT("Down skips the disabled Install row"), B->HasUserFocus(F.PC));
	Key(EKeys::Up);
	TestTrue(TEXT("Up returns to first action"), A->HasUserFocus(F.PC));
	Key(EKeys::Tab);
	TestTrue(TEXT("Tab remains in menu actions"), B->HasUserFocus(F.PC));
	Key(EKeys::Home);
	TestTrue(TEXT("Home selects first enabled action"), A->HasUserFocus(F.PC));
	Key(EKeys::End);
	TestTrue(TEXT("End selects last enabled action"), B->HasUserFocus(F.PC));
	Key(EKeys::Escape);
	TestFalse(TEXT("Escape dismisses the menu"), F.Session->IsContextMenuOpen());
	TestTrue(TEXT("Dismiss restores the exact preceding search focus"),
	         FSlateApplication::Get().GetUserFocusedWidget(User) == BeforeFocus);
	TStrongObjectPtr<UDIVETestActionValueSink> Events(NewObject<UDIVETestActionValueSink>());
	F.Device->OnActionExecuted.AddDynamic(Events.Get(), &UDIVETestActionValueSink::HandleExecuted);
	F.Session->OpenContextMenuForPick(FDIVEFocusTarget::FromPrimitive(F.Part), FVector2D(250, 200));
	Key(EKeys::Enter);
	TestEqual(TEXT("Enter dispatches one typed action"), Events->ExecutedCount, 1);
	TestFalse(TEXT("Enter closes menu"), F.Session->IsContextMenuOpen());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEControlMovingParentMatrix, "DIVE.UI.ControlsMovingParentAndProjectionChanges",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEControlMovingParentMatrix::RunTest(const FString &)
{
	for (int32 Kind = 0; Kind < 3; ++Kind)
		for (auto Axis : {EDIVEDriveAxis::X, EDIVEDriveAxis::Y, EDIVEDriveAxis::Z})
			for (int32 Fps : {30, 60, 120, 144})
			{
				FPresentationFixture F;
				if (!F.Session || !F.Session->IsSessionActive())
					return false;
				F.Session->EndSession();
				F.Device->UnregisterDevice();
				F.Base->SetWorldScale3D(FVector(2, 1, 1));
				const FVector A = Axis == EDIVEDriveAxis::X   ? FVector::ForwardVector
				                  : Axis == EDIVEDriveAxis::Y ? FVector::RightVector
				                                              : FVector::UpVector;
				const FVector Rim = Axis == EDIVEDriveAxis::X ? FVector::RightVector : FVector::ForwardVector;
				UDIVEContinuousDeviceAction *Action;
				if (Kind == 0)
				{
					auto *Linear = NewObject<UDIVELinearDriveAction>(F.Device);
					Linear->Axis = Axis;
					Linear->bLimitTravel = false;
					Action = Linear;
				}
				else if (Kind == 1)
				{
					auto *Rotary = NewObject<UDIVERotaryDriveAction>(F.Device);
					Rotary->Axis = Axis;
					Rotary->bLimitAngle = false;
					Action = Rotary;
				}
				else
				{
					auto *Threaded = NewObject<UDIVEThreadedDriveAction>(F.Device);
					Threaded->Axis = Axis;
					Threaded->DegreesPerPixel = .25f;
					Action = Threaded;
				}
				F.Device->Bindings[0].Actions = {Action};
				if (!TestEqual(TEXT("Moving-parent profile registers"), F.Device->RegisterDevice(),
				               EDIVEActionReason::None))
					return false;
				F.Device->RequestInspection(F.PC, FDIVESessionParams());
				const auto Frame = F.Base->GetComponentTransform();
				const auto Baseline = F.Part->GetRelativeTransform();
				const auto Center = F.Part->GetComponentLocation();
				auto Context = F.Device->MakeActionContext(FDIVEFocusTarget::FromPrimitive(F.Part), F.Part->GetFName(),
				                                           {}, FHitResult(), F.Device->Bindings[0].BindingId);
				Context.PickHit.bBlockingHit = true;
				Context.PickHit.ImpactPoint = Center + Frame.TransformVector(Rim);
				Context.bHasViewSample = true;
				Context.ViewLocation = Center - Frame.TransformVector(Kind == 0 ? A : Rim).GetSafeNormal() * 100.f;
				Context.ViewRotation = (Center - Context.ViewLocation).Rotation();
				Context.PickRayDir = (Center - Context.ViewLocation).GetSafeNormal();
				if (!TestTrue(TEXT("Moving-parent action begins"),
				              F.Session->TryBeginContinuousAction(Action, Context)))
					return false;
				FVector2D Direction(1, 0);
				if (Kind != 0)
				{
					const auto Tangent = Frame.TransformVector(FVector::CrossProduct(A, Rim));
					Direction =
					    FVector2D(FVector::DotProduct(Tangent, Context.ViewRotation.RotateVector(FVector::RightVector)),
					              -FVector::DotProduct(Tangent, Context.ViewRotation.RotateVector(FVector::UpVector)))
					        .GetSafeNormal();
				}
				for (int32 Step = 0; Step < Fps; ++Step)
				{
					F.Base->SetWorldLocation(FVector(.01f * Step, .02f * Step, .005f * Step));
					F.Base->SetWorldRotation(FRotator(0, 10.f * Step / Fps, 0));
					FDIVEInteractionUpdate Update;
					Update.ViewLocation = Context.ViewLocation;
					Update.ViewRotation = Context.ViewRotation;
					Update.PickRayDir = Step % 2 ? FVector(1, 1, 1).GetSafeNormal() : Context.PickRayDir;
					Update.ScreenDelta = Direction * (60.f / Fps);
					Update.DeltaTime = 1.f / Fps;
					F.Session->UpdateActiveInteraction(Update);
				}
				if (Kind == 0)
					TestTrue(TEXT("Linear retains 6 local cm despite changed projection/parent"),
					         F.Part->GetRelativeLocation().Equals(A * 6.f, .002f));
				else
					TestTrue(TEXT("Rotary/Threaded retain 15 degrees despite changed projection/parent"),
					         F.Part->GetRelativeRotation().Quaternion().Equals(FQuat(A, FMath::DegreesToRadians(15.f)),
					                                                           .002f));
				const auto ExternalParentPose = F.Base->GetComponentTransform();
				F.Player->HandlePrimaryActionCanceled();
				TestTrue(TEXT("Cancel restores only the driven control baseline"),
				         F.Part->GetRelativeTransform().Equals(Baseline, .002f));
				TestTrue(TEXT("Cancel preserves external parent movement"),
				         F.Base->GetComponentTransform().Equals(ExternalParentPose, .002f));
			}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEExplicitHostView, "DIVE.UI.ExplicitHostViewIsolation",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEExplicitHostView::RunTest(const FString &)
{
	FPresentationFixture A, B;
	if (!A.Session || !B.Session || !A.Session->IsSessionActive() || !B.Session->IsSessionActive())
		return false;
	B.Session->EndSession();
	if (!TestTrue(TEXT("Both local players inspect the same device"),
	              A.Device->RequestInspection(B.PC, FDIVESessionParams())))
		return false;
	auto *RigA = A.Session->GetActiveCameraRig();
	auto *RigB = B.Session->GetActiveCameraRig();
	if (!RigA || !RigB)
		return false;
	RigA->SetActorLocation(FVector(100, 200, 300));
	RigA->SetActorRotation(FRotator(5, 30, 10));
	RigB->SetActorLocation(FVector(-100, -200, 500));
	RigB->SetActorRotation(FRotator(-5, 170, -10));
	const auto Pick = FDIVEFocusTarget::FromPrimitive(A.Part);
	const auto CA = A.Device->MakeHostActionContext(A.Session->GetActionHost(A.Device), Pick, A.Part->GetFName());
	const auto CB = A.Device->MakeHostActionContext(B.Session->GetActionHost(A.Device), Pick, A.Part->GetFName());
	TestTrue(TEXT("Player A receives only its own camera"), CA.ViewLocation.Equals(RigA->GetActorLocation()));
	TestTrue(TEXT("Player B receives only its own camera"), CB.ViewLocation.Equals(RigB->GetActorLocation()));
	TestTrue(TEXT("No-hit pointer ray uses the scoped camera orientation"),
	         CB.PickRayDir.Equals(RigB->GetActorForwardVector(), .001f));
	const auto Headless = A.Device->MakeActionContext(Pick, A.Part->GetFName(), {}, FHitResult(), NAME_None, true,
	                                                  FVector(7, 8, 9), FRotator(0, 90, 0));
	TestTrue(TEXT("Headless view stays explicit while two monitor sessions exist"),
	         Headless.ViewLocation.Equals(FVector(7, 8, 9)));
	TestTrue(TEXT("Headless fallback ray follows its supplied view"),
	         Headless.PickRayDir.Equals(FVector::RightVector, .001f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEFocusLossCancellation, "DIVE.UI.OwnerFocusAndApplicationCancel",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEFocusLossCancellation::RunTest(const FString &)
{
	FPresentationFixture A, B;
	if (!A.Session || !B.Session || !A.Session->IsSessionActive() || !B.Session->IsSessionActive())
		return false;
	const auto CA =
	    A.Device->MakeHostActionContext(A.Session->GetActionHost(A.Device), FDIVEFocusTarget::FromPrimitive(A.Part),
	                                    A.Part->GetFName(), {}, FHitResult(), A.Device->Bindings[0].BindingId);
	const auto CB =
	    B.Device->MakeHostActionContext(B.Session->GetActionHost(B.Device), FDIVEFocusTarget::FromPrimitive(B.Part),
	                                    B.Part->GetFName(), {}, FHitResult(), B.Device->Bindings[0].BindingId);
	auto *AA = CastChecked<UDIVEContinuousDeviceAction>(A.Device->Bindings[0].Actions[0]);
	auto *AB = CastChecked<UDIVEContinuousDeviceAction>(B.Device->Bindings[0].Actions[0]);
	auto &Slate = FSlateApplication::Get();
	const int32 UserA = Slate.GetUserIndexForController(A.Local->GetControllerId());
	const int32 UserB = Slate.GetUserIndexForController(B.Local->GetControllerId());
	const bool CreatedA = !Slate.GetUser(UserA).IsValid(), CreatedB = !Slate.GetUser(UserB).IsValid();
	for (int32 User : {UserA, UserB})
	{
		// Slate creates hardware users on first input, as it does for a real second controller.
		const FKeyEvent Connect(EKeys::F12, FModifierKeysState(), User, false, 0, 0);
		Slate.ProcessKeyDownEvent(Connect);
		Slate.ProcessKeyUpEvent(Connect);
	}
	if (!TestTrue(TEXT("Both hardware Slate users are registered"),
	              Slate.GetUser(UserA).IsValid() && Slate.GetUser(UserB).IsValid()))
		return false;
	ON_SCOPE_EXIT
	{
		if (CreatedB)
			Slate.UnregisterUser(UserB);
		if (CreatedA)
			Slate.UnregisterUser(UserA);
	};
	Slate.SetUserFocusToGameViewport(UserA);
	Slate.SetUserFocusToGameViewport(UserB);
	TestTrue(TEXT("Owner A gesture starts"), A.Session->TryBeginContinuousAction(AA, CA));
	TestTrue(TEXT("Owner B gesture starts independently"), B.Session->TryBeginContinuousAction(AB, CB));
	auto *Search = A.Presenter->OutlinerWidget->GetWidgetFromName(TEXT("PartSearch"));
	Slate.SetUserFocus(UserA, Search->TakeWidget(), EFocusCause::SetDirectly);
	TestFalse(TEXT("Owner-local UI focus loss cancels A"), A.Session->IsSessionGestureActive());
	TestTrue(TEXT("Other local player's gesture remains owned"), B.Session->IsSessionGestureActive());
	FCoreDelegates::ApplicationWillDeactivateDelegate.Broadcast();
	TestFalse(TEXT("Application deactivation cancels remaining local gestures"), B.Session->IsSessionGestureActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEScreenAndRayMotion, "DIVE.UI.ScreenSampleRebaseAndRayOnlyMotion",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEScreenAndRayMotion::RunTest(const FString &)
{
	for (int32 Kind = 0; Kind < 3; ++Kind)
	{
		FPresentationFixture F;
		if (!F.Session || !F.Session->IsSessionActive())
			return false;
		F.Session->EndSession();
		F.Device->UnregisterDevice();
		F.Base->SetWorldScale3D(FVector(2, 1, 1));
		UDIVEContinuousDeviceAction *Action;
		if (Kind == 0)
		{
			auto *Linear = NewObject<UDIVELinearDriveAction>(F.Device);
			Linear->Axis = EDIVEDriveAxis::X;
			Linear->bLimitTravel = false;
			Action = Linear;
		}
		else if (Kind == 1)
		{
			auto *Rotary = NewObject<UDIVERotaryDriveAction>(F.Device);
			Rotary->Axis = EDIVEDriveAxis::Y;
			Rotary->bLimitAngle = false;
			Action = Rotary;
		}
		else
		{
			auto *Threaded = NewObject<UDIVEThreadedDriveAction>(F.Device);
			Threaded->Axis = EDIVEDriveAxis::Y;
			Action = Threaded;
		}
		F.Device->Bindings[0].Actions = {Action};
		if (!TestEqual(TEXT("Pointer source profile registers"), F.Device->RegisterDevice(), EDIVEActionReason::None))
			return false;
		F.Device->RequestInspection(F.PC, FDIVESessionParams());
		const auto Baseline = F.Part->GetRelativeTransform();
		auto Context =
		    F.Device->MakeHostActionContext(F.Session->GetActionHost(F.Device), FDIVEFocusTarget::FromPrimitive(F.Part),
		                                    F.Part->GetFName(), {}, FHitResult(), F.Device->Bindings[0].BindingId);
		const auto Center = F.Part->GetComponentLocation();
		Context.bHasViewSample = true;
		Context.ViewLocation = Center - FVector(0, 100, 0);
		Context.ViewRotation = FRotator(0, 90, 0);
		Context.PickHit.bBlockingHit = true;
		Context.PickHit.ImpactPoint = Center + F.Base->GetComponentTransform().TransformVector(FVector(2, 0, 0));
		Context.PickRayDir = (Context.PickHit.ImpactPoint - Context.ViewLocation).GetSafeNormal();
		if (!TestTrue(TEXT("Pointer source action begins"), F.Session->TryBeginContinuousAction(Action, Context)))
			return false;
		FDIVEInteractionUpdate Update;
		Update.ViewLocation = Context.ViewLocation;
		Update.ViewRotation = Context.ViewRotation;
		Update.PickRayDir = Context.PickRayDir;
		Update.bHasScreenSample = true;
		F.Session->UpdateActiveInteraction(Update);
		F.Base->AddWorldOffset(FVector(0, 0, 3));
		auto Point = [&](float Value) {
			const FVector Local =
			    Kind == 0 ? FVector(Value, 0, 0)
			              : FQuat(FVector::RightVector, FMath::DegreesToRadians(Value)).RotateVector(FVector(2, 0, 0));
			return F.Part->GetComponentLocation() + F.Base->GetComponentTransform().TransformVector(Local);
		};
		Update.PickRayDir = (Point(Kind == 0 ? 4.f : 10.f) - Update.ViewLocation).GetSafeNormal();
		F.Session->UpdateActiveInteraction(Update);
		TestTrue(TEXT("Zero mouse motion rebases projection without driving the control"),
		         F.Part->GetRelativeTransform().Equals(Baseline, .001f));
		Update.bHasScreenSample = false;
		Update.PickRayDir = (Point(Kind == 0 ? 5.f : 20.f) - Update.ViewLocation).GetSafeNormal();
		F.Session->UpdateActiveInteraction(Update);
		TestFalse(TEXT("Ray-only protocol still drives without a fabricated ScreenDelta"),
		          F.Part->GetRelativeTransform().Equals(Baseline, .001f));
		F.Player->HandlePrimaryActionCanceled();
		TestTrue(TEXT("Cancel restores either input source"), F.Part->GetRelativeTransform().Equals(Baseline, .001f));
	}
	return true;
}
#endif
