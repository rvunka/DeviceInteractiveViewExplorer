// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DIVEDeviceAction.h"
#include "DIVETargetQuery.h"

#include "DIVEActionBinding.generated.h"

USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEMenuSection
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Section")
	FName SectionId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Section", meta = (
		ToolTip = "Optional label above the section separator. Section order in the menu follows the Sections array (component, then catalog)."))
	FText Header;
};

USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEActionBinding
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Binding", meta = (
		ToolTip = "Optional slot id. Used by Dump/Scan, FindActionInstance, and DIVE Action Event filter."))
	FName BindingId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Binding")
	FDIVETargetQuery Targets;

	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Binding")
	TArray<TObjectPtr<UDIVEDeviceAction>> Actions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Binding", meta = (
		ToolTip = "Index into Actions for LMB primary. Among matching bindings, the most specific Match Mode wins (Name > PartId > Tag > Any); equal specificity keeps the earlier binding in the Bindings array. INDEX_NONE = none, except a binding whose only action is continuous (Rotate/Unscrew/Slide) which is still LMB primary."))
	int32 PrimaryActionIndex = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Binding", meta = (
		ToolTip = "Must match a Sections SectionId (catalog or component). Built-in: Standard, Admin.",
		GetOptions = "GetAvailableSectionIds"))
	FName SectionId = NAME_None;

	/** Required unique root when a Demount binding matches more than one primitive. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Binding")
	FDIVETargetQuery Root;

	UDIVEDeviceAction* GetPrimaryAction() const
	{
		if (PrimaryActionIndex == INDEX_NONE)
		{
			if (Actions.Num() == 1)
			{
				UDIVEDeviceAction* SoleAction = Actions[0];
				if (SoleAction && SoleAction->IsA(UDIVEContinuousDeviceAction::StaticClass()))
				{
					return SoleAction;
				}
			}
			return nullptr;
		}

		if (!Actions.IsValidIndex(PrimaryActionIndex))
		{
			return nullptr;
		}

		return Actions[PrimaryActionIndex];
	}
};

/**
 * Among matched bindings that define a primary action, pick the highest match specificity.
 * Ties keep the first entry in Matched (authored Bindings order: component, then catalog).
 */
inline const FDIVEActionBinding* SelectPrimaryBinding(const TArray<const FDIVEActionBinding*>& Matched)
{
	const FDIVEActionBinding* Best = nullptr;
	int32 BestSpecificity = INDEX_NONE;

	for (const FDIVEActionBinding* Binding : Matched)
	{
		if (!Binding || !Binding->GetPrimaryAction())
		{
			continue;
		}

		const int32 Specificity = GetTargetMatchSpecificity(Binding->Targets.MatchMode);
		if (!Best || Specificity > BestSpecificity)
		{
			Best = Binding;
			BestSpecificity = Specificity;
		}
	}

	return Best;
}
