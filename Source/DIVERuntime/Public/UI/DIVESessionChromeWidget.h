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

  protected:
	virtual void NativeOnInitialized() override;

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

	UPROPERTY(Transient)
	TObjectPtr<class UTextBlock> ModeLabel;

	UPROPERTY(Transient)
	TObjectPtr<class UTextBlock> ModeVerb;

	UPROPERTY(Transient)
	TObjectPtr<class UTextBlock> ModeHint;
	UPROPERTY(Transient) TObjectPtr<class UTextBlock> Feedback;
	FText CachedFeedback;

	FDIVESessionChromeStyle CachedStyle;
	EDIVESessionInteractionMode CachedMode = EDIVESessionInteractionMode::Interact;
};
