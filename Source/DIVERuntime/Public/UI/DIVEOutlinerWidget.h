// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "Blueprint/UserWidget.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "DIVEDisassembly.h"
#include "DIVETypes.h"

#include "DIVEOutlinerWidget.generated.h"

class UBorder;
class UTextBlock;
class UDIVEOutlinerWidget;
class UDIVEMonitorSession;
class UDIVEInspectableComponent;

UCLASS()
class DIVERUNTIME_API UDIVEOutlinerRowWidget : public UUserWidget, public IUserObjectListEntry
{
	GENERATED_BODY()

  public:
	UDIVEOutlinerRowWidget(const FObjectInitializer &ObjectInitializer);

	int32 RowIndex = INDEX_NONE;
	TWeakObjectPtr<UDIVEOutlinerWidget> OwnerWidget;

	void SetRowVisuals(const FText &LabelText, const FLinearColor &LabelColor, bool bInSelected);

  protected:
	virtual void NativeOnListItemObjectSet(UObject *Item) override;
	virtual void NativeOnEntryReleased() override;
	virtual void NativeOnInitialized() override;
	virtual void NativeOnMouseEnter(const FGeometry &InGeometry, const FPointerEvent &InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent &InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry &InGeometry, const FPointerEvent &InMouseEvent) override;

	void ApplyBackground();

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Background;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Label;

	UPROPERTY(Transient) TObjectPtr<class USizeBox> RowSize;
	bool bSectionHeader = false;
	bool bSelected = false;
	bool bHovered = false;
};

/** Lightweight model identity; scene data remains in the owning presentation snapshot. */
UCLASS(Transient)
class DIVERUNTIME_API UDIVEOutlinerEntryData : public UObject
{
	GENERATED_BODY()
  public:
	TWeakObjectPtr<UDIVEOutlinerWidget> Owner;
	int32 Index = INDEX_NONE;
};

/** Title strip. Left click collapses the part list. */
UCLASS()
class UDIVEOutlinerTitleBar : public UUserWidget
{
	GENERATED_BODY()

  public:
	UDIVEOutlinerTitleBar(const FObjectInitializer &ObjectInitializer);

	TWeakObjectPtr<UDIVEOutlinerWidget> OwnerWidget;

	void SetExpanded(bool bExpanded);

  protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry &InGeometry, const FPointerEvent &InMouseEvent) override;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Label;
};

UCLASS()
class DIVERUNTIME_API UDIVEOutlinerWidget : public UUserWidget
{
	GENERATED_BODY()

  public:
	UDIVEOutlinerWidget(const FObjectInitializer &ObjectInitializer);

	void SetSession(UDIVEMonitorSession *Session);
	void RefreshRows();
	bool IsCursorOverPanel() const;
#if WITH_DEV_AUTOMATION_TESTS
	void FlushPendingRowsForTests();
#endif

  protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry &InGeometry, const FPointerEvent &InMouseEvent) override;

	void RebuildList();
	FLinearColor ResolveRowTextColor(const FDIVEOutlinerRow &Row) const;
	FText ResolveRowLabel(const FDIVEOutlinerRow &Row) const;

	UPROPERTY(Transient)
	TObjectPtr<class UBorder> PanelFrame;

	UPROPERTY(Transient)
	TObjectPtr<class UBorder> PanelBorder;

	UPROPERTY(Transient)
	TObjectPtr<class UListView> RowList;
	UPROPERTY(Transient) TArray<TObjectPtr<UDIVEOutlinerEntryData>> EntryData;

	UPROPERTY(Transient)
	TObjectPtr<class USizeBox> ListSize;

	UPROPERTY(Transient)
	TObjectPtr<UDIVEOutlinerTitleBar> TitleBar;

	UPROPERTY(Transient)
	TArray<FDIVEOutlinerRow> CachedRows;

	TWeakObjectPtr<UDIVEMonitorSession> Session;
	TWeakObjectPtr<UDIVEInspectableComponent> CachedInspectable;
	TWeakObjectPtr<UPrimitiveComponent> SelectedPrimitive;
	int32 CachedOutlinerRevision = INDEX_NONE;
	bool bRowsBuiltForSession = false;
	bool bListCollapsed = false;

	friend class UDIVEOutlinerRowWidget;
	friend class UDIVEOutlinerTitleBar;
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FDIVEOutlinerTestAccess;
#endif

	void ToggleCollapsed();
	void ApplyCollapsed();
	void HandleRowClicked(int32 RowIndex);
	void HandleRowContextMenu(int32 RowIndex, const FVector2D &ScreenPosition);
	bool CanInstallStashedRow(const FDIVEFocusTarget &PickTarget) const;
};
