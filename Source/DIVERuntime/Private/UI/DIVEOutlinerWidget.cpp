// Copyright (c) 2026. All Rights Reserved.

#include "UI/DIVEOutlinerWidget.h"

#include "Actions/DIVEBuiltInActions.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ListView.h"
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
	const FDIVEOutlinerRow Row = Owner->CachedRows[RowIndex];
	bSectionHeader = Row.Kind == EDIVEOutlinerRowKind::SectionHeader;
	if (RowSize)
		RowSize->SetHeightOverride(bSectionHeader ? 28.f : kOutlinerRowHeight);
	if (Background)
		Background->SetPadding(FMargin(8.f + Row.Indent * kOutlinerIndentPx, bSectionHeader ? 6.f : 0.f, 8.f, 0.f));
	if (Label)
		Label->SetFont(FCoreStyle::GetDefaultFontStyle(bSectionHeader ? TEXT("Bold") : TEXT("Regular"),
		                                               bSectionHeader ? kOutlinerHeaderFontSize : kOutlinerFontSize));
	SetRowVisuals(Owner->ResolveRowLabel(Row),
	              bSectionHeader ? FLinearColor(0.55f, 0.62f, 0.70f, 1.f) : Owner->ResolveRowTextColor(Row),
	              !bSectionHeader && Owner->SelectedPrimitive.IsValid() &&
	                  Row.Primitive == Owner->SelectedPrimitive.Get());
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
		Menu->HandleRowContextMenu(RowIndex, ScreenPixels);
		return FReply::Handled();
	}

	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		Menu->HandleRowClicked(RowIndex);
		return FReply::Handled();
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
	SetToolTipText(
	    NSLOCTEXT("DIVE", "OutlinerCollapseTip", "РЎРІРµСЂРЅСѓС‚СЊ РёР»Рё СЂР°Р·РІРµСЂРЅСѓС‚СЊ СЃРїРёСЃРѕРє"));
	SetExpanded(true);
}

void UDIVEOutlinerTitleBar::SetExpanded(const bool bExpanded)
{
	if (!Label)
	{
		return;
	}

	Label->SetText(bExpanded ? NSLOCTEXT("DIVE", "OutlinerTitleOpen", "Р”РµС‚Р°Р»Рё    в–ѕ")
	                         : NSLOCTEXT("DIVE", "OutlinerTitleClosed", "Р”РµС‚Р°Р»Рё    в–ё"));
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
	SetIsFocusable(false);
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

	if (UCanvasPanelSlot *PanelSlot = RootCanvas->AddChildToCanvas(PanelFrame))
	{
		PanelSlot->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
		PanelSlot->SetAlignment(FVector2D(0.f, 0.f));
		PanelSlot->SetAutoSize(true);
		PanelSlot->SetPosition(FVector2D(16.f, 16.f));
	}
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
	if (!IsInViewport() || GetVisibility() == ESlateVisibility::Collapsed || !PanelFrame ||
	    !FSlateApplication::IsInitialized())
	{
		return false;
	}

	const TSharedPtr<SWidget> PanelWidget = PanelFrame->GetCachedWidget();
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
	UDIVEMonitorSession *ActiveSession = Session.Get();
	UDIVEInspectableComponent *Inspectable = ActiveSession ? ActiveSession->GetActiveInspectable() : nullptr;
	AActor *DeviceHost = ActiveSession ? ActiveSession->GetActiveDeviceHost() : nullptr;

	const bool bSessionLive = ActiveSession && ActiveSession->IsSessionActive() && Inspectable && DeviceHost;
	const int32 Revision = Inspectable ? Inspectable->GetOutlinerRevision() : INDEX_NONE;

	if (bSessionLive && bRowsBuiltForSession && CachedInspectable.Get() == Inspectable &&
	    CachedOutlinerRevision == Revision)
	{
		return;
	}

	TArray<FDIVEOutlinerRow> Rows;
	if (bSessionLive)
	{
		DIVEDisassembly::BuildOutlinerRows(Inspectable, DeviceHost, Rows);
	}

	CachedRows = MoveTemp(Rows);
	CachedInspectable = Inspectable;
	CachedOutlinerRevision = Revision;
	bRowsBuiltForSession = bSessionLive;
	RebuildList();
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
				return FText::Format(
				    NSLOCTEXT("DIVE", "OutlinerStashedReturnRow", "{0}  (СЃРєСЂС‹С‚Рѕ В· РІРµСЂРЅСѓС‚СЊ)"),
				    Row.DisplayName);
			}
		}

		return FText::Format(NSLOCTEXT("DIVE", "OutlinerStashedRow", "{0}  (СЃРєСЂС‹С‚Рѕ)"), Row.DisplayName);
	}

	if (Row.Status == EDIVEOutlinerPartStatus::Blocked && Row.BlockedHolderNames.Num() > 0)
	{
		TArray<FString> Names;
		for (const FName HolderName : Row.BlockedHolderNames)
		{
			Names.Add(HolderName.ToString());
		}
		return FText::Format(NSLOCTEXT("DIVE", "OutlinerBlockedRow", "{0}  [{1}]"), Row.DisplayName,
		                     FText::FromString(FString::Join(Names, TEXT(", "))));
	}

	return Row.DisplayName;
}

void UDIVEOutlinerWidget::RebuildList()
{
	if (!RowList || !WidgetTree)
	{
		return;
	}

	const bool bHasRows = !CachedRows.IsEmpty();
	SetVisibility(bHasRows ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (!bHasRows)
	{
		RowList->ClearListItems();
		EntryData.Reset();
		SelectedPrimitive.Reset();
		return;
	}
	EntryData.SetNum(CachedRows.Num());
	TArray<UObject *> Items;
	Items.Reserve(EntryData.Num());
	bool bSelectionStillListed = false;
	for (int32 Index = 0; Index < EntryData.Num(); ++Index)
	{
		if (!EntryData[Index])
			EntryData[Index] = NewObject<UDIVEOutlinerEntryData>(this);
		EntryData[Index]->Owner = this;
		EntryData[Index]->Index = Index;
		Items.Add(EntryData[Index]);
		bSelectionStillListed |= SelectedPrimitive.IsValid() && CachedRows[Index].Primitive == SelectedPrimitive.Get();
	}
	if (!bSelectionStillListed)
		SelectedPrimitive.Reset();
	ListSize->SetHeightOverride(FMath::Min(kOutlinerMaxHeight, CachedRows.Num() * kOutlinerRowHeight + 4.f));
	RowList->SetListItems(Items);
	// Only the visible rows are regenerated, using the stock ListView widget pool.
	RowList->RegenerateAllEntries();

	ApplyCollapsed();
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

	SelectedPrimitive = Row.Primitive;
	RebuildList();

	if (bStashed || Status == EDIVEOutlinerPartStatus::Demounted)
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
			if (Inspectable->GetActionExecutor()->EvaluateCanExecute(
			        Install, Context, Inspectable->GetWorld(),
			        Session.IsValid() ? Session->GetActionHost(Inspectable) : FDIVEActionHostHandle()))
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
