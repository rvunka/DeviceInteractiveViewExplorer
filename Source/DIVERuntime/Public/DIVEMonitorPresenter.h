// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"
#include "DIVETypes.h"
#include "DIVEPlayerComponent.h"
#include "Engine/EngineTypes.h"
#include "UObject/Object.h"
#include "DIVEMonitorPresenter.generated.h"
class APlayerController;
/** Managed per-Player presentation and input lease state. No action dispatcher or device state. */
UCLASS(Transient)
class DIVERUNTIME_API UDIVEMonitorPresenter : public UObject
{
	GENERATED_BODY()
  public:
	void ShowSessionChrome();
	void ShowOutliner();
	void HideOutliner();
	void HideSessionChrome();
	void UpdateSessionChromeMode(EDIVESessionInteractionMode NewMode);
	void EnsureValueReadoutWidget();
	void HideValueReadout();
	void ShowContextMenu();
	void HideContextMenu();
	void CapturePreSessionInputState(APlayerController *PlayerController);
	void RestorePreSessionInputState(APlayerController *PlayerController);
	void ApplySessionInputMode(APlayerController *PlayerController);
	void MaintainSessionInputFlags(APlayerController *PlayerController);
	UPROPERTY(Transient) TObjectPtr<class UDIVESessionChromeWidget> SessionChromeWidget;
	UPROPERTY(Transient) TObjectPtr<class UDIVEOutlinerWidget> OutlinerWidget;
	UPROPERTY(Transient) TObjectPtr<class UDIVEContextMenuWidget> ContextMenuWidget;
	UPROPERTY(Transient) TObjectPtr<class UDIVEValueReadoutWidget> ValueReadoutWidget;
	bool bHasPreservedInputState = false, bSessionAppliedInputFlags = false;
	bool bPreservedShowMouseCursor = false, bPreservedEnableClickEvents = false,
	     bPreservedEnableMouseOverEvents = false;
	FGuid InputLeaseToken;
	bool bInputLeaseRevoked = false;
	bool bLeaseIgnoresMove = false;
	UPROPERTY(Transient) FDIVEReleaseInputLease CapturedRelease;
	bool bAcquiringInputLease = false;
	TWeakObjectPtr<APlayerController> SessionPresentationController;
	TWeakPtr<class SWidget> PreMenuFocus;
	uint32 MenuFocusUser = 0;
};
