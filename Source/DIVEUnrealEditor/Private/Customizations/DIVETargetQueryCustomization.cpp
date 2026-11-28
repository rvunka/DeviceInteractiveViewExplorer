// Copyright (c) 2026. All Rights Reserved.

#include "Customizations/DIVETargetQueryCustomization.h"

#include "DIVEActionCatalogAsset.h"
#include "DIVEInspectableComponent.h"

#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "IDetailChildrenBuilder.h"
#include "PropertyHandle.h"
#include "Selection.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DIVETargetQueryCustomization"

namespace
{
bool IsLiveWorldActor(const AActor* Actor)
{
	if (!Actor || Actor->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return false;
	}

	const UWorld* World = Actor->GetWorld();
	return World
		&& (World->WorldType == EWorldType::Editor
			|| World->WorldType == EWorldType::EditorPreview
			|| World->WorldType == EWorldType::PIE);
}
}

TSharedRef<IPropertyTypeCustomization> FDIVETargetQueryCustomization::MakeInstance()
{
	return MakeShared<FDIVETargetQueryCustomization>();
}

bool FDIVETargetQueryCustomization::ShouldShowUnfilteredPreview() const
{
	if (!StructHandle.IsValid())
	{
		return false;
	}

	const FProperty* Property = StructHandle->GetProperty();
	if (!Property)
	{
		return false;
	}

	const FName PropertyName = Property->GetFName();
	return PropertyName == TEXT("DriveTarget") || PropertyName == TEXT("Holders");
}

void FDIVETargetQueryCustomization::CustomizeHeader(
	TSharedRef<IPropertyHandle> StructPropertyHandle,
	FDetailWidgetRow& HeaderRow,
	IPropertyTypeCustomizationUtils& StructCustomizationUtils)
{
	(void)StructCustomizationUtils;
	StructHandle = StructPropertyHandle;

	HeaderRow
		.NameContent()
		[
			StructPropertyHandle->CreatePropertyNameWidget()
		]
		.ValueContent()
		[
			StructPropertyHandle->CreatePropertyValueWidget(/*bDisplayDefaultPropertyButtons=*/ false)
		];
}

void FDIVETargetQueryCustomization::CustomizeChildren(
	TSharedRef<IPropertyHandle> StructPropertyHandle,
	IDetailChildrenBuilder& ChildBuilder,
	IPropertyTypeCustomizationUtils& StructCustomizationUtils)
{
	(void)StructCustomizationUtils;
	StructHandle = StructPropertyHandle;

	uint32 NumChildren = 0;
	StructPropertyHandle->GetNumChildren(NumChildren);
	for (uint32 ChildIndex = 0; ChildIndex < NumChildren; ++ChildIndex)
	{
		TSharedPtr<IPropertyHandle> ChildHandle = StructPropertyHandle->GetChildHandle(ChildIndex);
		if (ChildHandle.IsValid())
		{
			ChildBuilder.AddProperty(ChildHandle.ToSharedRef());
		}
	}

	if (!ShouldShowUnfilteredPreview())
	{
		return;
	}

	StructPropertyHandle->SetOnPropertyValueChanged(
		FSimpleDelegate::CreateSP(this, &FDIVETargetQueryCustomization::InvalidateMatchedPreview));
	StructPropertyHandle->SetOnChildPropertyValueChanged(
		FSimpleDelegate::CreateSP(this, &FDIVETargetQueryCustomization::InvalidateMatchedPreview));

	ChildBuilder.AddCustomRow(LOCTEXT("UnfilteredMatched", "Matched (unfiltered)"))
		.NameContent()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("UnfilteredMatchedLabel", "Matched"))
			.Font(IDetailLayoutBuilder::GetDetailFont())
		]
		.ValueContent()
		.MinDesiredWidth(280.f)
		[
			SNew(STextBlock)
			.Text(this, &FDIVETargetQueryCustomization::GetTargetsPreviewText)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.AutoWrapText(true)
		];
}

UDIVEInspectableComponent* FDIVETargetQueryCustomization::ResolveLiveInspectable() const
{
	if (!StructHandle.IsValid())
	{
		return nullptr;
	}

	TArray<UObject*> Outers;
	StructHandle->GetOuterObjects(Outers);

	UDIVEInspectableComponent* FromOuter = nullptr;
	for (UObject* Outer : Outers)
	{
		if (UDIVEInspectableComponent* Inspectable = Cast<UDIVEInspectableComponent>(Outer))
		{
			FromOuter = Inspectable;
			break;
		}

		if (AActor* Actor = Cast<AActor>(Outer))
		{
			FromOuter = Actor->FindComponentByClass<UDIVEInspectableComponent>();
			if (FromOuter)
			{
				break;
			}
		}

		if (UActorComponent* Component = Cast<UActorComponent>(Outer))
		{
			if (AActor* Owner = Component->GetOwner())
			{
				FromOuter = Owner->FindComponentByClass<UDIVEInspectableComponent>();
				if (FromOuter)
				{
					break;
				}
			}
		}
	}

	if (!FromOuter)
	{
		return nullptr;
	}

	if (IsLiveWorldActor(FromOuter->GetOwner()))
	{
		return FromOuter;
	}

	UClass* ActorClass = nullptr;
	if (AActor* Owner = FromOuter->GetOwner())
	{
		ActorClass = Owner->GetClass();
	}
	else if (UClass* OuterClass = FromOuter->GetTypedOuter<UClass>())
	{
		ActorClass = OuterClass->IsChildOf(AActor::StaticClass()) ? OuterClass : nullptr;
	}

	if (!ActorClass || !ActorClass->IsChildOf(AActor::StaticClass()) || !GEngine)
	{
		return nullptr;
	}

	auto FindInWorldType = [&](const EWorldType::Type WorldType) -> UDIVEInspectableComponent*
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (!World || World->WorldType != WorldType)
			{
				continue;
			}

			for (TActorIterator<AActor> It(World, ActorClass); It; ++It)
			{
				AActor* Actor = *It;
				if (!IsLiveWorldActor(Actor))
				{
					continue;
				}

				if (UDIVEInspectableComponent* Live = Actor->FindComponentByClass<UDIVEInspectableComponent>())
				{
					return Live;
				}
			}
		}

		return nullptr;
	};

	if (UDIVEInspectableComponent* Preview = FindInWorldType(EWorldType::EditorPreview))
	{
		return Preview;
	}

	if (GEditor)
	{
		if (USelection* SelectedActors = GEditor->GetSelectedActors())
		{
			for (FSelectionIterator It(*SelectedActors); It; ++It)
			{
				AActor* Actor = Cast<AActor>(*It);
				if (!Actor || !Actor->IsA(ActorClass) || !IsLiveWorldActor(Actor))
				{
					continue;
				}

				if (UDIVEInspectableComponent* Live = Actor->FindComponentByClass<UDIVEInspectableComponent>())
				{
					return Live;
				}
			}
		}
	}

	if (UDIVEInspectableComponent* Editor = FindInWorldType(EWorldType::Editor))
	{
		return Editor;
	}
	return FindInWorldType(EWorldType::PIE);
}

void FDIVETargetQueryCustomization::InvalidateMatchedPreview()
{
	MatchedPreview.bValid = false;
}

void FDIVETargetQueryCustomization::CollectMatchingPrimitivesUnfiltered(
	TArray<UPrimitiveComponent*>& OutPrimitives) const
{
	OutPrimitives.Reset();

	if (!StructHandle.IsValid())
	{
		return;
	}

	TArray<void*> RawData;
	StructHandle->AccessRawData(RawData);
	if (RawData.IsEmpty() || !RawData[0])
	{
		return;
	}

	const FDIVETargetQuery* Query = static_cast<const FDIVETargetQuery*>(RawData[0]);
	UDIVEInspectableComponent* Inspectable = ResolveLiveInspectable();
	if (!Query || !Inspectable || !Inspectable->GetOwner())
	{
		MatchedPreview.bValid = false;
		MatchedPreview.Primitives.Reset();
		return;
	}

	if (MatchedPreview.bValid
		&& MatchedPreview.Inspectable.Get() == Inspectable
		&& MatchedPreview.MatchMode == Query->MatchMode
		&& MatchedPreview.MatchValues == Query->MatchValues)
	{
		bool bAllLive = true;
		for (const TWeakObjectPtr<UPrimitiveComponent>& PrimitiveWeak : MatchedPreview.Primitives)
		{
			if (!PrimitiveWeak.IsValid())
			{
				bAllLive = false;
				break;
			}
		}
		if (bAllLive)
		{
			for (const TWeakObjectPtr<UPrimitiveComponent>& PrimitiveWeak : MatchedPreview.Primitives)
			{
				if (UPrimitiveComponent* Primitive = PrimitiveWeak.Get())
				{
					OutPrimitives.Add(Primitive);
				}
			}
			return;
		}
	}

	TArray<UPrimitiveComponent*> Matching;
	Inspectable->CollectPrimitivesMatchingQueryUnfiltered(*Query, Matching);

	MatchedPreview.Inspectable = Inspectable;
	MatchedPreview.MatchMode = Query->MatchMode;
	MatchedPreview.MatchValues = Query->MatchValues;
	MatchedPreview.Primitives.Reset();
	MatchedPreview.Primitives.Reserve(Matching.Num());
	for (UPrimitiveComponent* Primitive : Matching)
	{
		MatchedPreview.Primitives.Add(Primitive);
		OutPrimitives.Add(Primitive);
	}
	MatchedPreview.bValid = true;
}

FText FDIVETargetQueryCustomization::GetTargetsPreviewText() const
{
	if (!StructHandle.IsValid())
	{
		return LOCTEXT("QueryUnavailable", "—");
	}

	TArray<UObject*> Outers;
	StructHandle->GetOuterObjects(Outers);
	if (Outers.Num() > 1)
	{
		return LOCTEXT("QueryMultiple", "— (multiple values)");
	}

	bool bEditingCatalog = false;
	for (UObject* Outer : Outers)
	{
		if (Cast<UDIVEActionCatalogAsset>(Outer))
		{
			bEditingCatalog = true;
			break;
		}
	}

	UDIVEInspectableComponent* Inspectable = ResolveLiveInspectable();
	if (!Inspectable || !Inspectable->GetOwner())
	{
		if (bEditingCatalog)
		{
			return LOCTEXT(
				"QuerySelectCatalogDevice",
				"— (select a device using this catalog)");
		}

		return LOCTEXT(
			"QueryNeedLiveDevice",
			"— (open the Blueprint viewport or select a placed device)");
	}

	TArray<UPrimitiveComponent*> Matching;
	CollectMatchingPrimitivesUnfiltered(Matching);

	return FText::Format(
		LOCTEXT(
			"QueryUnfilteredCount",
			"{0} components (includes Hidden / Skip)"),
		FText::AsNumber(Matching.Num()));
}

#undef LOCTEXT_NAMESPACE
