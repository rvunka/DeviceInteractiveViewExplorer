// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"
#include "DIVEActionProtocol.h"
#include "GameFramework/Actor.h"
#include "DIVEProtocolBlueprintFixture.generated.h"

class UDIVEInspectableComponent;
class USphereComponent;
class UDIVEActionExecutor;

/** Uncooked-only test scaffold. Assets are generated through UE under Project/Saved. */
UCLASS(NotPlaceable, meta = (Hidden))
class ADIVEProtocolBlueprintFixture : public AActor
{
	GENERATED_BODY()
  public:
	ADIVEProtocolBlueprintFixture();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UDIVEInspectableComponent> Inspectable;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USphereComponent> Target;
	UFUNCTION(BlueprintNativeEvent)
	FDIVEActionResult SubmitThroughBlueprint(UDIVEActionExecutor *Executor, const FDIVEPreparedInvocation &Prepared);
	virtual FDIVEActionResult SubmitThroughBlueprint_Implementation(UDIVEActionExecutor *Executor,
	                                                                const FDIVEPreparedInvocation &Prepared);
	int32 Executed = 0, ValueEvents = 0, Started = 0, Ended = 0, TypedValues = 0;
	TArray<float> Values;
	UFUNCTION(BlueprintCallable) void RecordExecuted(UDIVEDeviceAction *Action, const FDIVEActionContext &Context)
	{
		++Executed;
	}
	UFUNCTION(BlueprintCallable)
	void RecordValue(UDIVEDeviceAction *Action, const FDIVEActionContext &Context, const FDIVEInteractionValue &Value)
	{
		++ValueEvents;
		Values.Add(Value.Normalized);
	}
	UFUNCTION(BlueprintCallable) void RecordTyped(const FDIVEActionEvent &Event)
	{
		if (Event.Type == EDIVEActionEventType::GestureStarted)
			++Started;
		if (Event.Type == EDIVEActionEventType::GestureEnded)
			++Ended;
		if (Event.Type == EDIVEActionEventType::ValueChanged)
			++TypedValues;
	}
};
