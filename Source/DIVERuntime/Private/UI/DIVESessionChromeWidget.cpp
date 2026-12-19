// Copyright (c) 2026. All Rights Reserved.

#include "UI/DIVESessionChromeWidget.h"

#include "Blueprint/WidgetTree.h"
#include "DIVEPlayerComponent.h"
#include "DIVEInspectableComponent.h"
#include "Actions/DIVEBuiltInActions.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "DIVEMonitorSession.h"
#include "Components/SizeBox.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "UI/DIVEPlayerViewport.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "UI/SharedUmgStyle.h"
#include "Widgets/Layout/Anchors.h"

UDIVESessionChromeWidget::UDIVESessionChromeWidget(const FObjectInitializer &ObjectInitializer)
    : Super(ObjectInitializer)
{
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UDIVESessionChromeWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	RebuildChrome();
}

void UDIVESessionChromeWidget::SetStyle(const FDIVESessionChromeStyle &InStyle)
{
	CachedStyle = InStyle;
	if (!ModePanel)
	{
		RebuildChrome();
		return;
	}
	ModePanel->SetPadding(FMargin(CachedStyle.PanelPadding));
	ModePanel->SetBrushColor(CachedStyle.PanelBackground);
	if (PanelOutline)
		PanelOutline->SetBrush(SharedUmgStyle::MakeFlatColorBrush(CachedStyle.PanelBorder, ESlateBrushDrawType::Image));
	ModeLabel->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), CachedStyle.ModeFontSize));
	ModeLabel->SetColorAndOpacity(ResolveModeTextColor(CachedMode));
	ModeVerb->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	ModeVerb->SetColorAndOpacity(CachedStyle.HintText);
	ModeHint->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	ModeHint->SetColorAndOpacity(CachedStyle.HintText);
	RefreshHints();
	if (auto *ChromeSlot = Cast<UCanvasPanelSlot>(RootCanvas->GetChildAt(0)->Slot))
		ChromeSlot->SetPosition(FVector2D(-CachedStyle.Margin, CachedStyle.Margin));
	if (Feedback)
		Feedback->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	for (auto *Text : {GestureHint.Get(), SelectionText.Get(), BackendText.Get()})
		if (Text)
			Text->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	RefreshVerb();
}

void UDIVESessionChromeWidget::SetInteractionMode(EDIVESessionInteractionMode InMode)
{
	if (CachedMode != InMode)
		SetFeedback(FText::GetEmpty());
	CachedMode = InMode;

	if (ModeLabel)
	{
		ModeLabel->SetText(ResolveModeLabel(InMode));
		ModeLabel->SetColorAndOpacity(ResolveModeTextColor(InMode));
	}

	TArray<UWidget *> Children;
	WidgetTree->GetAllWidgets(Children);
	for (auto *Child : Children)
		if (auto *Label = Cast<UTextBlock>(Child))
			if (Cast<UButton>(Label->GetParent()))
				Label->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	RefreshVerb();
}

FText UDIVESessionChromeWidget::ResolveModeLabel(EDIVESessionInteractionMode InMode) const
{
	switch (InMode)
	{
	case EDIVESessionInteractionMode::Physical:
		return NSLOCTEXT("DIVE", "SessionModePhysical", "Физика");
	case EDIVESessionInteractionMode::Interact:
	default:
		return NSLOCTEXT("DIVE", "SessionModeInteract", "Воздействие");
	}
}

FText UDIVESessionChromeWidget::ResolveModeVerb(EDIVESessionInteractionMode InMode) const
{
	switch (InMode)
	{
	case EDIVESessionInteractionMode::Physical:
		return NSLOCTEXT("DIVE", "SessionVerbPhysical", "взять деталь");
	case EDIVESessionInteractionMode::Interact:
	default:
		return NSLOCTEXT("DIVE", "SessionVerbInteract", "действие под курсором");
	}
}

FLinearColor UDIVESessionChromeWidget::ResolveModeTextColor(EDIVESessionInteractionMode InMode) const
{
	return InMode == EDIVESessionInteractionMode::Physical ? CachedStyle.ModeText : CachedStyle.InteractModeText;
}

void UDIVESessionChromeWidget::RefreshVerb()
{
	if (ModeVerb)
	{
		const FText Extra =
		    CachedMode == EDIVESessionInteractionMode::Physical ? CachedStyle.PhysicalHint : CachedStyle.InteractHint;
		ModeVerb->SetText(Extra.IsEmpty() ? ResolveModeVerb(CachedMode) : Extra);
		ModeVerb->SetVisibility(ESlateVisibility::HitTestInvisible);
		ModeVerb->SetWrapTextAt(320.f);
	}
}

void UDIVESessionChromeWidget::RefreshHints()
{
	if (!ModeHint)
		return;
	TArray<FText> Hints;
	if (!CachedStyle.ModeSwitchHint.IsEmpty())
		Hints.Add(CachedStyle.ModeSwitchHint);
	if (!CachedStyle.ExitHint.IsEmpty())
		Hints.Add(CachedStyle.ExitHint);
	ModeHint->SetText(FText::Join(FText::FromString(TEXT(" | ")), Hints));
	ModeHint->SetWrapTextAt(320.f);
	ModeHint->SetVisibility(Hints.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UDIVESessionChromeWidget::RebuildChrome()
{
	if (!WidgetTree)
	{
		return;
	}

	WidgetTree->RootWidget = nullptr;
	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	RootCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = RootCanvas;

	ModePanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ModePanel"));
	ModePanel->SetPadding(FMargin(CachedStyle.PanelPadding));
	ModePanel->SetBrushColor(CachedStyle.PanelBackground);

	PanelOutline = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ModePanelOutline"));
	PanelOutline->SetPadding(FMargin(1.f));
	PanelOutline->SetBrush(SharedUmgStyle::MakeFlatColorBrush(CachedStyle.PanelBorder, ESlateBrushDrawType::Image));
	PanelOutline->SetContent(ModePanel);

	UVerticalBox *ContentBox =
	    WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ModeContent"));
	ModePanel->SetContent(ContentBox);

	ModeLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ModeLabel"));
	ModeLabel->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), CachedStyle.ModeFontSize));
	ModeLabel->SetText(ResolveModeLabel(CachedMode));
	ModeLabel->SetColorAndOpacity(ResolveModeTextColor(CachedMode));

	if (UVerticalBoxSlot *ModeSlot = ContentBox->AddChildToVerticalBox(ModeLabel))
	{
		ModeSlot->SetPadding(FMargin(0.f));
	}

	ModeVerb = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ModeVerb"));
	ModeVerb->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	const FText Extra =
	    CachedMode == EDIVESessionInteractionMode::Physical ? CachedStyle.PhysicalHint : CachedStyle.InteractHint;
	ModeVerb->SetText(Extra.IsEmpty() ? ResolveModeVerb(CachedMode) : Extra);
	ModeVerb->SetColorAndOpacity(CachedStyle.HintText);
	if (UVerticalBoxSlot *VerbSlot = ContentBox->AddChildToVerticalBox(ModeVerb))
	{
		VerbSlot->SetPadding(FMargin(0.f, 2.f, 0.f, 0.f));
	}

	ModeHint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ModeHint"));
	ModeHint->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	ModeHint->SetColorAndOpacity(CachedStyle.HintText);
	RefreshHints();

	if (UVerticalBoxSlot *HintSlot = ContentBox->AddChildToVerticalBox(ModeHint))
	{
		HintSlot->SetPadding(FMargin(0.f, 2.f, 0.f, 0.f));
	}

	Feedback = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Feedback"));
	Feedback->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	Feedback->SetColorAndOpacity(FLinearColor(1.f, 0.72f, 0.28f));
	Feedback->SetWrapTextAt(320.f);
	ContentBox->AddChildToVerticalBox(Feedback);
	SetFeedback(CachedFeedback);
	RefreshVerb();

	SelectionText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SelectionText"));
	SelectionText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	SelectionText->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
	ContentBox->AddChildToVerticalBox(SelectionText);
	BackendText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BackendText"));
	BackendText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	ContentBox->AddChildToVerticalBox(BackendText);
	GestureHint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("GestureHint"));
	GestureHint->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	GestureHint->SetWrapTextAt(320.f);
	ContentBox->AddChildToVerticalBox(GestureHint);
	auto AddCommand = [&](const TCHAR *Name, const FText &Text, const FName Function) {
		auto *Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), FName(Name));
		auto *Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Label->SetText(Text);
		Label->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
		Label->SetColorAndOpacity(FLinearColor(0.90f, 0.94f, 0.98f));
		Label->SetJustification(ETextJustify::Left);
		Button->SetContent(Label);
		// Flat, separated controls remain readable against both bright and dark scenes.
		FButtonStyle CommandStyle;
		CommandStyle.SetNormal(SharedUmgStyle::MakeFlatColorBrush(FLinearColor(0.055f, 0.095f, 0.14f), ESlateBrushDrawType::Image));
		CommandStyle.SetHovered(SharedUmgStyle::MakeFlatColorBrush(FLinearColor(0.10f, 0.22f, 0.32f), ESlateBrushDrawType::Image));
		CommandStyle.SetPressed(SharedUmgStyle::MakeFlatColorBrush(FLinearColor(0.08f, 0.32f, 0.44f), ESlateBrushDrawType::Image));
		CommandStyle.SetDisabled(SharedUmgStyle::MakeFlatColorBrush(FLinearColor(0.04f, 0.06f, 0.085f), ESlateBrushDrawType::Image));
		CommandStyle.SetNormalPadding(FMargin(10.f, 7.f));
		CommandStyle.SetPressedPadding(FMargin(10.f, 8.f, 10.f, 6.f));
		Button->SetStyle(CommandStyle);
		FScriptDelegate Delegate;
		Delegate.BindUFunction(this, Function);
		Button->OnClicked.Add(Delegate);
		if (auto *CommandSlot = ContentBox->AddChildToVerticalBox(Button))
			CommandSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
		if (Function == GET_FUNCTION_NAME_CHECKED(UDIVESessionChromeWidget, CancelGesture))
			CancelButton = Button;
	};
	AddCommand(TEXT("InteractCommand"), NSLOCTEXT("DIVE", "ChromeInteract", "Воздействие"),
	           GET_FUNCTION_NAME_CHECKED(UDIVESessionChromeWidget, SelectInteract));
	AddCommand(TEXT("PhysicalCommand"), NSLOCTEXT("DIVE", "ChromePhysical", "Физический захват"),
	           GET_FUNCTION_NAME_CHECKED(UDIVESessionChromeWidget, SelectPhysical));
	AddCommand(TEXT("CancelCommand"), NSLOCTEXT("DIVE", "ChromeCancel", "Отменить действие"),
	           GET_FUNCTION_NAME_CHECKED(UDIVESessionChromeWidget, CancelGesture));
	AddCommand(TEXT("ExitCommand"), NSLOCTEXT("DIVE", "ChromeExit", "Завершить осмотр"),
	           GET_FUNCTION_NAME_CHECKED(UDIVESessionChromeWidget, ExitSession));
	Bounds = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ChromeBounds"));
	auto *Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ChromeScroll"));
	Scroll->AddChild(PanelOutline);
	Bounds->SetContent(Scroll);
	if (UCanvasPanelSlot *PanelSlot = RootCanvas->AddChildToCanvas(Bounds))
	{
		PanelSlot->SetAnchors(FAnchors(1.f, 0.f, 1.f, 0.f));
		PanelSlot->SetAlignment(FVector2D(1.f, 0.f));
		PanelSlot->SetAutoSize(true);
		PanelSlot->SetPosition(FVector2D(-CachedStyle.Margin, CachedStyle.Margin));
	}
}

void UDIVESessionChromeWidget::SetFeedback(const FText &Text)
{
	CachedFeedback = Text;
	FeedbackExpiresAt = Text.IsEmpty() ? 0.0 : FPlatformTime::Seconds() + 8.0;
	if (auto *Session = UDIVEMonitorSession::ForController(GetOwningPlayer()))
	{
		FeedbackFocusTarget = Session->GetFocusedTarget().Primitive.Get();
		FeedbackSessionGeneration = Session->GetSessionGeneration();
	}
	if (Feedback)
	{
		Feedback->SetText(Text);
		Feedback->SetVisibility(Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void UDIVESessionChromeWidget::SetPlayerOwner(UDIVEPlayerComponent *Player)
{
	PlayerOwner = Player;
}
void UDIVESessionChromeWidget::SelectInteract()
{
	if (auto *P = PlayerOwner.Get())
		P->SetInteractionMode(EDIVESessionInteractionMode::Interact);
}
void UDIVESessionChromeWidget::SelectPhysical()
{
	if (auto *P = PlayerOwner.Get())
		P->SetInteractionMode(EDIVESessionInteractionMode::Physical);
}
void UDIVESessionChromeWidget::CancelGesture()
{
	if (auto *P = PlayerOwner.Get())
		P->HandlePrimaryActionCanceled();
}
void UDIVESessionChromeWidget::ExitSession()
{
	if (auto *P = PlayerOwner.Get())
		P->HandleExitSession();
}
void UDIVESessionChromeWidget::NativeTick(const FGeometry &Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (FeedbackExpiresAt > 0.0 && FPlatformTime::Seconds() >= FeedbackExpiresAt)
		SetFeedback(FText::GetEmpty());
	const auto View = DIVEPlayerViewport::Get(GetOwningPlayer()).Size /
	                  FMath::Max(.01f, UWidgetLayoutLibrary::GetViewportScale(this));
	const float Width = FMath::Max(1.f, FMath::Min(320.f, View.X - 2.f * CachedStyle.Margin));
	if (Bounds)
	{
		Bounds->SetWidthOverride(Width);
		Bounds->SetMaxDesiredHeight(FMath::Max(1.f, View.Y - 2.f * CachedStyle.Margin));
	}
	for (auto *Text :
	     {ModeVerb.Get(), ModeHint.Get(), Feedback.Get(), GestureHint.Get(), SelectionText.Get(), BackendText.Get()})
		if (Text)
			Text->SetWrapTextAt(FMath::Max(1.f, Width - 2.f * CachedStyle.PanelPadding - 2.f));
	auto *Player = PlayerOwner.Get();
	auto *Session = UDIVEMonitorSession::ForController(GetOwningPlayer());
	if (Session && !CachedFeedback.IsEmpty() &&
	    (Session->GetSessionGeneration() != FeedbackSessionGeneration ||
	     Session->GetFocusedTarget().Primitive.Get() != FeedbackFocusTarget.Get()))
		SetFeedback(FText::GetEmpty());
	auto *Execution = Session ? Session->GetActiveActionExecution() : nullptr;
	auto *Action = Execution ? Execution->GetAction() : nullptr;
	auto *Target = Execution ? Execution->GetContext().Target.Get()
	                         : (Session ? Session->GetFocusedTarget().Primitive.Get() : nullptr);
	if (SelectionText)
	{
		const FText TargetLabel =
		    Session && Session->GetActiveInspectable()
		        ? Session->GetActiveInspectable()->ResolvePresentationName(Target ? Target->GetFName() : NAME_None)
		        : NSLOCTEXT("DIVE", "NoDeviceSelection", "Выберите прибор");
		SelectionText->SetText(Action ? FText::Format(NSLOCTEXT("DIVE", "TargetAction", "{0} · {1}"), TargetLabel,
		                                              Action->GetResolvedDisplayName())
		                              : TargetLabel);
	}
	if (BackendText)
	{
		auto *Provider = Player ? Player->GetPhysicalDriveProvider() : nullptr;
		const bool Missing = !Provider || !Provider->HasPhysicalBackend();
		BackendText->SetVisibility(CachedMode == EDIVESessionInteractionMode::Physical && Missing
		                              ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		BackendText->SetText(
		    Provider && Provider->HasPhysicalBackend()
		        ? NSLOCTEXT("DIVE", "BackendPresent", "Адаптер физического захвата подключён")
		        : NSLOCTEXT("DIVE", "BackendUnavailable", "Физический захват сейчас недоступен"));
	}
	const bool Active = Session && Session->IsSessionGestureActive();
	if (CancelButton)
		CancelButton->SetIsEnabled(Active);
	if (GestureHint)
	{
		FText Hint;
		if (Active)
		{
			const FText Input = CachedStyle.PrimaryActionHint.IsEmpty()
			                        ? NSLOCTEXT("DIVE", "PrimarySemantic", "Основное действие")
			                        : CachedStyle.PrimaryActionHint;
			Hint = FText::Format(Session->IsGestureLatched()
			                         ? NSLOCTEXT("DIVE", "LatchedHint", "{0}: нажмите повторно для завершения.")
			                         : NSLOCTEXT("DIVE", "HeldHint", "{0}: отпустите для завершения."),
			                     Input);
			FVector2D Direction = FVector2D::ZeroVector;
			if (auto *Polar = Cast<UDIVEPolarDriveAction>(Action))
				Direction = Polar->GetScreenDragDirection();
			if (auto *Threaded = Cast<UDIVEThreadedDriveAction>(Action))
				if (!Threaded->bPositiveDeltaLoosens)
					Direction *= -1.f;
			if (auto *Linear = Cast<UDIVELinearDriveAction>(Action))
				Direction = Linear->GetScreenDragDirection();
			if (!Direction.IsNearlyZero())
			{
				const FText Arrow =
				    FMath::Abs(Direction.X) > FMath::Abs(Direction.Y)
				        ? (Direction.X > 0 ? FText::FromString(TEXT("→")) : FText::FromString(TEXT("←")))
				        : (Direction.Y > 0 ? FText::FromString(TEXT("↓")) : FText::FromString(TEXT("↑")));
				Hint = FText::Format(
				    NSLOCTEXT("DIVE", "DirectionHint", "{0} Увеличение значения: {1}. Отмена возвращает начало жеста."),
				    Hint, Arrow);
			}
		}
		GestureHint->SetText(Hint);
	}
}

bool UDIVESessionChromeWidget::IsCursorOverPanel() const
{
	if (!Bounds || !IsInViewport() || !FSlateApplication::IsInitialized())
		return false;
	auto Widget = Bounds->GetCachedWidget();
	if (!Widget.IsValid())
		return false;
	const auto Path = FSlateApplication::Get().LocateWindowUnderMouse(
	    FSlateApplication::Get().GetCursorPos(), FSlateApplication::Get().GetInteractiveTopLevelWindows(), false);
	return Path.ContainsWidget(Widget.Get());
}
