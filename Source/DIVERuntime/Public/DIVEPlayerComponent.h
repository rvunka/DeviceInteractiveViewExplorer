// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "DIVEDeviceAction.h"
#include "DIVEPawnPhysicalDrive.h"
#include "DIVEPawnPhysicalDriveProvider.h"
#include "DIVETypes.h"
#include "Engine/EngineTypes.h"
#include "Math/Vector2D.h"
#include "UI/DIVEContextMenuStyle.h"
#include "UI/DIVESessionChromeStyle.h"
#include "UI/DIVEOutlinerStyle.h"
#include "UI/DIVESessionChromeWidget.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include "DIVEPlayerComponent.generated.h"

class APlayerController;
struct FFocusEvent;
class FWeakWidgetPath;
class FWidgetPath;
class SWidget;
class UDIVEContextMenuWidget;
class UDIVEValueReadoutWidget;

DECLARE_DYNAMIC_DELEGATE_RetVal_OneParam(bool, FDIVEAcquireInputLease, FGuid, Token);
DECLARE_DYNAMIC_DELEGATE_OneParam(FDIVEReleaseInputLease, FGuid, Token);

/**
 * Sole player-side DIVE ActorComponent: session input, chrome, context menu, optional Physical provider.
 */
UCLASS(ClassGroup = (DIVE), meta = (BlueprintSpawnableComponent, DisplayName = "DIVE Player"))
class DIVERUNTIME_API UDIVEPlayerComponent : public UActorComponent
{
	GENERATED_BODY()
	friend class UDIVEMonitorPresenter;

  public:
	UDIVEPlayerComponent();
	/** Inspect the device hit by this local player; project owns its input binding. */
	UFUNCTION(BlueprintCallable, Category = "DIVE|Player")
	bool HandleInspectUnderCursor();
	UFUNCTION(BlueprintPure, Category = "DIVE|Player")
	APlayerController *GetOwningPlayerController() const;

	/** Host broker applies/restores the exact input mode; DIVE never guesses it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DIVE|Input")
	FDIVEAcquireInputLease AcquireInputLease;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DIVE|Input")
	FDIVEReleaseInputLease ReleaseInputLease;
	UFUNCTION(BlueprintPure, Category = "DIVE|Input")
	FGuid GetInputLeaseToken() const;
	/** Called by the host broker before a successor takes input ownership. */
	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void RevokeInputLease(FGuid Token);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction *ThisTickFunction) override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext &Context) const override;
#endif

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleOrbitPressed();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleOrbitReleased();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleOrbitDelta(FVector2D Delta);

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleZoomIn();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleZoomOut();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandlePrimaryActionPressed();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandlePrimaryActionReleased();

	/** Input Canceled: rollback the current gesture instead of committing a release. */
	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandlePrimaryActionCanceled();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleManualRotatePressed();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleManualRotateReleased();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleFocusUnderCursor();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleNavigateBack();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleExitSession();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleToggleIsolate();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleContextMenuRequested();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void SetInteractionMode(EDIVESessionInteractionMode NewMode);

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void HandleCycleInteractionMode();

	UFUNCTION(BlueprintPure, Category = "DIVE|Input")
	EDIVESessionInteractionMode GetInteractionMode() const;

	UFUNCTION(BlueprintCallable, Category = "DIVE|Input")
	void ReapplySessionInputMode();

	UFUNCTION(BlueprintPure, Category = "DIVE")
	UDIVEPawnPhysicalDriveProvider *GetPhysicalDriveProvider() const
	{
		return PhysicalDriveProvider;
	}

	FDIVEDriveResult BeginPhysicalDrive(const FDIVEPawnPhysicalDriveContext &Context);
	FDIVEDriveResult EndPhysicalDrive(bool bCommit);
	void SetPhysicalManualRotate(bool bPressed);
	void AdjustPhysicalHoldDistance(float WheelDelta);

	UPROPERTY(
	    EditAnywhere, Instanced, Category = "DIVE|Player",
	    meta =
	        (DisplayName = "Physical Drive Provider",
	         ToolTip = "Explicit instanced backend. Select DIVE GRIP Physical Drive to use the optional GRIP adapter."))
	TObjectPtr<UDIVEPawnPhysicalDriveProvider> PhysicalDriveProvider;

	UPROPERTY(EditAnywhere, Category = "DIVE|Input")
	bool bShowMouseCursorInSession = true;

	UPROPERTY(EditAnywhere, Category = "DIVE|Session Chrome")
	bool bShowSessionChrome = true;

	UPROPERTY(EditAnywhere, Category = "DIVE|Session Chrome",
	          meta = (EditCondition = "bShowSessionChrome", DisplayName = "Session Chrome Widget Class"))
	TSubclassOf<UDIVESessionChromeWidget> SessionChromeWidgetClass;

	UPROPERTY(EditAnywhere, Category = "DIVE|Session Chrome", meta = (EditCondition = "bShowSessionChrome"))
	int32 ChromeViewportZOrder = 10;

	UPROPERTY(EditAnywhere, Category = "DIVE|Session Chrome", meta = (EditCondition = "bShowSessionChrome"))
	FDIVESessionChromeStyle ChromeStyle;
	UPROPERTY(EditAnywhere, Category = "DIVE|Outliner") FDIVEOutlinerStyle OutlinerStyle;

	UPROPERTY(EditAnywhere, Category = "DIVE|Input")
	bool bIgnoreMoveInputInSession = true;

	UPROPERTY(EditAnywhere, Category = "DIVE|Input")
	bool bOverrideCameraSensitivity = false;

	UPROPERTY(EditAnywhere, Category = "DIVE|Input",
	          meta = (ClampMin = "0.01", EditCondition = "bOverrideCameraSensitivity"))
	float OrbitSensitivity = 2.5f;

	UPROPERTY(EditAnywhere, Category = "DIVE|Input",
	          meta = (ClampMin = "0.01", EditCondition = "bOverrideCameraSensitivity"))
	float ZoomSensitivity = 40.f;

	UPROPERTY(EditAnywhere, Category = "DIVE|ContextMenu")
	int32 ViewportZOrder = 20;

	UPROPERTY(EditAnywhere, Category = "DIVE|ContextMenu")
	FDIVEContextMenuStyle MenuStyle;

	UPROPERTY(EditAnywhere, Category = "DIVE|ContextMenu", meta = (DisplayName = "Context Menu Widget Class"))
	TSubclassOf<UDIVEContextMenuWidget> ContextMenuWidgetClass;

	UPROPERTY(EditAnywhere, Category = "DIVE|Action|HUD", meta = (DisplayName = "Value Readout Widget Class"))
	TSubclassOf<UDIVEValueReadoutWidget> ValueReadoutWidgetClass;

	UPROPERTY(EditAnywhere, Category = "DIVE|Action|HUD")
	int32 ValueReadoutZOrder = 15;

  protected:
	UFUNCTION()
	void HandleSessionStarted(AActor *DeviceHost, class UDIVEInspectableComponent *Inspectable);

	UFUNCTION()
	void HandleSessionEnded(EDIVESessionEndReason Reason, AActor *DeviceHost);

	UFUNCTION()
	void HandleInteractionModeChanged(EDIVESessionInteractionMode NewMode);

	UFUNCTION()
	void HandleContextMenuVisibilityChanged(bool bIsOpen);

	UFUNCTION()
	void HandleContextMenuEntrySelected(UDIVEDeviceAction *Action, FName TargetKey, FName BindingId);

	UFUNCTION()
	void HandleContextMenuDismissed();
	UFUNCTION() void HandleOperationResult(const FDIVEActionResult &Result);

	UFUNCTION()
	void HandleInteractionValueChanged(UDIVEDeviceAction *Action, const FDIVEActionContext &Context,
	                                   const FDIVEInteractionValue &Value);

	UFUNCTION() void HandlePhysicalDriveEnded(const FDIVEDriveResult &Result);
	void BindSessionDelegates();
	void UnbindSessionDelegates();
	void BeginSessionPresentation();
	void ApplyPrimaryActionDragFromMouse();
	bool TryGetCursorScreenPosition(FVector2D &OutScreenPosition) const;
	void RoutePrimaryActionPressed(const FVector2D &ScreenPosition);
	void RoutePrimaryActionReleased();
	bool ShouldSuppressSessionInput() const;
	bool IsTextInputFocused() const;
	FDelegateHandle ApplicationDeactivateHandle;
	FDelegateHandle FocusChangingHandle;
	void HandleSlateFocusChanging(const FFocusEvent &Event, const FWeakWidgetPath &OldPath,
	                              const TSharedPtr<SWidget> &OldWidget, const FWidgetPath &NewPath,
	                              const TSharedPtr<SWidget> &NewWidget);

	UPROPERTY(Transient, Instanced) TObjectPtr<class UDIVEMonitorPresenter> Presenter;

	bool bOrbitKeyHeld = false;
	FVector2D PrimaryActionLastPosition = FVector2D::ZeroVector;
	bool bHasPrimaryCursorSample = false;
	void RebasePrimaryCursor();
	bool bSessionPresentationActive = false;
	bool bHasLastOrbitMousePosition = false;
	FVector2D LastOrbitMousePosition = FVector2D::ZeroVector;

	class UDIVEMonitorSession *GetSessionSubsystem() const;
	class APlayerController *GetLocalPlayerController() const;
	bool IsLocallyControlledOwner() const;
	void ClearSessionPresentation(APlayerController *PlayerController);
	void ApplyOrbitFromMouseDelta();
	void RefreshLocalControlState();
	void HandleGainedLocalControl();
	void HandleLostLocalControl();
	void ShutdownPhysicalDriveProviders();

	bool bWasLocallyControlled = false;
	bool bHasLocalControlSample = false;

	TWeakObjectPtr<class UDIVEMonitorSession> BoundSession;
	FDIVEDriveHandle PhysicalDriveHandle;
	UPROPERTY(Transient) TObjectPtr<UDIVEPawnPhysicalDriveProvider> ActivePhysicalDriveProvider;
	bool bBeginningPhysicalDrive = false;
};
