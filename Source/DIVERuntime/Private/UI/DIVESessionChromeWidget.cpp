// Copyright (c) 2026. All Rights Reserved.

#include "UI/DIVESessionChromeWidget.h"

#include "Blueprint/WidgetTree.h"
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
	SetVisibility(ESlateVisibility::HitTestInvisible);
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
	if (auto *Outline = Cast<UBorder>(RootCanvas->GetChildAt(0)))
		Outline->SetBrush(SharedUmgStyle::MakeFlatColorBrush(CachedStyle.PanelBorder, ESlateBrushDrawType::Image));
	ModeLabel->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), CachedStyle.ModeFontSize));
	ModeLabel->SetColorAndOpacity(ResolveModeTextColor(CachedMode));
	ModeVerb->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	ModeVerb->SetColorAndOpacity(CachedStyle.HintText);
	ModeHint->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	ModeHint->SetColorAndOpacity(CachedStyle.HintText);
	TArray<FText> Hints;
	if (!CachedStyle.ModeSwitchHint.IsEmpty())
		Hints.Add(CachedStyle.ModeSwitchHint);
	if (!CachedStyle.ExitHint.IsEmpty())
		Hints.Add(CachedStyle.ExitHint);
	ModeHint->SetText(FText::Join(FText::FromString(TEXT(" | ")), Hints));
	ModeHint->SetVisibility(Hints.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	if (auto *ChromeSlot = Cast<UCanvasPanelSlot>(RootCanvas->GetChildAt(0)->Slot))
		ChromeSlot->SetPosition(FVector2D(-CachedStyle.Margin, CachedStyle.Margin));
	if (Feedback)
		Feedback->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.HintFontSize));
	RefreshVerb();
}

void UDIVESessionChromeWidget::SetInteractionMode(EDIVESessionInteractionMode InMode)
{
	CachedMode = InMode;

	if (ModeLabel)
	{
		ModeLabel->SetText(ResolveModeLabel(InMode));
		ModeLabel->SetColorAndOpacity(ResolveModeTextColor(InMode));
	}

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
		if (ModeHint)
			ModeHint->SetWrapTextAt(320.f);
	}
}

void UDIVESessionChromeWidget::RebuildChrome()
{
	if (!WidgetTree)
	{
		return;
	}

	WidgetTree->RootWidget = nullptr;
	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	RootCanvas->SetVisibility(ESlateVisibility::HitTestInvisible);
	WidgetTree->RootWidget = RootCanvas;

	ModePanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ModePanel"));
	ModePanel->SetPadding(FMargin(CachedStyle.PanelPadding));
	ModePanel->SetBrushColor(CachedStyle.PanelBackground);

	UBorder *PanelOutline = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ModePanelOutline"));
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
	const FText Hints =
	    FText::Join(FText::FromString(TEXT(" | ")), TArray<FText>{CachedStyle.ModeSwitchHint, CachedStyle.ExitHint});
	const bool bHasHint = !CachedStyle.ModeSwitchHint.IsEmpty() || !CachedStyle.ExitHint.IsEmpty();
	ModeHint->SetText(Hints);
	ModeHint->SetColorAndOpacity(CachedStyle.HintText);
	ModeHint->SetVisibility(bHasHint ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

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

	if (UCanvasPanelSlot *PanelSlot = RootCanvas->AddChildToCanvas(PanelOutline))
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
	if (Feedback)
	{
		Feedback->SetText(Text);
		Feedback->SetVisibility(Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}
