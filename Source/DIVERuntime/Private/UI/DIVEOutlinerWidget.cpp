// Copyright (c) 2026. All Rights Reserved.

#include "UI/DIVEOutlinerWidget.h"

#include "Actions/DIVEBuiltInActions.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/ScrollBox.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ListView.h"
#include "Components/EditableTextBox.h"
#include "Components/Button.h"
#include "DIVEDeviceRuntimeState.h"
#include "UI/DIVEPlayerViewport.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "UI/DIVEOutlinerListView.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "DIVEInspectableComponent.h"
#include "DIVEActionExecutor.h"
#include "DIVEMonitorSession.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Input/Reply.h"
#include "InputCoreTypes.h"
#include "Layout/WidgetPath.h"
#include "Styling/CoreStyle.h"
#include "UObject/StrongObjectPtr.h"
#include "UI/SharedUmgStyle.h"
#include "Widgets/Layout/Anchors.h"

namespace
{
constexpr float kOutlinerWidth = 248.f;
constexpr float kOutlinerMaxHeight = 420.f;
constexpr int32 kOutlinerFontSize = 12;
constexpr int32 kOutlinerHeaderFontSize = 11;
constexpr float kOutlinerRowHeight = 24.f;
constexpr float kOutlinerIndentPx = 12.f;

const FLinearColor kRowIdle(0.f, 0.f, 0.f, 0.f);
const FLinearColor kRowHover(0.10f, 0.18f, 0.28f, 1.f);
const FLinearColor kRowSelected(0.14f, 0.32f, 0.48f, 1.f);
const FLinearColor kRowSelectedHover(0.18f, 0.40f, 0.58f, 1.f);
const FLinearColor kTitleBar(0.06f, 0.10f, 0.16f, 1.f);
} // namespace

UDIVEOutlinerRowWidget::UDIVEOutlinerRowWidget(const FObjectInitializer &ObjectInitializer) : Super(ObjectInitializer)
{
	SetIsFocusable(false);
}

void UDIVEOutlinerRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (!WidgetTree)
	{
		return;
	}

	Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RowBackground"));
	Background->SetPadding(FMargin(8.f, 0.f));
	Background->SetBrush(SharedUmgStyle::MakeFlatColorBrush(FLinearColor::White, ESlateBrushDrawType::Image));
	Background->SetBrushColor(FLinearColor::Transparent);
	RowSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RowSize"));
	RowSize->SetHeightOverride(kOutlinerRowHeight);
	RowSize->SetContent(Background);
	WidgetTree->RootWidget = RowSize;

	Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RowLabel"));
	Label->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), kOutlinerFontSize));
	Label->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Background->SetContent(Label);
}

void UDIVEOutlinerRowWidget::NativeOnListItemObjectSet(UObject *Item)
{
	IUserObjectListEntry::NativeOnListItemObjectSet(Item);
	const auto *Data = Cast<UDIVEOutlinerEntryData>(Item);
	OwnerWidget = Data ? Data->Owner : nullptr;
	RowIndex = Data ? Data->Index : INDEX_NONE;
	bHovered = false;
	auto *Owner = OwnerWidget.Get();
	if (!Owner || !Owner->CachedRows.IsValidIndex(RowIndex))
		return;
	RefreshPresentation();
}
void UDIVEOutlinerRowWidget::RefreshPresentation()
{
	auto *Owner = OwnerWidget.Get();
	if (!Owner || !Owner->CachedRows.IsValidIndex(RowIndex))
		return;
	TStrongObjectPtr<UDIVEOutlinerRowWidget> KeepRowAlive(this);
	TStrongObjectPtr<UDIVEOutlinerWidget> KeepOwnerAlive(Owner);
	const int32 PresentedIndex = RowIndex;
	const uint64 Revision = Owner->CachedOutlinerRevision;
	const FGuid Epoch = Owner->CachedEpoch;
	const FDIVEOutlinerRow Row = Owner->CachedRows[PresentedIndex];
	bSectionHeader = Row.Kind == EDIVEOutlinerRowKind::SectionHeader;
	if (RowSize)
		RowSize->SetHeightOverride(bSectionHeader ? 28.f : Owner->CachedStyle.RowHeight);
	if (Background)
		Background->SetPadding(FMargin(8.f + Row.Indent * kOutlinerIndentPx, bSectionHeader ? 6.f : 0.f, 8.f, 0.f));
	if (Label)
		Label->SetFont(
		    FCoreStyle::GetDefaultFontStyle(bSectionHeader ? TEXT("Bold") : TEXT("Regular"),
		                                    bSectionHeader ? kOutlinerHeaderFontSize : Owner->CachedStyle.FontSize));
	const auto Session = Owner->Session;
	const uint64 Generation = Session.IsValid() ? Session->GetSessionGeneration() : 0;
	const FText RowLabelSnapshot = Owner->ResolveRowLabel(Row);
	// Availability hooks may close/restart the session and release/reuse this row.
	if (OwnerWidget.Get() != Owner || Owner->Session != Session || !Session.IsValid() ||
	    Session->GetSessionGeneration() != Generation || RowIndex != PresentedIndex || Owner->CachedEpoch != Epoch ||
	    Owner->CachedOutlinerRevision != Revision || !Owner->CachedRows.IsValidIndex(PresentedIndex))
		return;
	SetRowVisuals(
	    RowLabelSnapshot, bSectionHeader ? FLinearColor(0.55f, 0.62f, 0.70f, 1.f) : Owner->ResolveRowTextColor(Row),
	    !bSectionHeader && Owner->SelectedPrimitive.IsValid() && Row.Primitive == Owner->SelectedPrimitive.Get());
	SetToolTipText(Row.DisplayName);
}

void UDIVEOutlinerRowWidget::NativeOnEntryReleased()
{
	IUserObjectListEntry::NativeOnEntryReleased();
	OwnerWidget.Reset();
	RowIndex = INDEX_NONE;
	bHovered = bSelected = false;
}

void UDIVEOutlinerRowWidget::SetRowVisuals(const FText &LabelText, const FLinearColor &LabelColor,
                                           const bool bInSelected)
{
	bSelected = bInSelected;
	if (Label)
	{
		Label->SetText(LabelText);
		Label->SetColorAndOpacity(LabelColor);
	}
	ApplyBackground();
}

void UDIVEOutlinerRowWidget::ApplyBackground()
{
	if (!Background)
	{
		return;
	}

	const FLinearColor Color = bSectionHeader ? kRowIdle
	                           : bSelected    ? (bHovered ? kRowSelectedHover : kRowSelected)
	                                          : (bHovered ? kRowHover : kRowIdle);
	Background->SetBrushColor(Color);
}

void UDIVEOutlinerRowWidget::NativeOnMouseEnter(const FGeometry &InGeometry, const FPointerEvent &InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	bHovered = true;
	ApplyBackground();
}

void UDIVEOutlinerRowWidget::NativeOnMouseLeave(const FPointerEvent &InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	bHovered = false;
	ApplyBackground();
}

FReply UDIVEOutlinerRowWidget::NativeOnMouseButtonDown(const FGeometry &InGeometry, const FPointerEvent &InMouseEvent)
{
	UDIVEOutlinerWidget *Menu = OwnerWidget.Get();
	if (!Menu || bSectionHeader)
	{
		return FReply::Unhandled();
	}

	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		FVector2D ScreenPixels = FVector2D::ZeroVector;
		if (APlayerController *PC = Menu->GetOwningPlayer())
		{
			float MouseX = 0.f;
			float MouseY = 0.f;
			if (PC->GetMousePosition(MouseX, MouseY))
			{
				ScreenPixels = FVector2D(MouseX, MouseY);
			}
		}
		Menu->SelectRow(RowIndex, false);
		Menu->HandleRowContextMenu(RowIndex, ScreenPixels);
		return FReply::Handled();
	}

	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		Menu->HandleRowClicked(RowIndex);
		return FReply::Handled().SetUserFocus(Menu->TakeWidget(), EFocusCause::Mouse);
	}

	return FReply::Unhandled();
}

UDIVEOutlinerTitleBar::UDIVEOutlinerTitleBar(const FObjectInitializer &ObjectInitializer) : Super(ObjectInitializer)
{
	SetIsFocusable(false);
}

void UDIVEOutlinerTitleBar::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!WidgetTree)
	{
		return;
	}

	UBorder *Bar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TitleBar"));
	Bar->SetPadding(FMargin(8.f, 6.f));
	Bar->SetBrush(SharedUmgStyle::MakeFlatColorBrush(FLinearColor::White, ESlateBrushDrawType::Image));
	Bar->SetBrushColor(kTitleBar);
	Bar->SetVisibility(ESlateVisibility::Visible);
	WidgetTree->RootWidget = Bar;

	Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TitleLabel"));
	Label->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 13));
	Label->SetColorAndOpacity(FLinearColor(0.88f, 0.91f, 0.94f, 1.f));
	Bar->SetContent(Label);
	SetToolTipText(NSLOCTEXT("DIVE", "OutlinerCollapseTip", "Свернуть или развернуть список"));
	SetExpanded(true);
}

void UDIVEOutlinerTitleBar::SetExpanded(const bool bExpanded)
{
	if (!Label)
	{
		return;
	}

	Label->SetText(bExpanded ? NSLOCTEXT("DIVE", "OutlinerTitleOpen", "Детали  [-]")
	                         : NSLOCTEXT("DIVE", "OutlinerTitleClosed", "Детали  [+]"));
}

FReply UDIVEOutlinerTitleBar::NativeOnMouseButtonDown(const FGeometry &InGeometry, const FPointerEvent &InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		if (UDIVEOutlinerWidget *Menu = OwnerWidget.Get())
		{
			Menu->ToggleCollapsed();
		}
		return FReply::Handled();
	}

	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

UDIVEOutlinerWidget::UDIVEOutlinerWidget(const FObjectInitializer &ObjectInitializer) : Super(ObjectInitializer)
{
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UDIVEOutlinerWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (!WidgetTree)
	{
		return;
	}

	PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("OutlinerPanel"));
	PanelBorder->SetPadding(FMargin(6.f));
	PanelBorder->SetBrushColor(FLinearColor(0.025f, 0.045f, 0.075f, 0.92f));
	PanelBorder->SetVisibility(ESlateVisibility::Visible);

	PanelFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("OutlinerOutline"));
	PanelFrame->SetPadding(FMargin(1.f));
	PanelFrame->SetBrush(
	    SharedUmgStyle::MakeFlatColorBrush(FLinearColor(0.18f, 0.26f, 0.34f, 0.85f), ESlateBrushDrawType::Image));
	PanelFrame->SetContent(PanelBorder);
	PanelFrame->SetVisibility(ESlateVisibility::Visible);

	UCanvasPanel *RootCanvas =
	    WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	RootCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = RootCanvas;

	UVerticalBox *Content =
	    WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OutlinerContent"));
	PanelBorder->SetContent(Content);

	TitleBar = CreateWidget<UDIVEOutlinerTitleBar>(this);
	if (TitleBar)
	{
		TitleBar->OwnerWidget = this;
		TitleBar->SetVisibility(ESlateVisibility::Visible);
		if (UVerticalBoxSlot *TitleSlot = Content->AddChildToVerticalBox(TitleBar))
		{
			TitleSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
		}
	}

	SearchBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("PartSearch"));
	SearchWidgetStyle.SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.FontSize));
	SearchWidgetStyle.SetPadding(FMargin(6.f, 4.f));
	SearchWidgetStyle.SetBackgroundImageNormal(
	    SharedUmgStyle::MakeFlatColorBrush(FLinearColor(0.04f, 0.07f, 0.11f), ESlateBrushDrawType::Image));
	SearchWidgetStyle.SetBackgroundImageHovered(
	    SharedUmgStyle::MakeFlatColorBrush(FLinearColor(0.06f, 0.11f, 0.18f), ESlateBrushDrawType::Image));
	SearchWidgetStyle.SetBackgroundImageFocused(
	    SharedUmgStyle::MakeFlatColorBrush(FLinearColor(0.08f, 0.16f, 0.25f), ESlateBrushDrawType::Image));
	SearchBox->SetWidgetStyle(SearchWidgetStyle);
	SearchBox->SetForegroundColor(FLinearColor(0.85f, 0.89f, 0.93f));
	SearchBox->SetHintText(NSLOCTEXT("DIVE", "PartSearchHint", "Найти деталь…"));
	SearchBox->OnTextChanged.AddDynamic(this, &UDIVEOutlinerWidget::HandleSearchChanged);
	Content->AddChildToVerticalBox(SearchBox);
	FilterButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("StatusFilter"));
	FilterLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("StatusFilterLabel"));
	FilterLabel->SetText(NSLOCTEXT("DIVE", "FilterAll", "Все детали"));
	FilterLabel->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.FontSize));
	FilterLabel->SetColorAndOpacity(FLinearColor(0.82f, 0.86f, 0.90f));
	FButtonStyle FilterStyle;
	FilterStyle.SetNormal(
	    SharedUmgStyle::MakeFlatColorBrush(FLinearColor(0.06f, 0.10f, 0.16f), ESlateBrushDrawType::Image));
	FilterStyle.SetHovered(
	    SharedUmgStyle::MakeFlatColorBrush(FLinearColor(0.10f, 0.18f, 0.28f), ESlateBrushDrawType::Image));
	FilterStyle.SetPressed(FilterStyle.Hovered);
	FilterStyle.SetNormalPadding(FMargin(6.f, 4.f));
	FilterStyle.SetPressedPadding(FMargin(6.f, 4.f));
	FilterButton->SetStyle(FilterStyle);
	FilterButton->SetToolTipText(
	    NSLOCTEXT("DIVE", "CycleStatusFilter", "Нажмите, чтобы сменить фильтр: все, удерживаемые, снятые, скрытые"));
	FilterButton->SetContent(FilterLabel);
	FilterButton->OnClicked.AddDynamic(this, &UDIVEOutlinerWidget::CycleFilter);
	Content->AddChildToVerticalBox(FilterButton);
	EmptyLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("EmptyFilterResult"));
	EmptyLabel->SetText(NSLOCTEXT("DIVE", "NoFilterMatches", "Ничего не найдено. Очистите поиск или смените фильтр."));
	EmptyLabel->SetAutoWrapText(true);
	EmptyLabel->SetVisibility(ESlateVisibility::Collapsed);
	Content->AddChildToVerticalBox(EmptyLabel);
	ResetFilterButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ResetFilter"));
	auto *ResetLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ResetFilterLabel"));
	ResetLabel->SetText(NSLOCTEXT("DIVE", "ResetFilter", "Сбросить поиск и фильтр"));
	ResetLabel->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.FontSize));
	ResetFilterButton->SetContent(ResetLabel);
	ResetFilterButton->OnClicked.AddDynamic(this, &UDIVEOutlinerWidget::ResetFilter);
	ResetFilterButton->SetVisibility(ESlateVisibility::Collapsed);
	Content->AddChildToVerticalBox(ResetFilterButton);

	ListSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("OutlinerListSize"));
	ListSize->SetWidthOverride(kOutlinerWidth);
	ListSize->SetMaxDesiredHeight(kOutlinerMaxHeight);

	RowList =
	    WidgetTree->ConstructWidget<UDIVEOutlinerListView>(UDIVEOutlinerListView::StaticClass(), TEXT("OutlinerRows"));
	ListSize->SetContent(RowList);
	if (UVerticalBoxSlot *ListSlot = Content->AddChildToVerticalBox(ListSize))
	{
		ListSlot->SetPadding(FMargin(0.f));
	}

	PanelEnvelope = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("OutlinerViewportBounds"));
	PanelEnvelope->SetClipping(EWidgetClipping::ClipToBounds);
	auto *PanelScroll =
	    WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("OutlinerViewportScroll"));
	PanelScroll->AddChild(PanelFrame);
	PanelEnvelope->SetContent(PanelScroll);
	if (UCanvasPanelSlot *PanelSlot = RootCanvas->AddChildToCanvas(PanelEnvelope))
	{
		PanelSlot->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
		PanelSlot->SetAlignment(FVector2D(0.f, 0.f));
		PanelSlot->SetAutoSize(true);
		PanelSlot->SetPosition(FVector2D(16.f, 16.f));
	}
	UpdateViewportBounds();
}

FReply UDIVEOutlinerWidget::NativeOnMouseButtonDown(const FGeometry &InGeometry, const FPointerEvent &InMouseEvent)
{
	(void)InGeometry;
	if ((InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton ||
	     InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton) &&
	    IsCursorOverPanel())
	{
		return FReply::Handled();
	}

	return FReply::Unhandled();
}

bool UDIVEOutlinerWidget::IsCursorOverPanel() const
{
	if (!IsInViewport() || GetVisibility() == ESlateVisibility::Collapsed || !PanelEnvelope ||
	    !FSlateApplication::IsInitialized())
	{
		return false;
	}

	const TSharedPtr<SWidget> PanelWidget = PanelEnvelope->GetCachedWidget();
	if (!PanelWidget.IsValid())
	{
		return false;
	}

	const FWidgetPath Path = FSlateApplication::Get().LocateWindowUnderMouse(
	    FSlateApplication::Get().GetCursorPos(), FSlateApplication::Get().GetInteractiveTopLevelWindows(), false);
	return Path.ContainsWidget(PanelWidget.Get());
}

void UDIVEOutlinerWidget::SetSession(UDIVEMonitorSession *InSession)
{
	Session = InSession;
	CachedOutlinerRevision = INDEX_NONE;
	CachedInspectable = nullptr;
	bRowsBuiltForSession = false;
	RefreshRows();
}

void UDIVEOutlinerWidget::RefreshRows()
{
	auto *ActiveSession = Session.Get();
	auto *Device = ActiveSession ? ActiveSession->GetActiveInspectable() : nullptr;
	auto *State = Device ? Device->FindRuntimeState() : nullptr;
	const uint64 Revision = State ? State->GetPresentationRevision() : 0;
	const FGuid Epoch = State ? State->GetDeviceEpoch() : FGuid();
	if (bRowsBuiltForSession && CachedInspectable.Get() == Device && CachedEpoch == Epoch &&
	    CachedOutlinerRevision == Revision)
		return;
	TSet<FGuid> Changed;
	bool Structure = false;
	bool Incremental = State && bRowsBuiltForSession && CachedInspectable.Get() == Device && CachedEpoch == Epoch &&
	                   State->ReadPresentationChanges(CachedOutlinerRevision, Changed, Structure) && !Structure;
	if (Incremental)
	{
		for (FGuid Id : Changed)
			if (const auto *Index = RowByPart.Find(Id))
				if (!DIVEDisassembly::RefreshOutlinerRow(Device, CachedRows[*Index]))
					Incremental = false;
	}
	if (!Incremental)
	{
		CachedRows.Reset();
		RowByPart.Reset();
#if WITH_DEV_AUTOMATION_TESTS
		++FullModelBuilds;
#endif
		if (ActiveSession && ActiveSession->IsSessionActive() && Device)
			DIVEDisassembly::BuildOutlinerRows(Device, ActiveSession->GetActiveDeviceHost(), CachedRows);
		for (int32 I = 0; I < CachedRows.Num(); ++I)
			if (CachedRows[I].PartId.IsValid())
				RowByPart.Add(CachedRows[I].PartId, I);
	}
	CachedInspectable = Device;
	CachedEpoch = Epoch;
	CachedOutlinerRevision = Revision;
	bRowsBuiltForSession = State != nullptr;
	if (!Incremental || StatusFilter != 0 || !Search.IsEmpty())
		RebuildList();
	else
		RefreshVisibleRows(&Changed);
}

FLinearColor UDIVEOutlinerWidget::ResolveRowTextColor(const FDIVEOutlinerRow &Row) const
{
	switch (Row.Status)
	{
	case EDIVEOutlinerPartStatus::Blocked:
		return FLinearColor(0.95f, 0.72f, 0.28f, 1.f);
	case EDIVEOutlinerPartStatus::Demounted:
		return FLinearColor(0.45f, 0.48f, 0.52f, 1.f);
	default:
		return FLinearColor(0.82f, 0.86f, 0.90f, 1.f);
	}
}

FText UDIVEOutlinerWidget::ResolveRowLabel(const FDIVEOutlinerRow &Row) const
{
	if (Row.Kind == EDIVEOutlinerRowKind::SectionHeader)
	{
		return Row.DisplayName;
	}

	if (Row.bStashed)
	{
		if (Row.Primitive)
		{
			const UDIVEInspectableComponent *Inspectable =
			    Session.IsValid() ? Session->GetActiveInspectable() : nullptr;
			const FName PartId = Inspectable ? Inspectable->ResolveSemanticPartId(Row.Primitive) : NAME_None;
			if (CanInstallStashedRow(FDIVEFocusTarget::FromPrimitive(Row.Primitive, PartId)))
			{
				return FText::Format(NSLOCTEXT("DIVE", "OutlinerStashedReturnRow", "{0}  (скрыто · вернуть)"),
				                     Row.DisplayName);
			}
		}

		return FText::Format(NSLOCTEXT("DIVE", "OutlinerStashedRow", "{0}  (скрыто)"), Row.DisplayName);
	}

	if (Row.Status == EDIVEOutlinerPartStatus::Blocked && Row.BlockedHolderNames.Num() > 0)
	{
		TArray<FString> Names;
		for (const FName HolderName : Row.BlockedHolderNames)
		{
			const auto *Device = Session.IsValid() ? Session->GetActiveInspectable() : nullptr;
			Names.Add(Device ? Device->ResolvePresentationName(HolderName).ToString() : HolderName.ToString());
		}
		return FText::Format(NSLOCTEXT("DIVE", "OutlinerBlockedRow", "{0}  [{1}]"), Row.DisplayName,
		                     FText::FromString(FString::Join(Names, TEXT(", "))));
	}

	return Row.DisplayName;
}

void UDIVEOutlinerWidget::RebuildList()
{
	if (!RowList)
		return;
	TArray<UObject *> Items;
	TSet<FGuid> Live;
	bool SelectionStillListed = false;
	for (int32 Index = 0; Index < CachedRows.Num(); ++Index)
	{
		const auto &Row = CachedRows[Index];
		FGuid Key = Row.PartId;
		if (!Key.IsValid())
			Key = Row.Primitive ? FGuid(0, 0, 1, Row.Primitive->GetUniqueID()) : FGuid(0, 0, 0, 1);
		Live.Add(Key);
		auto &Data = EntryByPart.FindOrAdd(Key);
		if (!Data)
		{
			Data = NewObject<UDIVEOutlinerEntryData>(this);
#if WITH_DEV_AUTOMATION_TESTS
			++CreatedEntryItems;
#endif
		}
		Data->Owner = this;
		Data->Index = Index;
		SelectionStillListed |= SelectedPrimitive.IsValid() && Row.Primitive == SelectedPrimitive.Get();
		if (MatchesFilter(Row))
			Items.Add(Data);
	}
	for (auto It = EntryByPart.CreateIterator(); It; ++It)
		if (!Live.Contains(It.Key()))
			It.RemoveCurrent();
	if (!SelectionStillListed)
		SelectedPrimitive.Reset();
	if (Items != RowList->GetListItems())
	{
		const float Offset = RowList->GetScrollOffset();
		RowList->SetListItems(Items);
		RowList->SetScrollOffset(Offset);
	}
	if (EmptyLabel)
		EmptyLabel->SetVisibility(Items.IsEmpty() && !CachedRows.IsEmpty() ? ESlateVisibility::HitTestInvisible
		                                                                   : ESlateVisibility::Collapsed);
	if (ResetFilterButton)
		ResetFilterButton->SetVisibility(!Search.IsEmpty() || StatusFilter != 0 ? ESlateVisibility::Visible
		                                                                        : ESlateVisibility::Collapsed);
	SetVisibility(CachedRows.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	RefreshVisibleRows();
	ApplyCollapsed();
}
void UDIVEOutlinerWidget::RefreshVisibleRows(const TSet<FGuid> *Changed)
{
	if (!RowList)
		return;
	for (auto *Widget : TArray<UUserWidget *>(RowList->GetDisplayedEntryWidgets()))
		if (auto *Row = Cast<UDIVEOutlinerRowWidget>(Widget))
		{
			// A topology publication may change the index while retaining this item's identity.
			if (const auto *Data = Cast<UDIVEOutlinerEntryData>(RowList->GetListObjectFromEntry(*Row)))
				Row->RowIndex = Data->Index;
			if (!Changed ||
			    (CachedRows.IsValidIndex(Row->RowIndex) && Changed->Contains(CachedRows[Row->RowIndex].PartId)))
				Row->RefreshPresentation();
		}
}
bool UDIVEOutlinerWidget::MatchesFilter(const FDIVEOutlinerRow &Row) const
{
	if (Row.Kind == EDIVEOutlinerRowKind::SectionHeader)
		return Search.IsEmpty() && StatusFilter == 0;
	if (!Search.IsEmpty() && !Row.DisplayName.ToString().Contains(Search) &&
	    !(Row.Primitive && Row.Primitive->GetName().Contains(Search)))
		return false;
	switch (StatusFilter)
	{
	case 1:
		return Row.Status == EDIVEOutlinerPartStatus::Blocked;
	case 2:
		return Row.Status == EDIVEOutlinerPartStatus::Demounted;
	case 3:
		return Row.bStashed;
	default:
		return true;
	}
}
void UDIVEOutlinerWidget::HandleSearchChanged(const FText &Text)
{
	Search = Text.ToString();
	RebuildList();
}
void UDIVEOutlinerWidget::ResetFilter()
{
	Search.Reset();
	StatusFilter = 0;
	SearchBox->SetText(FText::GetEmpty());
	FilterLabel->SetText(NSLOCTEXT("DIVE", "FilterAll", "Все детали"));
	RebuildList();
}
void UDIVEOutlinerWidget::CycleFilter()
{
	StatusFilter = (StatusFilter + 1) % 4;
	const FText Labels[] = {
	    NSLOCTEXT("DIVE", "FilterAll", "Все детали"), NSLOCTEXT("DIVE", "FilterBlocked", "Удерживаются"),
	    NSLOCTEXT("DIVE", "FilterDemounted", "Снятые"), NSLOCTEXT("DIVE", "FilterStashed", "Скрытые")};
	FilterLabel->SetText(Labels[StatusFilter]);
	RebuildList();
}
void UDIVEOutlinerWidget::SetStyle(const FDIVEOutlinerStyle &Style)
{
	CachedStyle = Style;
	const auto Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), CachedStyle.FontSize);
	if (auto *Label = Cast<UTextBlock>(GetWidgetFromName(TEXT("ResetFilterLabel"))))
		Label->SetFont(Font);
	if (SearchBox)
	{
		SearchWidgetStyle.SetFont(Font);
		SearchBox->SetWidgetStyle(SearchWidgetStyle);
	}
	if (FilterLabel)
		FilterLabel->SetFont(Font);
	if (EmptyLabel)
		EmptyLabel->SetFont(Font);
	RefreshVisibleRows();
}
void UDIVEOutlinerWidget::NativeTick(const FGeometry &Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	UpdateViewportBounds();
}
void UDIVEOutlinerWidget::UpdateViewportBounds()
{
	if (!ListSize || !PanelEnvelope)
		return;
	const float Scale = FMath::Max(0.01f, UWidgetLayoutLibrary::GetViewportScale(this));
	const FVector2D Size = DIVEPlayerViewport::Get(GetOwningPlayer()).Size / Scale;
	if (Size.X <= 0.f || Size.Y <= 0.f)
		return;
	PanelEnvelope->SetMaxDesiredWidth(FMath::Max(1.f, Size.X - 32.f));
	PanelEnvelope->SetMaxDesiredHeight(FMath::Max(1.f, Size.Y - 32.f));
	ListSize->SetWidthOverride(FMath::Max(1.f, FMath::Min(CachedStyle.Width, Size.X - 46.f)));
	// The outer viewport scrolls chrome as well when even one list row cannot fit.
	ListSize->SetMaxDesiredHeight(
	    FMath::Max(1.f, FMath::Min(CachedStyle.MaxHeight, FMath::Max(CachedStyle.RowHeight, Size.Y - 150.f))));
}
FReply UDIVEOutlinerWidget::NativeOnKeyDown(const FGeometry &Geometry, const FKeyEvent &Event)
{
	if (!RowList)
		return Super::NativeOnKeyDown(Geometry, Event);
	const auto &Items = RowList->GetListItems();
	int32 Current = INDEX_NONE;
	for (int32 I = 0; I < Items.Num(); ++I)
		if (auto *Data = Cast<UDIVEOutlinerEntryData>(Items[I]))
			if (CachedRows.IsValidIndex(Data->Index) && CachedRows[Data->Index].Primitive == SelectedPrimitive.Get() &&
			    SelectedPrimitive.IsValid())
				Current = I;
	if (Event.GetKey() == EKeys::Up || Event.GetKey() == EKeys::Down)
	{
		const int32 Step = Event.GetKey() == EKeys::Down ? 1 : -1;
		int32 Next = Current == INDEX_NONE ? (Step > 0 ? 0 : Items.Num() - 1) : Current + Step;
		for (; Items.IsValidIndex(Next); Next += Step)
			if (auto *Data = Cast<UDIVEOutlinerEntryData>(Items[Next]))
				if (CachedRows[Data->Index].Kind == EDIVEOutlinerRowKind::Primitive)
				{
					SelectRow(Data->Index, false);
					RowList->RequestScrollItemIntoView(Data);
					break;
				}
		return FReply::Handled();
	}
	if (Items.IsValidIndex(Current))
	{
		auto *Data = CastChecked<UDIVEOutlinerEntryData>(Items[Current]);
		if (Event.GetKey() == EKeys::Enter)
		{
			SelectRow(Data->Index, true);
			return FReply::Handled();
		}
		if (Event.GetKey() == EKeys::F10 && Event.IsShiftDown())
		{
			const auto View = DIVEPlayerViewport::Get(GetOwningPlayer());
			HandleRowContextMenu(Data->Index, View.Origin + View.Size * 0.5f);
			return FReply::Handled();
		}
	}
	if (Event.GetKey() == EKeys::Escape && SearchBox && !Search.IsEmpty())
	{
		Search.Reset();
		SearchBox->SetText(FText::GetEmpty());
		RebuildList();
		return FReply::Handled().SetUserFocus(TakeWidget());
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

void UDIVEOutlinerWidget::ToggleCollapsed()
{
	bListCollapsed = !bListCollapsed;
	ApplyCollapsed();
}

void UDIVEOutlinerWidget::ApplyCollapsed()
{
	if (ListSize)
	{
		ListSize->SetVisibility(bListCollapsed ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
	if (TitleBar)
	{
		TitleBar->SetExpanded(!bListCollapsed);
	}
}

void UDIVEOutlinerWidget::HandleRowClicked(const int32 RowIndex)
{
	SelectRow(RowIndex, true);
}

void UDIVEOutlinerWidget::SelectRow(const int32 RowIndex, bool bFocus)
{
	if (!CachedRows.IsValidIndex(RowIndex))
	{
		return;
	}

	const FDIVEOutlinerRow &Row = CachedRows[RowIndex];
	if (Row.Kind != EDIVEOutlinerRowKind::Primitive || !Row.Primitive)
	{
		return;
	}

	UDIVEMonitorSession *ActiveSession = Session.Get();
	if (!ActiveSession || !ActiveSession->IsSessionActive())
	{
		return;
	}

	UDIVEInspectableComponent *Inspectable = ActiveSession->GetActiveInspectable();
	const FName PartId = Inspectable ? Inspectable->ResolveSemanticPartId(Row.Primitive) : NAME_None;
	const bool bStashed = Row.bStashed;
	const EDIVEOutlinerPartStatus Status = Row.Status;
	const FDIVEFocusTarget PickTarget = FDIVEFocusTarget::FromPrimitive(Row.Primitive, PartId);

	const uint64 Generation = ActiveSession->GetSessionGeneration();
	const auto Previous = SelectedPrimitive;
	SelectedPrimitive = Row.Primitive;
	for (auto *Widget : TArray<UUserWidget *>(RowList->GetDisplayedEntryWidgets()))
		if (auto *Visible = Cast<UDIVEOutlinerRowWidget>(Widget))
			if (CachedRows.IsValidIndex(Visible->RowIndex) &&
			    (CachedRows[Visible->RowIndex].Primitive == Previous.Get() ||
			     CachedRows[Visible->RowIndex].Primitive == SelectedPrimitive.Get()))
				Visible->RefreshPresentation();

	if (Session.Get() != ActiveSession || ActiveSession->GetSessionGeneration() != Generation || !bFocus || bStashed ||
	    Status == EDIVEOutlinerPartStatus::Demounted)
	{
		return;
	}

	ActiveSession->FocusTarget(PickTarget, true);
}

bool UDIVEOutlinerWidget::CanInstallStashedRow(const FDIVEFocusTarget &PickTarget) const
{
	UDIVEMonitorSession *ActiveSession = Session.Get();
	UDIVEInspectableComponent *Inspectable = ActiveSession ? ActiveSession->GetActiveInspectable() : nullptr;
	if (!Inspectable || PickTarget.Kind != EDIVEFocusKind::Primitive || !PickTarget.Primitive)
	{
		return false;
	}

	const uint64 Generation = ActiveSession->GetSessionGeneration();
	TArray<const FDIVEActionBinding *> Matched;
	Inspectable->GatherMatchingBindings(PickTarget, Matched);
	for (const FDIVEActionBinding *Binding : Matched)
	{
		if (!Binding)
		{
			continue;
		}

		for (UDIVEDeviceAction *Action : Binding->Actions)
		{
			UDIVEInstallPartAction *Install = Cast<UDIVEInstallPartAction>(Action);
			if (!Install)
			{
				continue;
			}

			const FDIVEActionContext Context = Inspectable->MakeActionContext(
			    PickTarget, PickTarget.Primitive->GetFName(), FVector2D::ZeroVector, FHitResult(), Binding->BindingId);
			const bool bCanExecute = Inspectable->GetActionExecutor()->EvaluateCanExecute(
			    Install, Context, Inspectable->GetWorld(), ActiveSession->GetActionHost(Inspectable));
			if (Session.Get() != ActiveSession || ActiveSession->GetSessionGeneration() != Generation ||
			    ActiveSession->GetActiveInspectable() != Inspectable)
				return false;
			if (bCanExecute)
			{
				return true;
			}
		}
	}

	return false;
}

void UDIVEOutlinerWidget::HandleRowContextMenu(const int32 RowIndex, const FVector2D &ScreenPosition)
{
	if (!CachedRows.IsValidIndex(RowIndex))
	{
		return;
	}

	const FDIVEOutlinerRow &Row = CachedRows[RowIndex];
	if (Row.Kind != EDIVEOutlinerRowKind::Primitive || !Row.Primitive)
	{
		return;
	}

	UDIVEMonitorSession *ActiveSession = Session.Get();
	if (!ActiveSession || !ActiveSession->IsSessionActive())
	{
		return;
	}

	UDIVEInspectableComponent *Inspectable = ActiveSession->GetActiveInspectable();
	const FName PartId = Inspectable ? Inspectable->ResolveSemanticPartId(Row.Primitive) : NAME_None;
	ActiveSession->OpenContextMenuForPick(FDIVEFocusTarget::FromPrimitive(Row.Primitive, PartId), ScreenPosition);
}

#if WITH_DEV_AUTOMATION_TESTS
void UDIVEOutlinerWidget::FlushPendingRowsForTests()
{
	if (!RowList)
		return;
	RowList->TakeWidget();
	auto *Widget = CastChecked<UDIVEOutlinerListView>(RowList)->TestList();
	if (!Widget)
		return;
	Widget->SlatePrepass(1.f);
	Widget->Tick(FGeometry::MakeRoot(FVector2D(kOutlinerWidth, kOutlinerMaxHeight), FSlateLayoutTransform()),
	             FPlatformTime::Seconds(), 1.f / 60.f);
	Widget->SlatePrepass(1.f);
}
#endif
