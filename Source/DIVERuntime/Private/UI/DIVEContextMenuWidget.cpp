// Copyright (c) 2026. All Rights Reserved.

#include "UI/DIVEContextMenuWidget.h"
#include "UI/DIVEPlayerViewport.h"

#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Widgets/Layout/Anchors.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/ScrollBox.h"
#include "UI/DIVEPresentationText.h"
#include "Components/VerticalBoxSlot.h"
#include "DIVEDeviceAction.h"
#include "InputCoreTypes.h"
#include "UI/SharedUmgStyle.h"

namespace
{
constexpr ESlateBrushDrawType::Type kDiveFlatBrushDrawAs = ESlateBrushDrawType::Image;

FSlateBrush MakeDiveFlatColorBrush(const FLinearColor &Color)
{
	return SharedUmgStyle::MakeFlatColorBrush(Color, kDiveFlatBrushDrawAs);
}

float GetViewportScaleSafe(const UObject *WorldContextObject)
{
	const float Scale = WorldContextObject ? UWidgetLayoutLibrary::GetViewportScale(WorldContextObject) : 1.f;
	return Scale > KINDA_SMALL_NUMBER ? Scale : 1.f;
}

float SnapSlateUnitsToPhysicalPixel(float Value, float ViewportScale)
{
	return FMath::RoundToFloat(Value * ViewportScale) / ViewportScale;
}

float OnePhysicalPixelInSlateUnits(float ViewportScale)
{
	return 1.f / ViewportScale;
}

FVector2D PixelToSlate(const FVector2D Pixel, const float ViewportScale)
{
	return Pixel / ViewportScale;
}

FButtonStyle MakeRowButtonStyle(const FDIVEContextMenuStyle &Style)
{
	FButtonStyle ButtonStyle;
	ButtonStyle.Normal = MakeDiveFlatColorBrush(FLinearColor::Transparent);
	ButtonStyle.Hovered = MakeDiveFlatColorBrush(Style.RowHoverBackground);
	ButtonStyle.Pressed = MakeDiveFlatColorBrush(Style.RowPressedBackground);
	ButtonStyle.Disabled = MakeDiveFlatColorBrush(FLinearColor::Transparent);
	ButtonStyle.NormalPadding = FMargin(Style.RowHorizontalPadding, 0.f);
	ButtonStyle.PressedPadding = FMargin(Style.RowHorizontalPadding, 0.f);
	return ButtonStyle;
}

FButtonStyle MakeTransparentDismissButtonStyle()
{
	FButtonStyle ButtonStyle;
	const FSlateBrush TransparentBrush = MakeDiveFlatColorBrush(FLinearColor::Transparent);
	ButtonStyle.Normal = TransparentBrush;
	ButtonStyle.Hovered = TransparentBrush;
	ButtonStyle.Pressed = TransparentBrush;
	ButtonStyle.Disabled = TransparentBrush;
	ButtonStyle.NormalPadding = FMargin(0.f);
	ButtonStyle.PressedPadding = FMargin(0.f);
	return ButtonStyle;
}

FName ResolveDiveMenuTypefaceName(EDIVEContextMenuTypeface Typeface)
{
	switch (Typeface)
	{
	case EDIVEContextMenuTypeface::Bold:
		return FName(TEXT("Bold"));
	case EDIVEContextMenuTypeface::Light:
		return FName(TEXT("Light"));
	default:
		return FName(TEXT("Regular"));
	}
}

FText FormatRowLabel(const FText &DisplayName, const bool bChecked)
{
	if (!bChecked)
	{
		return DisplayName;
	}

	return FText::Format(NSLOCTEXT("DIVE", "ContextMenuCheckedRow", "✓ {0}"), DisplayName);
}

} // namespace

UDIVEContextMenuWidget::UDIVEContextMenuWidget(const FObjectInitializer &ObjectInitializer) : Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

void UDIVEContextMenuActionButton::HandleClicked()
{
	if (UDIVEContextMenuWidget *Menu = OwnerWidget.Get())
	{
		Menu->HandleEntryClicked(Action, TargetKey, BindingId);
	}
}

void UDIVEContextMenuWidget::HandleDismissCaptureClicked()
{
	OnDismissed.Broadcast();
}

void UDIVEContextMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (!WidgetTree)
	{
		return;
	}

	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	DismissCapture = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("DismissCapture"));
	DismissCapture->SetStyle(MakeTransparentDismissButtonStyle());
	DismissCapture->OnClicked.AddDynamic(this, &UDIVEContextMenuWidget::HandleDismissCaptureClicked);

	OuterFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("OuterFrame"));
	PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PanelBorder"));
	PanelSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PanelSize"));
	EntryList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("EntryList"));
	EntryScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("EntryScroll"));
	EntryScroll->AddChild(EntryList);
	PanelSize->AddChild(EntryScroll);
	PanelBorder->AddChild(PanelSize);
	OuterFrame->AddChild(PanelBorder);

	if (UCanvasPanelSlot *DismissSlot = RootCanvas->AddChildToCanvas(DismissCapture))
	{
		DismissSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		DismissSlot->SetOffsets(FMargin(0.f));
		DismissSlot->SetAlignment(FVector2D(0.f, 0.f));
	}

	if (UCanvasPanelSlot *PanelSlot = RootCanvas->AddChildToCanvas(OuterFrame))
	{
		PanelSlot->SetAutoSize(true);
		PanelSlot->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
		PanelSlot->SetAlignment(FVector2D(0.f, 0.f));
	}
}

void UDIVEContextMenuWidget::FocusInitialEntry()
{
	for (const auto &Entry : ActionButtons)
		if (auto *Button = Entry.Get(); Button && Button->GetIsEnabled())
		{
			Button->SetUserFocus(GetOwningPlayer());
			EntryScroll->ScrollWidgetIntoView(Button, false, EDescendantScrollDestination::IntoView);
			return;
		}
	SetUserFocus(GetOwningPlayer());
}
FReply UDIVEContextMenuWidget::NativeOnPreviewKeyDown(const FGeometry &Geometry, const FKeyEvent &Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape)
	{
		OnDismissed.Broadcast();
		return FReply::Handled();
	}
	if (Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::Tab || Key == EKeys::Home || Key == EKeys::End)
	{
		const int32 Count = ActionButtons.Num();
		int32 Current = INDEX_NONE;
		for (int32 I = 0; I < Count; ++I)
			if (ActionButtons[I] && ActionButtons[I]->HasUserFocus(GetOwningPlayer()))
				Current = I;
		const int32 Step =
		    (Key == EKeys::Up || (Key == EKeys::Tab && Event.IsShiftDown()) || Key == EKeys::End) ? -1 : 1;
		if (Key == EKeys::Home || Key == EKeys::End)
			Current = INDEX_NONE;
		int32 Next = Current == INDEX_NONE ? (Step > 0 ? 0 : Count - 1) : (Current + Step + Count) % Count;
		for (int32 Attempt = 0; Attempt < Count; ++Attempt, Next = (Next + Step + Count) % Count)
			if (auto *Button = ActionButtons[Next].Get(); Button && Button->GetIsEnabled())
			{
				EntryScroll->ScrollWidgetIntoView(Button, false, EDescendantScrollDestination::IntoView);
				return FReply::Handled().SetUserFocus(Button->TakeWidget());
			}
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

FReply UDIVEContextMenuWidget::NativeOnKeyDown(const FGeometry &InGeometry, const FKeyEvent &InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		OnDismissed.Broadcast();
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply UDIVEContextMenuWidget::NativeOnPreviewMouseButtonDown(const FGeometry &InGeometry,
                                                              const FPointerEvent &InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton().IsValid() && OuterFrame)
	{
		const FVector2D ScreenPosition = InMouseEvent.GetScreenSpacePosition();
		const FGeometry PanelGeometry = OuterFrame->GetCachedGeometry();
		if (!PanelGeometry.IsUnderLocation(ScreenPosition))
		{
			OnDismissed.Broadcast();
			return FReply::Handled();
		}
	}

	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

void UDIVEContextMenuWidget::UpdateDismissCaptureSize()
{
	if (!DismissCapture)
	{
		return;
	}

	// Stretch-fill the root canvas (slate viewport). Do not assign GetViewportSize pixels —
	// those are a different space from CanvasPanelSlot at DPI ≠ 1.
	if (UCanvasPanelSlot *DismissSlot = Cast<UCanvasPanelSlot>(DismissCapture->Slot))
	{
		DismissSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		DismissSlot->SetOffsets(FMargin(0.f));
	}
}

void UDIVEContextMenuWidget::ApplyMenuSlotPosition()
{
	if (!OuterFrame || !OuterFrame->Slot)
	{
		return;
	}

	UCanvasPanelSlot *PanelSlot = Cast<UCanvasPanelSlot>(OuterFrame->Slot);
	if (!PanelSlot)
	{
		return;
	}

	const FVector2D Size = DIVEPlayerViewport::Get(GetOwningPlayer()).Size / GetViewportScaleSafe(this);
	if (PanelSize && (bLayoutDirty || !LayoutViewport.Equals(Size)))
	{
		LayoutViewport = Size;
		bLayoutDirty = false;
		PanelSize->SetWidthOverride(
		    FMath::Max(1.f, FMath::Min(CachedStyle.MenuWidth, Size.X - 12.f - CachedStyle.PanelPadding * 2.f - 2.f)));
		PanelSize->SetMaxDesiredHeight(FMath::Max(1.f, Size.Y - 12.f - CachedStyle.PanelPadding * 2.f - 2.f));
		for (const auto &Label : ReasonLabels)
			if (Label)
				Label->SetWrapTextAt(FMath::Max(
				    1.f, FMath::Min(CachedStyle.MenuWidth, Size.X - 12.f - CachedStyle.PanelPadding * 2.f - 2.f) -
				             CachedStyle.RowHorizontalPadding * 2.f));
		ForceLayoutPrepass();
	}
	const float ViewportScale = GetViewportScaleSafe(this);
	const FVector2D SlatePosition = ClampPositionToViewport(
	    PixelToSlate(CachedScreenPosition - DIVEPlayerViewport::Get(GetOwningPlayer()).Origin, ViewportScale));
	PanelSlot->SetPosition(FVector2D(SnapSlateUnitsToPhysicalPixel(SlatePosition.X, ViewportScale),
	                                 SnapSlateUnitsToPhysicalPixel(SlatePosition.Y, ViewportScale)));
}

void UDIVEContextMenuWidget::SetStyle(const FDIVEContextMenuStyle &InStyle)
{
	CachedStyle = InStyle;
	bLayoutDirty = true;
	RebuildList();
}

void UDIVEContextMenuWidget::SetEntries(const TArray<FDIVEContextMenuEntry> &Entries)
{
	const float Offset = EntryScroll ? EntryScroll->GetScrollOffset() : 0.f;
	UDIVEDeviceAction *FocusedAction = nullptr;
	FName FocusedTarget, FocusedBinding;
	bool HadEntryFocus = false;
	TArray<UWidget *> Widgets;
	if (WidgetTree)
		WidgetTree->GetAllWidgets(Widgets);
	for (auto *Widget : Widgets)
		if (auto *Button = Cast<UDIVEContextMenuActionButton>(Widget);
		    Button && Button->HasUserFocus(GetOwningPlayer()))
		{
			HadEntryFocus = true;
			FocusedAction = Button->Action;
			FocusedTarget = Button->TargetKey;
			FocusedBinding = Button->BindingId;
			break;
		}
	CachedEntries = Entries;
	bLayoutDirty = true;
	RebuildList();
	if (EntryScroll)
		EntryScroll->SetScrollOffset(Offset);
	if (HadEntryFocus)
	{
		Widgets.Reset();
		WidgetTree->GetAllWidgets(Widgets);
		for (auto *Widget : Widgets)
			if (auto *Button = Cast<UDIVEContextMenuActionButton>(Widget);
			    Button && Button->GetIsEnabled() && Button->Action == FocusedAction &&
			    Button->TargetKey == FocusedTarget && Button->BindingId == FocusedBinding)
			{
				Button->SetUserFocus(GetOwningPlayer());
				return;
			}
		// The focused operation disappeared or became disabled; retain menu ownership.
		SetUserFocus(GetOwningPlayer());
	}
}

void UDIVEContextMenuWidget::SetScreenPosition(const FVector2D &InScreenPosition)
{
	CachedScreenPosition = InScreenPosition;
	UpdateDismissCaptureSize();
	ForceLayoutPrepass();
	ApplyMenuSlotPosition();
}

float UDIVEContextMenuWidget::GetSectionDividerHeight(const FText &Header) const
{
	const float ViewportScale = GetViewportScaleSafe(this);
	const float SectionSpacing = SnapSlateUnitsToPhysicalPixel(CachedStyle.SectionSpacing, ViewportScale);
	const float SeparatorHeight = OnePhysicalPixelInSlateUnits(ViewportScale);
	float Height = SectionSpacing * 2.f + SeparatorHeight;
	if (!Header.IsEmpty())
	{
		Height += SnapSlateUnitsToPhysicalPixel(CachedStyle.SectionHeaderHeight, ViewportScale);
	}
	return Height;
}

FVector2D UDIVEContextMenuWidget::ClampPositionToViewport(const FVector2D &SlatePosition) const
{
	const float ViewportScale = GetViewportScaleSafe(this);
	const FVector2D ViewportSlate = PixelToSlate(DIVEPlayerViewport::Get(GetOwningPlayer()).Size, ViewportScale);

	const float Margin = 6.f;
	if (!OuterFrame)
		return FVector2D::ZeroVector;
	const FVector2D MenuSize = OuterFrame->GetDesiredSize();

	const float MaxX = FMath::Max(Margin, ViewportSlate.X - MenuSize.X - Margin);
	const float MaxY = FMath::Max(Margin, ViewportSlate.Y - MenuSize.Y - Margin);

	const FVector2D ClampedPosition(FMath::Clamp(SlatePosition.X, Margin, MaxX),
	                                FMath::Clamp(SlatePosition.Y, Margin, MaxY));

	return FVector2D(SnapSlateUnitsToPhysicalPixel(ClampedPosition.X, ViewportScale),
	                 SnapSlateUnitsToPhysicalPixel(ClampedPosition.Y, ViewportScale));
}

FSlateFontInfo UDIVEContextMenuWidget::ResolveRowFont() const
{
	return SharedUmgStyle::ResolveMenuFont(CachedStyle.RowFont, ResolveDiveMenuTypefaceName(CachedStyle.RowTypeface),
	                                       CachedStyle.RowFontSize, 24);
}

FSlateFontInfo UDIVEContextMenuWidget::ResolveSectionHeaderFont() const
{
	return SharedUmgStyle::ResolveMenuFont(CachedStyle.RowFont, ResolveDiveMenuTypefaceName(CachedStyle.RowTypeface),
	                                       CachedStyle.SectionHeaderFontSize, 24);
}

void UDIVEContextMenuWidget::HandleEntryClicked(UDIVEDeviceAction *Action, FName TargetKey, FName BindingId)
{
	if (Action)
	{
		OnEntrySelected.Broadcast(Action, TargetKey, BindingId);
	}
}

void UDIVEContextMenuWidget::AddSectionDivider(const FText &Header)
{
	if (!EntryList || !WidgetTree)
	{
		return;
	}

	const float ViewportScale = GetViewportScaleSafe(this);
	const float SectionSpacing = SnapSlateUnitsToPhysicalPixel(CachedStyle.SectionSpacing, ViewportScale);
	const float SeparatorHeight = OnePhysicalPixelInSlateUnits(ViewportScale);
	const float HeaderHeight =
	    Header.IsEmpty() ? 0.f : SnapSlateUnitsToPhysicalPixel(CachedStyle.SectionHeaderHeight, ViewportScale);
	const float TotalHeight = GetSectionDividerHeight(Header);

	USizeBox *DividerSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	DividerSize->SetHeightOverride(TotalHeight);
	DividerSize->SetMinDesiredHeight(TotalHeight);

	UVerticalBox *Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	USizeBox *SpacerTop = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	SpacerTop->SetHeightOverride(SectionSpacing);
	SpacerTop->SetMinDesiredHeight(SectionSpacing);
	Column->AddChildToVerticalBox(SpacerTop);

	if (!Header.IsEmpty())
	{
		USizeBox *HeaderSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		HeaderSize->SetHeightOverride(HeaderHeight);
		HeaderSize->SetMinDesiredHeight(HeaderHeight);

		UTextBlock *HeaderLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		HeaderLabel->SetText(Header);
		HeaderLabel->SetFont(ResolveSectionHeaderFont());
		HeaderLabel->SetJustification(ETextJustify::Left);
		HeaderLabel->SetColorAndOpacity(FSlateColor(CachedStyle.SectionHeaderText));
		HeaderSize->SetContent(HeaderLabel);

		if (UVerticalBoxSlot *HeaderSlot = Column->AddChildToVerticalBox(HeaderSize))
		{
			HeaderSlot->SetHorizontalAlignment(HAlign_Fill);
			HeaderSlot->SetPadding(FMargin(CachedStyle.RowHorizontalPadding, 0.f));
		}
	}

	USizeBox *LineSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	LineSize->SetHeightOverride(SeparatorHeight);
	LineSize->SetMinDesiredHeight(SeparatorHeight);

	UImage *Line = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Line->SetBrush(MakeDiveFlatColorBrush(CachedStyle.SectionSeparator));
	LineSize->SetContent(Line);

	if (UVerticalBoxSlot *LineSlot = Column->AddChildToVerticalBox(LineSize))
	{
		LineSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		LineSlot->SetHorizontalAlignment(HAlign_Fill);
		LineSlot->SetPadding(FMargin(CachedStyle.RowHorizontalPadding, 0.f));
	}

	USizeBox *SpacerBottom = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	SpacerBottom->SetHeightOverride(SectionSpacing);
	SpacerBottom->SetMinDesiredHeight(SectionSpacing);
	Column->AddChildToVerticalBox(SpacerBottom);

	DividerSize->SetContent(Column);

	if (UVerticalBoxSlot *RowSlot = EntryList->AddChildToVerticalBox(DividerSize))
	{
		RowSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		RowSlot->SetHorizontalAlignment(HAlign_Fill);
	}
}

void UDIVEContextMenuWidget::AddActionRow(const FDIVEContextMenuEntry &Entry, const FSlateFontInfo &RowFont,
                                          const FButtonStyle &RowButtonStyle)
{
	if (!EntryList || !WidgetTree)
	{
		return;
	}

	USizeBox *RowSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	RowSize->SetMinDesiredHeight(CachedStyle.RowHeight);

	UDIVEContextMenuActionButton *RowButton =
	    WidgetTree->ConstructWidget<UDIVEContextMenuActionButton>(UDIVEContextMenuActionButton::StaticClass());
	ActionButtons.Add(RowButton);
	RowButton->SetStyle(RowButtonStyle);
	RowButton->SetIsEnabled(Entry.bEnabled);
	RowButton->Action = Entry.Action;
	RowButton->TargetKey = Entry.TargetKey;
	RowButton->BindingId = Entry.BindingId;
	RowButton->OwnerWidget = this;

	UTextBlock *Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	const FText Reason = DIVEPresentationText::Reason(Entry.Reason);
	const FText Text =
	    !Entry.bEnabled && !Reason.IsEmpty()
	        ? FText::Format(NSLOCTEXT("DIVE", "DisabledActionRow", "{0}\n{1}"), Entry.DisplayName, Reason)
	        : FormatRowLabel(Entry.DisplayName, Entry.bChecked);
	Label->SetText(FormatRowLabel(Entry.DisplayName, Entry.bChecked));
	Label->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	RowSize->SetToolTipText(Text);
	Label->SetFont(RowFont);
	Label->SetJustification(ETextJustify::Left);
	Label->SetColorAndOpacity(FSlateColor(Entry.bEnabled ? CachedStyle.RowText : CachedStyle.RowDisabledText));
	RowButton->SetContent(Label);
	UVerticalBox *RowContent = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	RowContent->AddChildToVerticalBox(RowButton);
	if (!Entry.bEnabled && !Reason.IsEmpty())
	{
		UTextBlock *Explanation = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Explanation->SetText(Reason);
		Explanation->SetFont(RowFont);
		Explanation->SetColorAndOpacity(CachedStyle.RowText * FLinearColor(0.85f, 0.85f, 0.85f, 1.f));
		Explanation->SetWrapTextAt(FMath::Max(1.f, CachedStyle.MenuWidth - CachedStyle.RowHorizontalPadding * 2.f));
		ReasonLabels.Add(Explanation);
		RowContent->AddChildToVerticalBox(Explanation)
		    ->SetPadding(FMargin(CachedStyle.RowHorizontalPadding, 0.f, CachedStyle.RowHorizontalPadding, 4.f));
	}
	RowSize->SetContent(RowContent);

	if (Entry.bEnabled)
	{
		RowButton->OnClicked.AddDynamic(RowButton, &UDIVEContextMenuActionButton::HandleClicked);
	}

	if (UVerticalBoxSlot *RowSlot = EntryList->AddChildToVerticalBox(RowSize))
	{
		RowSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		RowSlot->SetHorizontalAlignment(HAlign_Fill);
	}
}

void UDIVEContextMenuWidget::RebuildList()
{
	if (!EntryList || !PanelBorder || !OuterFrame || !WidgetTree)
	{
		return;
	}

	OuterFrame->SetPadding(FMargin(1.f));
	OuterFrame->SetBrushColor(CachedStyle.PanelBorder);

	PanelBorder->SetPadding(FMargin(CachedStyle.PanelPadding));
	PanelBorder->SetBrushColor(CachedStyle.PanelBackground);

	EntryList->ClearChildren();
	ReasonLabels.Reset();
	ActionButtons.Reset();

	const FSlateFontInfo RowFont = ResolveRowFont();
	const FButtonStyle RowButtonStyle = MakeRowButtonStyle(CachedStyle);

	for (const FDIVEContextMenuEntry &Entry : CachedEntries)
	{
		if (Entry.bIsSeparator)
		{
			AddSectionDivider(Entry.DisplayName);
		}
		else
		{
			AddActionRow(Entry, RowFont, RowButtonStyle);
		}
	}

	if (PanelSize)
	{
		PanelSize->SetWidthOverride(CachedStyle.MenuWidth);
	}

	UpdateDismissCaptureSize();
	ForceLayoutPrepass();
	ApplyMenuSlotPosition();
}

void UDIVEContextMenuWidget::NativeTick(const FGeometry &Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	ApplyMenuSlotPosition();
}
