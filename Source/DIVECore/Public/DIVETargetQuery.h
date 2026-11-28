// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

#include "DIVETargetQuery.generated.h"

UENUM(BlueprintType)
enum class EDIVETargetMatchMode : uint8
{
	ComponentTag UMETA(DisplayName = "Component Tag"),
	ComponentName UMETA(DisplayName = "Component Name"),
	PartId UMETA(DisplayName = "Part Id"),
	/** MatchValues ignored. Default Focus/Isolate/Admin bindings. */
	AnyPrimitive UMETA(DisplayName = "Any Primitive")
};

/** LMB primary ranking: Name > PartId > Tag > AnyPrimitive. Ties / menu / section order = array index. */
inline int32 GetTargetMatchSpecificity(const EDIVETargetMatchMode Mode)
{
	switch (Mode)
	{
	case EDIVETargetMatchMode::ComponentName:
		return 3;
	case EDIVETargetMatchMode::PartId:
		return 2;
	case EDIVETargetMatchMode::ComponentTag:
		return 1;
	case EDIVETargetMatchMode::AnyPrimitive:
	default:
		return 0;
	}
}

USTRUCT(BlueprintType)
struct DIVECORE_API FDIVETargetQuery
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target", meta = (
		ToolTip = "How Match Values identify the pick. Part Id = DIVE Anchor PartId inherited by attached children (not the component name)."))
	EDIVETargetMatchMode MatchMode = EDIVETargetMatchMode::ComponentTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target", meta = (
		ToolTip = "Tags, component names, or Anchor PartIds by Match Mode. PartId is not the Box/mesh component name — attach the primitive under a DIVE Anchor. Hidden for Any Primitive.",
		EditCondition = "MatchMode != EDIVETargetMatchMode::AnyPrimitive",
		EditConditionHides))
	TArray<FName> MatchValues;

	/** Empty query: ComponentTag with no MatchValues (not AnyPrimitive). */
	bool IsEmpty() const
	{
		return MatchMode != EDIVETargetMatchMode::AnyPrimitive && MatchValues.IsEmpty();
	}
};
