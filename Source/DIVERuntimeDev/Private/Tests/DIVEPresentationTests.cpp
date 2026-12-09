#include "Misc/AutomationTest.h"
#include "Tests/DIVEActionValueSinkTestTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Layout/WidgetPath.h"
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
#include "Widgets/Text/STextBlock.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/GameViewportClient.h"
#include "Misc/Parse.h"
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
	const FKeyEvent Down(EKeys::Down, FModifierKeysState(), 0, false, 0, 0);
	TestTrue(TEXT("Keyboard navigation consumed by UI"),
	         UI->TakeWidget()->OnKeyDown(FGeometry(), Down).IsEventHandled());
	TestFalse(TEXT("Navigation does not begin a world gesture"), F.Session->IsSessionGestureActive());
	const FKeyEvent Escape(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0);
	UI->TakeWidget()->OnKeyDown(FGeometry(), Escape);
	TestEqual(TEXT("Clearing search restores the full projection"), List->GetListItems().Num(), Before + 1);
	TestTrue(TEXT("New part remains registered"),
	         F.Device->GetRuntimeState()->GetTopology()->FindPart(Added) != nullptr);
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
			Scroll->ScrollToEnd();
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
#endif
