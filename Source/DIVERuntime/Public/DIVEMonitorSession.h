// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "DIVEActionExecution.h"
#include "DIVEDeviceAction.h"
#include "DIVEPawnPhysicalDrive.h"
#include "DIVETypes.h"
#include "Engine/HitResult.h"
#include "DIVEMonitorSession.generated.h"

class ADIVECameraRig;
class UDIVEInspectableComponent;
class UMaterialInterface;
class UPrimitiveComponent;
class UWidgetInteractionComponent;
class AActor;
class APlayerController;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDIVESessionStarted, AActor *, DeviceHost, UDIVEInspectableComponent *,
                                             Inspectable);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDIVESessionEnded, EDIVESessionEndReason, Reason, AActor *, DeviceHost);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDIVEFocusChanged, const FDIVEFocusTarget &, FocusTarget);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDIVEContextMenuVisibilityChanged, bool, bIsOpen);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDIVEOperationResult, const FDIVEActionResult &, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDIVEInteractionModeChanged, EDIVESessionInteractionMode, NewMode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnDIVEInteractionValueChanged, UDIVEDeviceAction *, Action,
                                               const FDIVEActionContext &, Context, const FDIVEInteractionValue &,
                                               Value);

struct FDIVESessionFocusOps;
struct FDIVESessionIsolationOps;
struct FDIVESessionPhysicalDriveOps;
struct FDIVESessionPickOps;
struct FDIVESessionWidgetPointerOps;

UCLASS()
class DIVERUNTIME_API UDIVEMonitorSession : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

  public:
	/** Lifetime identity for presentation callbacks; changes when a session ends/restarts. */
	uint64 GetSessionGeneration() const
	{
		return SessionGeneration;
	}

	virtual void Initialize(FSubsystemCollectionBase &Collection) override;
	virtual void Deinitialize() override;
	APlayerController *GetSessionController() const;
	static UDIVEMonitorSession *ForController(APlayerController *Controller);
	static TArray<UDIVEMonitorSession *> ForDevice(const UDIVEInspectableComponent *Device);
	/** Legacy adapter: succeeds only with one eligible local player. */
	static UDIVEMonitorSession *ForUniqueLocalPlayer(const UWorld *World);

	UFUNCTION(BlueprintPure, Category = "DIVE")
	bool IsSessionActive() const
	{
		return SessionState == EDIVESessionState::Active;
	}

	UFUNCTION(BlueprintPure, Category = "DIVE")
	AActor *GetActiveDeviceHost() const
	{
		return ActiveDeviceHost.Get();
	}

	FDIVEActionHostHandle GetActionHost(UDIVEInspectableComponent *Device) const;
	UFUNCTION(BlueprintPure, Category = "DIVE")
	UDIVEInspectableComponent *GetActiveInspectable() const
	{
		return ActiveInspectable.Get();
	}

	UFUNCTION(BlueprintPure, Category = "DIVE")
	ADIVECameraRig *GetActiveCameraRig() const
	{
		return ActiveCameraRig.Get();
	}

	UFUNCTION(BlueprintPure, Category = "DIVE")
	FDIVEFocusTarget GetFocusedTarget() const
	{
		return FocusedTarget;
	}

	UFUNCTION(BlueprintPure, Category = "DIVE")
	bool IsIsolationActive() const
	{
		return bIsolationActive;
	}

	UFUNCTION(BlueprintPure, Category = "DIVE")
	FDIVEFocusTarget GetIsolationTarget() const
	{
		return IsolationTarget;
	}

	UFUNCTION(BlueprintPure, Category = "DIVE")
	bool IsIsolationActiveForTarget(const FDIVEFocusTarget &Target) const;

	/** True while a session continuous gesture is live (Interact catalog hold or Physical pawn GRIP). */
	UFUNCTION(BlueprintPure, Category = "DIVE|Session")
	bool IsSessionGestureActive() const;
	UFUNCTION(BlueprintPure, Category = "DIVE|Execution")
	UDIVEActionExecution *GetActiveActionExecution() const
	{
		return ContinuousSlot.Execution.Get();
	}

	/** Call from PrimaryActionReleased after menu-started continuous Begin. */
	bool ConsumeIgnoreNextPrimaryActionRelease();

	UFUNCTION(BlueprintPure, Category = "DIVE|Session")
	bool IsPawnPhysicalDriveActive() const;

	UFUNCTION(BlueprintPure, Category = "DIVE|Session")
	EDIVESessionInteractionMode GetInteractionMode() const
	{
		return InteractionMode;
	}

	UFUNCTION(BlueprintCallable, Category = "DIVE|Session")
	void SetInteractionMode(EDIVESessionInteractionMode NewMode);

	UFUNCTION(BlueprintCallable, Category = "DIVE")
	bool TryBeginSession(AActor *DeviceHost, UDIVEInspectableComponent *Inspectable, const FDIVESessionParams &Params);
	UFUNCTION(BlueprintCallable, Category = "DIVE")
	FDIVEActionResult RequestInspection(AActor *DeviceHost, UDIVEInspectableComponent *Inspectable,
	                                    const FDIVESessionParams &Params);

	UFUNCTION(BlueprintCallable, Category = "DIVE")
	void EndSession(EDIVESessionEndReason Reason = EDIVESessionEndReason::UserExit);

	UPROPERTY(BlueprintAssignable, Category = "DIVE|Session")
	FOnDIVESessionStarted OnSessionStarted;

	UPROPERTY(BlueprintAssignable, Category = "DIVE|Session")
	FOnDIVESessionEnded OnSessionEnded;

	UPROPERTY(BlueprintAssignable, Category = "DIVE|Session")
	FOnDIVEFocusChanged OnFocusChanged;

	UPROPERTY(BlueprintAssignable, Category = "DIVE|ContextMenu")
	FOnDIVEContextMenuVisibilityChanged OnContextMenuVisibilityChanged;
	UPROPERTY(BlueprintAssignable, Category = "DIVE|Session") FOnDIVEOperationResult OnOperationResult;
	void RefreshContextMenu();

	UPROPERTY(BlueprintAssignable, Category = "DIVE|Session")
	FOnDIVEInteractionModeChanged OnInteractionModeChanged;

	UPROPERTY(BlueprintAssignable, Category = "DIVE|Action")
	FOnDIVEInteractionValueChanged OnInteractionValueChanged;

	UFUNCTION(BlueprintCallable, Category = "DIVE")
	void ApplyOrbitInput(const FVector2D &Delta);

	UFUNCTION(BlueprintCallable, Category = "DIVE")
	void ApplyZoomInput(float Delta);

	UFUNCTION(BlueprintCallable, Category = "DIVE")
	void ConfigureActiveCameraInput(float OrbitSensitivity, float ZoomSensitivity);

	UFUNCTION(BlueprintCallable, Category = "DIVE")
	void ApplyCameraInputFromInspectable();

	UFUNCTION(BlueprintCallable, Category = "DIVE")
	bool FocusAtScreenPosition(const FVector2D &ScreenPosition, APlayerController *PlayerController);

	UFUNCTION(BlueprintCallable, Category = "DIVE|Pick")
	bool ResolvePickAtScreenPosition(const FVector2D &ScreenPosition, APlayerController *PlayerController,
	                                 FDIVEFocusTarget &OutPickTarget) const;

	UFUNCTION(BlueprintCallable, Category = "DIVE|Pick")
	bool ExecutePrimaryActionAtScreenPosition(const FVector2D &ScreenPosition, APlayerController *PlayerController);

	UFUNCTION(BlueprintCallable, Category = "DIVE|Pick")
	void UpdatePickHover(const FVector2D &ScreenPosition, APlayerController *PlayerController);

	UFUNCTION(BlueprintCallable, Category = "DIVE|Pick")
	void ClearPickHover();

	/** Release an in-flight world-panel pointer press. */
	void ReleaseWidgetPointer();
	UFUNCTION(BlueprintPure, Category = "DIVE|Pick")
	bool HasWidgetPointerCapture() const
	{
		return bWidgetPointerPressed;
	}

	UFUNCTION(BlueprintCallable, Category = "DIVE")
	bool FocusTarget(const FDIVEFocusTarget &Target, bool bPushToStack = true);

	UFUNCTION(BlueprintCallable, Category = "DIVE")
	bool NavigateBack();

	UFUNCTION(BlueprintPure, Category = "DIVE")
	bool CanNavigateBack() const
	{
		return IsSessionActive() && FocusStack.Num() > 1;
	}

	UFUNCTION(BlueprintPure, Category = "DIVE|ContextMenu")
	bool IsContextMenuOpen() const
	{
		return bContextMenuOpen;
	}

	/** Opens the menu at the screen position. Returns true if the menu is open after the call (false if toggled closed
	 * or build failed). */
	UFUNCTION(BlueprintCallable, Category = "DIVE|ContextMenu")
	bool OpenContextMenuAtScreenPosition(const FVector2D &ScreenPosition, APlayerController *PlayerController);

	/** Same menu as world RMB, for a synthetic pick (outliner row). Replaces an already-open menu. */
	bool OpenContextMenuForPick(const FDIVEFocusTarget &PickTarget, const FVector2D &ScreenPosition);

	UFUNCTION(BlueprintCallable, Category = "DIVE|ContextMenu")
	bool ExecuteContextMenuAction(UDIVEDeviceAction *Action, FName TargetKey = NAME_None, FName BindingId = NAME_None);

	UFUNCTION(BlueprintCallable, Category = "DIVE|ContextMenu")
	void CloseContextMenu();

	const TArray<FDIVEContextMenuEntry> &GetContextMenuEntries() const
	{
		return ContextMenuEntries;
	}

	FVector2D GetContextMenuScreenPosition() const
	{
		return ContextMenuScreenPosition;
	}

	UFUNCTION(BlueprintCallable, Category = "DIVE")
	bool ToggleIsolateFocused();

	UFUNCTION(BlueprintCallable, Category = "DIVE")
	bool ToggleIsolationForTarget(const FDIVEFocusTarget &Target);

	UFUNCTION(
	    BlueprintCallable, Category = "DIVE|ContextMenu|Admin",
	    meta = (DeprecatedFunction,
	            DeprecationMessage = "Compatibility entry point is disabled; use explicit RuntimeDev debug actions"))
	bool ToggleMeshPhysicsForTarget(const FDIVEFocusTarget &Target);

	UFUNCTION(
	    BlueprintCallable, Category = "DIVE|ContextMenu|Admin",
	    meta = (DeprecatedFunction,
	            DeprecationMessage = "Compatibility entry point is disabled; use explicit RuntimeDev debug actions"))
	bool DeleteMeshForTarget(const FDIVEFocusTarget &Target);

	UFUNCTION(BlueprintCallable, Category = "DIVE")
	void ClearIsolation();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Session")
	bool TryBeginPawnGrabAtScreenPosition(const FVector2D &ScreenPosition, APlayerController *PlayerController);

	/** Ticks the session continuous slot (Interact hold). Pawn GRIP ticks on the provider. */
	UFUNCTION(BlueprintCallable, Category = "DIVE|Session")
	void UpdateActiveInteraction(const FDIVEInteractionUpdate &Update);

	UFUNCTION(BlueprintCallable, Category = "DIVE|Session")
	void EndSessionGesture(bool bCommit);

	UFUNCTION(BlueprintCallable, Category = "DIVE|Session")
	void HandleActivePawnPhysicalManualRotatePressed();

	UFUNCTION(BlueprintCallable, Category = "DIVE|Session")
	void HandleActivePawnPhysicalManualRotateReleased();

	bool TryBeginContinuousAction(UDIVEContinuousDeviceAction *Action, const FDIVEActionContext &Context,
	                              FDIVEActionResult *OutResult = nullptr);

	/** Ends the session gesture only when it is this action (catalog copy rebuild). */
	void EndSessionGestureIfAction(const UDIVEDeviceAction *Action, bool bCommit);

	void NotifyInteractionValueChanged(UDIVEDeviceAction *Action, const FDIVEActionContext &Context,
	                                   const FDIVEInteractionValue &Value);
	void HandleWorldBeginTearDown(UWorld *InWorld);

	UFUNCTION()
	void HandleContinuousActionValueChanged(UDIVEDeviceAction *Action, const FDIVEActionContext &Context,
	                                        const FDIVEInteractionValue &Value);

	friend struct FDIVESessionFocusOps;
	friend struct FDIVESessionIsolationOps;
	friend struct FDIVESessionPhysicalDriveOps;
	friend struct FDIVESessionPickOps;
	friend struct FDIVESessionWidgetPointerOps;

  private:
	enum class EDIVEActivePhysicalDriveKind : uint8
	{
		None,
		PawnDrive,
		ContinuousAction
	};

	struct FSessionCommand
	{
		bool bBegin = false;
		bool bSetMode = false;
		EDIVESessionInteractionMode Mode = EDIVESessionInteractionMode::Interact;
		TWeakObjectPtr<AActor> Host;
		TWeakObjectPtr<UDIVEInspectableComponent> Device;
		FDIVESessionParams Params;
		uint64 Generation = 0;
		EDIVESessionEndReason Reason = EDIVESessionEndReason::UserExit;
	};
	TArray<FSessionCommand> SessionCommands;
	bool bDrainingSession = false;
	bool bDispatchingPointer = false;
	bool bPendingPointerRelease = false;
	void DrainSessionCommands();
	bool ApplyBeginSession(AActor *Host, UDIVEInspectableComponent *Device, const FDIVESessionParams &Params);
	void ApplyEndSession(EDIVESessionEndReason Reason);
	void ApplyInteractionMode(EDIVESessionInteractionMode Mode);
	EDIVESessionState SessionState = EDIVESessionState::Inactive;
	bool bEndingSession = false;
	bool bEndingGesture = false;
	uint64 SessionGeneration = 0;

	TWeakObjectPtr<AActor> ActiveDeviceHost;
	TWeakObjectPtr<UDIVEInspectableComponent> ActiveInspectable;
	TWeakObjectPtr<ADIVECameraRig> ActiveCameraRig;
	TWeakObjectPtr<AActor> PreviousViewTarget;

	FDIVEFocusTarget FocusedTarget = FDIVEFocusTarget::MakeDeviceRoot();
	TArray<FDIVEFocusTarget> FocusStack;

	bool bIsolationActive = false;
	FDIVEFocusTarget IsolationTarget = FDIVEFocusTarget::MakeDeviceRoot();

	struct FIsolatedPrimitiveRecord
	{
		TWeakObjectPtr<UPrimitiveComponent> Primitive;
		bool bWasHiddenInView = false;
	};
	TArray<FIsolatedPrimitiveRecord> IsolatedHiddenPrimitives;

	EDIVEActivePhysicalDriveKind ActivePhysicalDriveKind = EDIVEActivePhysicalDriveKind::None;
	TWeakInterfacePtr<IDIVEPawnPhysicalDrive> ActivePawnPhysicalDrive;
	FDIVEContinuousActionSlot ContinuousSlot;

	EDIVESessionInteractionMode InteractionMode = EDIVESessionInteractionMode::Interact;

	float SessionDefaultOrbitDistance = DIVE::kDefaultOrbitDistance;

	bool bContextMenuOpen = false;
	FDIVEFocusTarget ContextMenuPickTarget;
	TArray<FDIVEContextMenuEntry> ContextMenuEntries;
	FVector2D ContextMenuScreenPosition = FVector2D::ZeroVector;
	FHitResult ContextMenuPickHit;
	bool bIgnoreNextPrimaryActionRelease = false;

	TWeakObjectPtr<UPrimitiveComponent> PickHoverPrimitive;
	/** Owner-only hover mesh; the source primitive material is never replaced. */
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> HoverPresentation;

	/** Last Interact pick for this cursor/view. Widget pointer reuses it instead of tracing again. */
	FHitResult CachedInteractPickHit;
	bool bHasCachedInteractPick = false;

	TWeakObjectPtr<UWidgetInteractionComponent> WidgetPointer;
	bool bWidgetPointerPressed = false;
	TWeakObjectPtr<class UWidgetComponent> PressedWidget;

	bool ResolvePickAtScreenPositionWithHit(const FVector2D &ScreenPosition, APlayerController *PlayerController,
	                                        FDIVEFocusTarget &OutPickTarget, FHitResult &OutHit) const;

	bool BuildContextMenuEntries(const FVector2D &ScreenPosition, APlayerController *PlayerController,
	                             TArray<FDIVEContextMenuEntry> &OutEntries, FDIVEFocusTarget &OutPickTarget,
	                             FHitResult &OutPickHit) const;

	uint64 ContextMenuRevision = MAX_uint64;
	uint64 ContextMenuClaimsRevision = MAX_uint64;
	bool ExecuteResolvedAction(UDIVEDeviceAction *Action, const FDIVEActionContext &Context,
	                           bool bSetIgnoreNextReleaseIfContinuous);
};
