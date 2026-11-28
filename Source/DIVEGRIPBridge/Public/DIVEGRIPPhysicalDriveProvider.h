// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "DIVEPawnPhysicalDriveProvider.h"
#include "DIVEPawnPhysicalDrive.h"
#include "DIVETypes.h"
#include "Engine/EngineTypes.h"
#include "Math/Vector2D.h"

#include "DIVEGRIPPhysicalDriveProvider.generated.h"

class APlayerController;
class UDIVEPlayerComponent;
class UDIVEInspectableComponent;
class UDIVEMonitorSession;
class UGRIPHandComponent;
class UGRIPRigComponent;
struct FDIVEGRIPProviderState;
struct FDIVEGRIPProviderStateDeleter
{
	void operator()(FDIVEGRIPProviderState *State) const;
};

UCLASS(EditInlineNew, DefaultToInstanced, CollapseCategories, DisplayName = "DIVE GRIP Physical Drive")
class DIVEGRIPBRIDGE_API UDIVEGRIPPhysicalDriveProvider : public UDIVEPawnPhysicalDriveProvider,
                                                          public IDIVEPawnPhysicalDrive
{
	GENERATED_BODY()

  public:
	UDIVEGRIPPhysicalDriveProvider();
	virtual ~UDIVEGRIPPhysicalDriveProvider() override;

	virtual void InitializeOnPawn(AActor *Owner) override;
	virtual void ShutdownOnPawn() override;
	virtual void TickDrive(float DeltaTime) override;
	virtual bool HasPhysicalBackend() const override;
	virtual EDIVEActionReason ValidateSetup(AActor *Owner, FString &Error) const override;
	/** Same Rig/Hand handoff, preserving the Part claim continuously. */

	UPROPERTY(EditAnywhere, Category = "DIVE|GRIP",
	          meta = (DisplayName = "GRIP Hand", UseComponentPicker,
	                  AllowedClasses = "/Script/GRIPRuntime.GRIPHandComponent",
	                  ToolTip = "Optional explicit Hand; it must match the selected Rig and Slot on this Pawn."))
	FComponentReference GripHandComponent;

	UPROPERTY(EditAnywhere, Category = "DIVE|GRIP",
	          meta = (UseComponentPicker, AllowedClasses = "/Script/GRIPRuntime.GRIPRigComponent"))
	FComponentReference GripRigComponent;

	UPROPERTY(
	    EditAnywhere, Category = "DIVE|GRIP",
	    meta = (DisplayName = "GRIP Hand Name",
	            ToolTip = "Fallback when the Hand picker is empty. Convention: GRIP Hand Dive. No sole-Hand hijack."))
	FName GripHandComponentName = TEXT("GRIP Hand Dive");

	UPROPERTY(
	    EditAnywhere, Category = "DIVE|GRIP",
	    meta =
	        (DisplayName = "GRIP Rig Slot",
	         ToolTip =
	             "Slot on the explicitly selected Rig. Missing Dive slots are created through the public Rig API without replacing authored slots."))
	FName GripRigSlotId = TEXT("Dive");

	/** Hide GRIP hand target/physics proxy spheres for the duration of a DIVE session. */
	UPROPERTY(
	    EditAnywhere, Category = "DIVE|GRIP",
	    meta =
	        (ToolTip =
	             "Hides proxies only on the selected local Rig. Visibility leases restore authored flags after the last owner releases."))
	bool bHideGripHandProxiesDuringDiveSession = true;

	virtual bool CanBeginPawnPhysicalDrive_Implementation(const FDIVEPawnPhysicalDriveContext &Context) const override;
	virtual bool BeginPawnPhysicalDrive_Implementation(const FDIVEPawnPhysicalDriveContext &Context) override;
	virtual void EndPawnPhysicalDrive_Implementation(bool bCommit) override;
	virtual void HandlePawnPhysicalManualRotatePressed_Implementation() override;
	virtual void HandlePawnPhysicalManualRotateReleased_Implementation() override;
	virtual void HandlePawnPhysicalGrabHoldDistanceScroll_Implementation(float WheelDelta) override;

  protected:
	virtual bool TransferDriveBackend(UDIVEPawnPhysicalDriveProvider *Successor) override;
	bool TransferDriveTo(UDIVEGRIPPhysicalDriveProvider *Successor);
	virtual void ApplyDriveFrame(const FDIVEInteractionUpdate &Frame) override;
	UFUNCTION()
	void HandleDiveSessionStarted(AActor *DeviceHost, UDIVEInspectableComponent *Inspectable);

	UFUNCTION()
	void HandleDiveSessionEnded(EDIVESessionEndReason Reason, AActor *DeviceHost);

	UGRIPHandComponent *ResolveGripHand() const;
	UDIVEPlayerComponent *ResolveDivePlayer() const;
	APlayerController *ResolvePlayerController() const;
	bool IsLocallyControlledOwner() const;
	bool TryGetCursorScreenPosition(FVector2D &OutScreenPosition) const;
	bool ResolveHandTargetFromScreen(const FVector2D &ScreenPosition, FVector &OutWorldLocation) const;
	void UpdateHandTargetFromCursor();
	void ApplyManualRotationFromMouse();
	bool TryEnterManualRotateMouseCapture();
	void ExitManualRotateMouseCapture();
	void ConfigureHandDriveTickOrder();
	void ClearHandDriveTickOrder();
	void SuspendGripAimUpdates();
	UFUNCTION()
	void HandleGrabStateChanged(UPrimitiveComponent *Primitive, bool bIsGrabbing);
	void RestoreGripAimUpdates();
	void ApplyHandWorldTransform(const FTransform &WorldTransform);
	void EnsureDiveHand();
	AActor *GetPawnOwner() const;
	void BindDiveSessionDelegates();
	void UnbindDiveSessionDelegates();
	void CollectGripHands(TArray<UGRIPHandComponent *> &OutHands) const;
	void SyncGripHandProxyVisibilityToDiveSession();
	UDIVEMonitorSession *ResolveDiveSessionSubsystem() const;

	// The public/UHT schema stays independent of optional GRIP types.
	TUniquePtr<FDIVEGRIPProviderState, FDIVEGRIPProviderStateDeleter> BackendState;

	FName CachedDriveSlotId;
	int32 CachedDriveToken = 0;

	bool bDriving = false;
	bool bSuspendedAimUpdates = false;
	bool bManualRotateMouseCaptureActive = false;
	bool bHasLastHoldScreen = false;
	bool bSawManualRotate = false;
	bool bRestoreHoldCursor = false;
	bool bPreservedShowMouseCursorDuringRotate = false;
	bool bDiveSessionActive = false;
	mutable bool bLoggedUnresolvedHand = false;
	FVector2D LastHoldScreen = FVector2D::ZeroVector;
	EMouseCaptureMode PreservedMouseCaptureModeDuringRotate = EMouseCaptureMode::CapturePermanently;
	float GrabHoldDistance = 0.f;
};
