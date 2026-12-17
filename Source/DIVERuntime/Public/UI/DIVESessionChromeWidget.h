// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "Blueprint/UserWidget.h"
#include "DIVETypes.h"
#include "UI/DIVESessionChromeStyle.h"

#include "DIVESessionChromeWidget.generated.h"

UCLASS()
class DIVERUNTIME_API UDIVESessionChromeWidget : public UUserWidget
{
	GENERATED_BODY()

  public:
	UDIVESessionChromeWidget(const FObjectInitializer &ObjectInitializer);

	void SetStyle(const FDIVESessionChromeStyle &InStyle);
	void SetInteractionMode(EDIVESessionInteractionMode InMode);
	void SetFeedback(const FText &Text);
	void SetPlayerOwner(class UDIVEPlayerComponent *Player);
	bool IsCursorOverPanel() const;

  protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry &Geometry, float DeltaTime) override;
	UFUNCTION() void SelectInteract();
	UFUNCTION() void SelectPhysical();
	UFUNCTION() void CancelGesture();
	UFUNCTION() void ExitSession();
	TWeakObjectPtr<class UDIVEPlayerComponent> PlayerOwner;
	UPROPERTY(Transient) TObjectPtr<class USizeBox> Bounds;
	UPROPERTY(Transient) TObjectPtr<class UTextBlock> GestureHint;
	UPROPERTY(Transient) TObjectPtr<class UTextBlock> SelectionText;
	UPROPERTY(Transient) TObjectPtr<class UTextBlock> BackendText;
	UPROPERTY(Transient) TObjectPtr<class UButton> CancelButton;

	void RebuildChrome();
	void RefreshVerb();
	void RefreshHints();
	FText ResolveModeLabel(EDIVESessionInteractionMode InMode) const;
	FText ResolveModeVerb(EDIVESessionInteractionMode InMode) const;
	FLinearColor ResolveModeTextColor(EDIVESessionInteractionMode InMode) const;

	UPROPERTY(Transient)
	TObjectPtr<class UCanvasPanel> RootCanvas;

	UPROPERTY(Transient)
	TObjectPtr<class UBorder> ModePanel;
	UPROPERTY(Transient) TObjectPtr<class UBorder> PanelOutline;

	UPROPERTY(Transient)
	TObjectPtr<class UTextBlock> ModeLabel;

	UPROPERTY(Transient)
	TObjectPtr<class UTextBlock> ModeVerb;

	UPROPERTY(Transient)
	TObjectPtr<class UTextBlock> ModeHint;
	UPROPERTY(Transient) TObjectPtr<class UTextBlock> Feedback;
	FText CachedFeedback;
	double FeedbackExpiresAt = 0.0;
	TWeakObjectPtr<class UPrimitiveComponent> FeedbackFocusTarget;
	uint64 FeedbackSessionGeneration = 0;

	FDIVESessionChromeStyle CachedStyle;
	EDIVESessionInteractionMode CachedMode = EDIVESessionInteractionMode::Interact;
};
