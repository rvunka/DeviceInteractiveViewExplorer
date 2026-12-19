// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DIVETargetQuery.h"
#include "DIVEHostCapabilities.h"
#include "DIVEActionReason.h"
#include "DIVETypes.h"
#include "Engine/HitResult.h"
#include "UObject/Object.h"

#include "DIVEDeviceAction.generated.h"

class AActor;
class UActorComponent;
class UPrimitiveComponent;
class UDIVEActionCondition;
class UDIVEDeviceAction;
class UDIVEActionExecutor;
struct FDIVEActionHookScope;
struct FDIVEActionPredicateScope;

UENUM(BlueprintType)
enum class EDIVEActionResourceScope : uint8
{
	Control,
	Part,
	Device
};

USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEActionContext
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	TWeakObjectPtr<UObject> HostOwner;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	TObjectPtr<AActor> DeviceHost = nullptr;

	/** Source component (Inspectable); typed weakly so Core stays Runtime-free. */
	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	TObjectPtr<UActorComponent> SourceComponent = nullptr;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	TObjectPtr<UPrimitiveComponent> Target = nullptr;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FName TargetKey = NAME_None;

	/** Slot that produced this invocation. None if the action was not resolved from a binding. */
	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FName BindingId = NAME_None;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FGuid PartId;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") EDIVEActionInputSource InputSource = EDIVEActionInputSource::Script;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FDIVEFocusTarget PickTarget;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FVector2D ScreenPosition = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FHitResult PickHit;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FVector ViewLocation = FVector::ZeroVector;
	/** True only when this context contains an initialized host view/ray sample. */
	UPROPERTY(BlueprintReadWrite, Category = "DIVE") bool bHasViewSample = false;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FRotator ViewRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FVector PickRayDir = FVector::ForwardVector;
};

/** Persistent context storage never owns scene objects. Resolve only for synchronous hooks/events. */
USTRUCT()
struct DIVECORE_API FDIVEActionContextSnapshot
{
	GENERATED_BODY()
	void Capture(const FDIVEActionContext &Context);
	FDIVEActionContext Resolve() const;
	bool HasLostTarget() const
	{
		return bHadTarget && !Target.IsValid();
	}

  private:
	UPROPERTY(Transient) FDIVEActionContext Metadata;
	UPROPERTY(Transient) TWeakObjectPtr<AActor> DeviceHost;
	UPROPERTY(Transient) TWeakObjectPtr<UActorComponent> SourceComponent;
	UPROPERTY(Transient) TWeakObjectPtr<UPrimitiveComponent> Target;
	UPROPERTY(Transient) TWeakObjectPtr<UPrimitiveComponent> PickPrimitive;
	UPROPERTY(Transient) TWeakObjectPtr<USceneComponent> PickAnchor;
	bool bHadTarget = false;
};

UENUM(BlueprintType)
enum class EDIVEActionPresentation : uint8
{
	/** Visible in camera session and standing-VR / headless host menus. */
	Both UMETA(DisplayName = "Both"),
	/** Camera session only (Focus, Isolate, orbit chrome). Hidden from standing-VR menus. */
	Session UMETA(DisplayName = "Session Only"),
	/** Standing-VR / headless host only. Hidden from the camera-session Slate menu. */
	World UMETA(DisplayName = "World Only")
};

/** True when ActionPres should appear for a Session or World menu builder. */
inline bool ActionMatchesPresentationFilter(const EDIVEActionPresentation ActionPres,
                                            const EDIVEActionPresentation ForContext)
{
	if (ActionPres == EDIVEActionPresentation::Both)
	{
		return true;
	}
	return ActionPres == ForContext;
}

USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEActionDisplayState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "DIVE") EDIVEActionReason Reason = EDIVEActionReason::None;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FText DisplayName;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	bool bEnabled = true;

	/** false = omit from menu (not merely disable). */
	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	bool bVisible = true;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	bool bChecked = false;
};

UENUM(BlueprintType)
enum class EDIVEInteractionValueUnit : uint8
{
	None UMETA(DisplayName = "None"),
	Degrees UMETA(DisplayName = "Degrees"),
	Turns UMETA(DisplayName = "Turns"),
	Centimeters UMETA(DisplayName = "Centimeters")
};

/** Numeric payload for a continuous gesture. Normalized is always 0..1; Absolute is the domain number. */
USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEInteractionValue
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	float Normalized = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	float Absolute = 0.f;

	/** 0 = readout omits a max (e.g. unlimited rotary). */
	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	float AbsoluteMax = 0.f;

	/** Explicit domain endpoints; AbsoluteMax is an endpoint when this is true. */
	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	bool bHasDomainRange = false;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	float AbsoluteMin = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	EDIVEInteractionValueUnit Unit = EDIVEInteractionValueUnit::None;

	/**
	 * When non-empty, FormatInteractionValueReadout prefers domain formatting
	 * (`{Label}: {Absolute} {Suffix}` / with max) over the Unit glyph.
	 */
	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FText DisplaySuffix;
};

/** Per-frame payload for continuous hold/drag updates (cursor, ray, view). */
USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEInteractionUpdate
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FVector2D ScreenPosition = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FVector2D ScreenDelta = FVector2D::ZeroVector;

	/** A screen producer supplied this sample, including an intentional zero delta.
	 * Ray-only hosts leave false; camera/parent motion then remains distinguishable from mouse motion. */
	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	bool bHasScreenSample = false;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	float DeltaTime = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FVector ViewLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FRotator ViewRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadWrite, Category = "DIVE")
	FVector PickRayDir = FVector::ForwardVector;
};

namespace DIVE
{
DIVECORE_API FText FormatInteractionValueReadout(const FText &Label, const FDIVEInteractionValue &Value);
}

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDIVEActionExecuted, UDIVEDeviceAction *, Action,
                                             const FDIVEActionContext &, Context);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnDIVEActionValueChanged, UDIVEDeviceAction *, Action,
                                               const FDIVEActionContext &, Context, const FDIVEInteractionValue &,
                                               Value);

UCLASS(Abstract, Blueprintable, BlueprintType, EditInlineNew, DefaultToInstanced,
       meta = (DisplayName = "DIVE Action Condition"))
class DIVECORE_API UDIVEActionCondition : public UObject
{
	GENERATED_BODY()

  public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Condition")
	bool Evaluate(const FDIVEActionContext &Context) const;
	virtual bool Evaluate_Implementation(const FDIVEActionContext &Context) const;
};

/** Authoring parameters and per-execution hooks. Persistent control state belongs to the device. */
UCLASS(Abstract, Blueprintable, BlueprintType, EditInlineNew, DefaultToInstanced)
class DIVECORE_API UDIVEDeviceAction : public UObject
{
	GENERATED_BODY()

  public:
	/** Development actions must never be serialized in a production Catalog. */
	virtual bool IsDevelopmentOnly() const
	{
		return false;
	}
	/** Empty = class display name. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Action")
	FText DisplayName;

	UPROPERTY(
	    EditAnywhere, BlueprintReadWrite, Category = "Action",
	    meta =
	        (ToolTip =
	             "Session = camera DIVE menu only. World = standing-VR / headless host only. Both = default for catalog ops."))
	EDIVEActionPresentation Presentation = EDIVEActionPresentation::Both;

	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Action",
	          meta = (ToolTip = "Optional. None = always show. DIVE Action Condition BP for Evaluate."))
	TObjectPtr<UDIVEActionCondition> Condition;

	/**
	 * Optional retarget for who moves / who Execute uses as Context.Target.
	 * Empty = keep the picked primitive. Does not change PickTarget (Focus/Isolate stay on the hit).
	 * Prefer Component Name or Tag of the driven mesh — not PartId of an anchor.
	 */
	UPROPERTY(
	    EditAnywhere, BlueprintReadWrite, Category = "Action|Drive Target",
	    meta =
	        (ToolTip =
	             "Empty = drive/execute the picked primitive. Otherwise resolve to one mesh (socket→lever). Query only — no component picker (Catalog DuplicateObject)."))
	FDIVETargetQuery DriveTarget;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Action",
	          meta = (Bitmask, BitmaskEnum = "/Script/DIVECore.EDIVEHostCapability"))
	int32 RequiredCapabilities = int32(EDIVEHostCapability::Mutate);
	/** Custom mutations conservatively reserve the entire registered part unless narrowed explicitly. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Action|Resources")
	EDIVEActionResourceScope ResourceScope = EDIVEActionResourceScope::Part;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Action|Resources")
	TArray<FDIVETargetQuery> AdditionalResources;

	/** Device mutations reserve the resolved target (or device for targetless operations). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Action")
	bool bRequiresTargetClaim = true;

	/** Fan-out from UDIVEInspectableComponent::NotifyActionExecuted after a successful Execute/Begin. */
	UPROPERTY(BlueprintAssignable, Category = "Action")
	FOnDIVEActionExecuted OnExecuted;

	virtual UWorld *GetWorld() const override;
	virtual void ProcessEvent(UFunction *Function, void *Parameters) override;

	/** Injected by FDIVEActionWorldScope when Outer has no world (templates, tests). */
	void SetExecutionWorld(UWorld *InWorld)
	{
		ExecutionWorld = InWorld;
	}
	UWorld *GetExecutionWorld() const
	{
		return ExecutionWorld.Get();
	}

	virtual void ResetExecutionState()
	{
		ExecutionWorld.Reset();
		OnExecuted.Clear();
	}
	void SetDefinitionSource(const UDIVEDeviceAction *Source)
	{
		DefinitionSource = Source;
		bDefinitionCopy = true;
	}
	const UDIVEDeviceAction *GetDefinitionSource() const
	{
		return bDefinitionCopy ? DefinitionSource.Get() : this;
	}

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Action")
	bool CanExecute(const FDIVEActionContext &Context) const;
	virtual bool CanExecute_Implementation(const FDIVEActionContext &Context) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Action")
	FDIVEActionDisplayState GetDisplayState(const FDIVEActionContext &Context) const;
	virtual FDIVEActionDisplayState GetDisplayState_Implementation(const FDIVEActionContext &Context) const;

  protected:
	UFUNCTION(BlueprintNativeEvent, Category = "Action", meta = (BlueprintProtected = "true"))
	bool Execute(const FDIVEActionContext &Context);

  protected:
	virtual bool Execute_Implementation(const FDIVEActionContext &Context);

  public:
	FText GetResolvedDisplayName() const;

  private:
	friend struct FDIVEActionHookScope;
	friend class UDIVEActionExecutor;
	friend struct FDIVEActionPredicateScope;
	TOptional<bool> PreparedCondition;
	bool EvaluateOwnCondition(const FDIVEActionContext &Context) const;
	bool DispatchExecute(const FDIVEActionContext &Context);
	FName AuthorizedHook;
	TWeakObjectPtr<UWorld> ExecutionWorld;
	TWeakObjectPtr<const UDIVEDeviceAction> DefinitionSource;
	bool bDefinitionCopy = false;
};

/** RAII: binds Action's execution world for the duration of the scope, then restores the previous world. */
struct DIVECORE_API FDIVEActionWorldScope
{
	FDIVEActionWorldScope(UDIVEDeviceAction *InAction, UWorld *InWorld) : Action(InAction)
	{
		if (Action)
		{
			PreviousWorld = Action->GetExecutionWorld();
			Action->SetExecutionWorld(InWorld);
		}
	}

	~FDIVEActionWorldScope()
	{
		if (Action)
		{
			Action->SetExecutionWorld(PreviousWorld.Get());
		}
	}

	FDIVEActionWorldScope(const FDIVEActionWorldScope &) = delete;
	FDIVEActionWorldScope &operator=(const FDIVEActionWorldScope &) = delete;

  private:
	UDIVEDeviceAction *Action = nullptr;
	TWeakObjectPtr<UWorld> PreviousWorld;
};

/** Hold/drag action (Begin / Update / End). */
UCLASS(Abstract, Blueprintable, BlueprintType, EditInlineNew, DefaultToInstanced)
class DIVECORE_API UDIVEContinuousDeviceAction : public UDIVEDeviceAction
{
	GENERATED_BODY()

  public:
	UPROPERTY(BlueprintAssignable, Category = "Action")
	FOnDIVEActionValueChanged OnValueChanged;
	virtual void ResetExecutionState() override
	{
		Super::ResetExecutionState();
		OnValueChanged.Clear();
		NotifyInteractionCompleted();
	}

  protected:
	UFUNCTION(BlueprintNativeEvent, Category = "Action", meta = (BlueprintProtected = "true"))
	bool BeginInteraction(const FDIVEActionContext &Context);

  protected:
	virtual bool BeginInteraction_Implementation(const FDIVEActionContext &Context);

  protected:
	UFUNCTION(BlueprintNativeEvent, Category = "Action", meta = (BlueprintProtected = "true"))
	void UpdateInteraction(const FDIVEInteractionUpdate &Update);

  protected:
	virtual void UpdateInteraction_Implementation(const FDIVEInteractionUpdate &Update);

  protected:
	UFUNCTION(BlueprintNativeEvent, Category = "Action", meta = (BlueprintProtected = "true"))
	void EndInteraction(bool bCommit);

  protected:
	virtual void EndInteraction_Implementation(bool bCommit);

  public:
	UFUNCTION(BlueprintCallable, Category = "Action")
	bool IsInteractionActive() const
	{
		return bInteractionActive;
	}

	/** Called by the session before Begin so NotifyInteractionValue / NotifyValueChanged in Begin has Context. */
	void MarkInteractionActive(const FDIVEActionContext &Context = FDIVEActionContext());
	UFUNCTION(BlueprintPure, Category = "Action")
	FDIVEActionContext GetInteractionContext() const;

	UFUNCTION(
	    BlueprintCallable, Category = "Action",
	    meta =
	        (ToolTip = "Broadcast OnValueChanged with Normalized only (Unit = None). Context is the one from Begin."))
	void NotifyValueChanged(float NormalizedValue);

	UFUNCTION(
	    BlueprintCallable, Category = "Action",
	    meta =
	        (ToolTip = "Broadcast OnValueChanged with Absolute + Unit for the value HUD. Normalized is clamped 0..1."))
	void NotifyInteractionValue(const FDIVEInteractionValue &Value);

	UFUNCTION(BlueprintCallable, Category = "Action",
	          meta = (ToolTip = "Self-complete; session closes the continuous slot on the next update."))
	void NotifyInteractionCompleted();

  protected:
	virtual bool Execute_Implementation(const FDIVEActionContext &Context) override;

  protected:
	UPROPERTY(Transient)
	bool bInteractionActive = false;

  private:
	friend class UDIVEActionExecutor;
	bool DispatchBegin(const FDIVEActionContext &Context);
	void DispatchUpdate(const FDIVEInteractionUpdate &Update);
	void DispatchEnd(bool bCommit);

	UPROPERTY(Transient) FDIVEActionContextSnapshot ActiveContext;
};

USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEContextMenuEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "DIVE") EDIVEActionReason Reason = EDIVEActionReason::None;

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	TObjectPtr<UDIVEDeviceAction> Action = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	bool bEnabled = true;

	/** True when the action is in a "checked" (active/on) state. Widgets should render a checkmark or similar
	 * indicator. */
	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	bool bChecked = false;

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	FName TargetKey = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	FName BindingId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	bool bIsSeparator = false;
};

/** Only the executor can authorize an individual hook. Event callbacks do not inherit permission. */
struct DIVECORE_API FDIVEActionHookScope
{
	~FDIVEActionHookScope();
	FDIVEActionHookScope(const FDIVEActionHookScope &) = delete;
	FDIVEActionHookScope &operator=(const FDIVEActionHookScope &) = delete;

  private:
	friend class UDIVEActionExecutor;
	FDIVEActionHookScope(UDIVEDeviceAction *InAction, FName Hook);
	UDIVEDeviceAction *Action = nullptr;
	FName Previous;
};

/** One condition evaluation per Prepare, reused by legacy display/CanExecute adapters. */
struct DIVECORE_API FDIVEActionPredicateScope
{
	~FDIVEActionPredicateScope();
	FDIVEActionPredicateScope(const FDIVEActionPredicateScope &) = delete;
	FDIVEActionPredicateScope &operator=(const FDIVEActionPredicateScope &) = delete;

  private:
	friend class UDIVEActionExecutor;
	FDIVEActionPredicateScope(UDIVEDeviceAction *InAction, bool Result);
	UDIVEDeviceAction *Action = nullptr;
	TOptional<bool> Previous;
};
