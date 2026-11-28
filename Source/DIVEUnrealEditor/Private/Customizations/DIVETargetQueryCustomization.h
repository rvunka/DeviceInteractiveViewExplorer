// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "DIVETargetQuery.h"
#include "IPropertyTypeCustomization.h"

class IPropertyHandle;
class UDIVEInspectableComponent;
class UPrimitiveComponent;

/**
 * Matched-primitive preview for FDIVETargetQuery when used as Drive Target / Holders
 * (unfiltered: includes Hidden / Skip). Binding.Targets keeps its own interactive preview.
 */
class FDIVETargetQueryCustomization : public IPropertyTypeCustomization
{
public:
	static TSharedRef<IPropertyTypeCustomization> MakeInstance();

	virtual void CustomizeHeader(
		TSharedRef<IPropertyHandle> StructPropertyHandle,
		FDetailWidgetRow& HeaderRow,
		IPropertyTypeCustomizationUtils& StructCustomizationUtils) override;

	virtual void CustomizeChildren(
		TSharedRef<IPropertyHandle> StructPropertyHandle,
		IDetailChildrenBuilder& ChildBuilder,
		IPropertyTypeCustomizationUtils& StructCustomizationUtils) override;

private:
	bool ShouldShowUnfilteredPreview() const;
	UDIVEInspectableComponent* ResolveLiveInspectable() const;
	void InvalidateMatchedPreview();
	void CollectMatchingPrimitivesUnfiltered(TArray<UPrimitiveComponent*>& OutPrimitives) const;
	FText GetTargetsPreviewText() const;

	TSharedPtr<IPropertyHandle> StructHandle;

	struct FMatchedPreview
	{
		TWeakObjectPtr<UDIVEInspectableComponent> Inspectable;
		EDIVETargetMatchMode MatchMode = EDIVETargetMatchMode::ComponentTag;
		TArray<FName> MatchValues;
		TArray<TWeakObjectPtr<UPrimitiveComponent>> Primitives;
		bool bValid = false;
	};

	mutable FMatchedPreview MatchedPreview;
};
