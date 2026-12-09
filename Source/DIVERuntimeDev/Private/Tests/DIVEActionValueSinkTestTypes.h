// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "DIVEDeviceAction.h"
#include "DIVEActionProtocol.h"
#include "DIVEPawnPhysicalDriveProvider.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/WidgetComponent.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Button.h"
#include "Components/SphereComponent.h"
#include "GameFramework/PlayerController.h"

#include "DIVEActionValueSinkTestTypes.generated.h"

UCLASS()
class UDIVETestActionValueSink : public UObject
{
	GENERATED_BODY()

  public:
	int32 MenuSelections = 0;
	UFUNCTION()
	void HandleMenuSelection(UDIVEDeviceAction *Action, FName TargetKey, FName BindingId)
	{
		++MenuSelections;
	}
	TArray<float> Normalized;
	TFunction<void()> DuringExecuted;
	TFunction<void(bool)> DuringLifecycle;
	int32 LifecycleStartedCount = 0;
	int32 LifecycleEndedCount = 0;
	UFUNCTION()
	void HandleLifecycle(bool bActive)
	{
		if (bActive)
			++LifecycleStartedCount;
		else
			++LifecycleEndedCount;
		if (DuringLifecycle)
			DuringLifecycle(bActive);
	}

	UFUNCTION()
	void HandleValue(UDIVEDeviceAction *Action, const FDIVEActionContext &Context, const FDIVEInteractionValue &Value)
	{
		(void)Action;
		(void)Context;
		Normalized.Add(Value.Normalized);
		Absolutes.Add(Value.Absolute);
		AbsoluteMaxes.Add(Value.AbsoluteMax);
		Units.Add(Value.Unit);
	}

	UFUNCTION()
	void HandleExecuted(UDIVEDeviceAction *Action, const FDIVEActionContext &Context)
	{
		(void)Action;
		(void)Context;
		++ExecutedCount;
		if (DuringExecuted)
			DuringExecuted();
	}

	int32 ExecutedCount = 0;
	TArray<float> Absolutes;
	TArray<float> AbsoluteMaxes;
	TArray<EDIVEInteractionValueUnit> Units;
};

/** Observes typed events without retaining scene targets through stored test snapshots. */
UCLASS()
class UDIVETestProtocolSink : public UObject
{
	GENERATED_BODY()
  public:
	TArray<EDIVEActionEventType> Types;
	TArray<FDIVEActionResult> Results;
	TArray<float> Values;
	FDIVEActionContextSnapshot LastContext;
	TFunction<void(const FDIVEActionEvent &)> DuringEvent;
	UFUNCTION() void HandleEvent(const FDIVEActionEvent &Event)
	{
		Types.Add(Event.Type);
		Results.Add(Event.Result);
		Values.Add(Event.Value.Normalized);
		LastContext.Capture(Event.Context);
		if (DuringEvent)
			DuringEvent(Event);
	}
	int32 Count(EDIVEActionEventType Type) const
	{
		return Types.FilterByPredicate([Type](EDIVEActionEventType Item) { return Item == Type; }).Num();
	}
};

/** External test driver shared by independent strategy copies; never a production definition. */
UCLASS()
class UDIVETestActionScenario : public UObject
{
	GENERATED_BODY()
  public:
	TFunction<void(UDIVEContinuousDeviceAction *, const FDIVEActionContext &)> OnBeginInstance;
	TFunction<void()> DuringCondition;
	TFunction<void()> DuringBegin;
	TFunction<void()> DuringUpdate;
	TFunction<void()> DuringEnd;
	int32 ConditionCount = 0;
	int32 BeginCount = 0;
	int32 EndCount = 0;
	bool bEndedInsideBegin = false;
	bool bLastCommit = false;
	bool bBeginSucceeds = true;
};

UCLASS(NotPlaceable, HideDropdown, meta = (Hidden))
class UDIVETestReentrantAction : public UDIVEContinuousDeviceAction
{
	GENERATED_BODY()
  public:
	UPROPERTY() TObjectPtr<UDIVETestActionScenario> Scenario;
	bool bInsideBegin = false;
	virtual bool CanExecute_Implementation(const FDIVEActionContext &) const override
	{
		return true;
	}
	virtual bool BeginInteraction_Implementation(const FDIVEActionContext &Context) override
	{
		if (!Scenario)
			return false;
		++Scenario->BeginCount;
		bInsideBegin = true;
		if (Scenario->OnBeginInstance)
			Scenario->OnBeginInstance(this, Context);
		if (Scenario->DuringBegin)
			Scenario->DuringBegin();
		bInsideBegin = false;
		return Scenario->bBeginSucceeds;
	}
	virtual void UpdateInteraction_Implementation(const FDIVEInteractionUpdate &) override
	{
		if (Scenario && Scenario->DuringUpdate)
			Scenario->DuringUpdate();
	}
	virtual void EndInteraction_Implementation(bool bCommit) override
	{
		if (!Scenario)
			return;
		++Scenario->EndCount;
		Scenario->bEndedInsideBegin |= bInsideBegin;
		Scenario->bLastCommit = bCommit;
		if (Scenario->DuringEnd)
			Scenario->DuringEnd();
		NotifyInteractionCompleted();
	}
};

UCLASS(NotPlaceable, HideDropdown, meta = (Hidden))
class UDIVETestInstantAction : public UDIVEDeviceAction
{
	GENERATED_BODY()
  public:
	UPROPERTY() TObjectPtr<UDIVETestActionScenario> Scenario;
	virtual bool Execute_Implementation(const FDIVEActionContext &) override
	{
		if (!Scenario)
			return false;
		++Scenario->BeginCount;
		if (Scenario->DuringBegin)
			Scenario->DuringBegin();
		return Scenario->bBeginSucceeds;
	}
};

/** Smoke-only: CanExecute always false. Hidden from Catalog / condition pickers. */
UCLASS(NotPlaceable, HideDropdown, meta = (Hidden))
class UDIVETestBlockedAction : public UDIVEDeviceAction
{
	GENERATED_BODY()

  public:
	virtual bool CanExecute_Implementation(const FDIVEActionContext &Context) const override
	{
		(void)Context;
		return false;
	}
};

/** One-shot callback used to exercise presentation teardown during an availability query. */
UCLASS()
class UDIVETestCallbackCondition : public UDIVEActionCondition
{
	GENERATED_BODY()
  public:
	UPROPERTY() TObjectPtr<UDIVETestActionScenario> Scenario;
	virtual bool Evaluate_Implementation(const FDIVEActionContext &) const override
	{
		auto Callback = Scenario ? MoveTemp(Scenario->DuringCondition) : TFunction<void()>();
		if (Callback)
			Callback();
		return true;
	}
};

/** Instrumentation only: counts evaluations without changing any device/world state. */
UCLASS()
class UDIVETestCountingCondition : public UDIVEActionCondition
{
	GENERATED_BODY()
  public:
	UPROPERTY() TObjectPtr<UDIVETestActionScenario> Scenario;
	virtual bool Evaluate_Implementation(const FDIVEActionContext &) const override
	{
		if (Scenario)
			++Scenario->ConditionCount;
		return true;
	}
};

UCLASS()
class UDIVETestTwoButtonWidget : public UUserWidget
{
	GENERATED_BODY()
  public:
	int32 LeftPresses = 0, RightPresses = 0, Releases = 0;
	TFunction<void()> DuringPress, DuringHover;
	UFUNCTION() void Hovered()
	{
		if (DuringHover)
			DuringHover();
	}
	UFUNCTION() void LeftPressed()
	{
		++LeftPresses;
		if (DuringPress)
			DuringPress();
	}
	UFUNCTION() void RightPressed()
	{
		++RightPresses;
		if (DuringPress)
			DuringPress();
	}
	UFUNCTION() void Released()
	{
		++Releases;
	}
	virtual void NativeOnInitialized() override
	{
		Super::NativeOnInitialized();
		auto *Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		auto *Left = WidgetTree->ConstructWidget<UButton>();
		auto *Right = WidgetTree->ConstructWidget<UButton>();
		auto *L = Canvas->AddChildToCanvas(Left);
		L->SetPosition(FVector2D(0, 0));
		L->SetSize(FVector2D(100, 100));
		auto *R = Canvas->AddChildToCanvas(Right);
		R->SetPosition(FVector2D(100, 0));
		R->SetSize(FVector2D(100, 100));
		Left->OnHovered.AddDynamic(this, &UDIVETestTwoButtonWidget::Hovered);
		Right->OnHovered.AddDynamic(this, &UDIVETestTwoButtonWidget::Hovered);
		Left->OnPressed.AddDynamic(this, &UDIVETestTwoButtonWidget::LeftPressed);
		Right->OnPressed.AddDynamic(this, &UDIVETestTwoButtonWidget::RightPressed);
		Left->OnReleased.AddDynamic(this, &UDIVETestTwoButtonWidget::Released);
		Right->OnReleased.AddDynamic(this, &UDIVETestTwoButtonWidget::Released);
	}
};
UCLASS()
class UDIVETestWidgetPanel : public UWidgetComponent
{
	GENERATED_BODY()
  public:
	void RenderForTest()
	{
		UpdateWidget();
		DrawWidgetToRenderTarget(0.016f);
	}
};

UCLASS()
class UDIVETestInputBroker : public UObject
{
	GENERATED_BODY()
  public:
	TWeakObjectPtr<APlayerController> Controller;
	int32 Acquired = 0, Released = 0;
	bool bAccept = true;
	FGuid LastToken;
	TFunction<void()> DuringAcquire, DuringRelease;
	UFUNCTION() bool Acquire(FGuid Token)
	{
		++Acquired;
		LastToken = Token;
		if (DuringAcquire)
			DuringAcquire();
		return bAccept;
	}
	UFUNCTION() void Release(FGuid Token)
	{
		++Released;
		LastToken = Token;
		if (DuringRelease)
			DuringRelease();
		if (Controller.IsValid())
		{
			Controller->SetInputMode(FInputModeUIOnly());
			Controller->bShowMouseCursor = false;
		}
	}
};

/** Forces the second member's attach to fail after the root was already applied. */
UCLASS()
class UDIVETestInstallFaultSphere : public USphereComponent
{
	GENERATED_BODY()
  public:
	bool bFailNextSeat = false;
	mutable bool bRejectNextChild = false;
	TWeakObjectPtr<USceneComponent> SeatParent, Payload;
	virtual void OnAttachmentChanged() override
	{
		Super::OnAttachmentChanged();
		if (bFailNextSeat && GetAttachParent() == SeatParent.Get())
		{
			bFailNextSeat = false;
			bRejectNextChild = true;
			if (auto *Child = Payload.Get())
				Child->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		}
	}
	virtual bool CanAttachAsChild(const USceneComponent *Child, FName Socket) const override
	{
		if (bRejectNextChild && Child == Payload.Get())
		{
			bRejectNextChild = false;
			return false;
		}
		return Super::CanAttachAsChild(Child, Socket);
	}
};

/** Exercises neutral provider callbacks without linking any physics backend. */
UCLASS()
class UDIVETestDriveProvider : public UDIVEPawnPhysicalDriveProvider, public IDIVEPawnPhysicalDrive
{
	GENERATED_BODY()
  public:
	TFunction<void()> DuringEnd, DuringDriveEnded, DuringCanBegin;
	UFUNCTION() void HandleDriveEnded(const FDIVEDriveResult &Result)
	{
		if (DuringDriveEnded)
			DuringDriveEnded();
	}
	virtual bool HasPhysicalBackend() const override
	{
		return true;
	}
	virtual bool CanBeginPawnPhysicalDrive_Implementation(const FDIVEPawnPhysicalDriveContext &) const override
	{
		if (DuringCanBegin)
			DuringCanBegin();
		return true;
	}
	virtual bool BeginPawnPhysicalDrive_Implementation(const FDIVEPawnPhysicalDriveContext &) override
	{
		return true;
	}
	virtual void EndPawnPhysicalDrive_Implementation(bool) override
	{
		if (DuringEnd)
			DuringEnd();
	}

  protected:
	virtual bool TransferDriveBackend(UDIVEPawnPhysicalDriveProvider *) override
	{
		return true;
	}
	virtual void ApplyDriveFrame(const FDIVEInteractionUpdate &) override
	{
		RevokeDriveHandle();
	}
};
