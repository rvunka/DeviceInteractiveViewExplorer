// Copyright (c) 2026. All Rights Reserved.

#include "DIVEInspectableComponent.h"
#include "DIVEActionExecutor.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVECompiledDeviceTopology.h"

#include "Algo/Sort.h"
#include "Actions/DIVEBuiltInActions.h"
#include "DIVEAnchorComponent.h"
#include "DIVEDeviceAction.h"
#include "DIVEDeviceDefinitionAsset.h"
#include "DIVEConvention.h"
#include "DIVEDisassembly.h"
#include "DIVEHierarchy.h"
#include "DIVELog.h"
#include "DIVEMonitorSession.h"
#include "DIVECameraRig.h"
#include "Materials/MaterialInterface.h"
#include "Components/PrimitiveComponent.h"
#include "Components/ShapeComponent.h"
#include "UObject/ObjectSaveContext.h"
#include "UObject/Package.h"

#if WITH_EDITOR
#include "DIVEAuthoringAnalysis.h"
#include "Misc/DataValidation.h"
#include "UObject/UnrealType.h"
#endif

namespace
{
template <typename TAction> TAction *GetOrCreateNamedAction(UObject *Outer, const TCHAR *Name)
{
	if (TAction *Existing = FindObject<TAction>(Outer, Name))
	{
		Existing->SetFlags(RF_Public | RF_Transactional);
		return Existing;
	}

	return NewObject<TAction>(Outer, Name, RF_Public | RF_Transactional);
}
} // namespace

UDIVEInspectableComponent::UDIVEInspectableComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FText UDIVEInspectableComponent::ResolvePresentationName(FName ComponentName) const
{
	if (!ComponentName.IsNone())
	{
		if (const FText *Label = ComponentDisplayNames.Find(ComponentName); Label && !Label->IsEmpty())
			return *Label;
		return FText::FromString(FName::NameToDisplayString(ComponentName.ToString(), false));
	}
	if (!DeviceDisplayName.IsEmpty())
		return DeviceDisplayName;
	if (!GetOwner())
		return NSLOCTEXT("DIVE", "DeviceFallbackName", "Устройство");
	FString ClassName = GetOwner()->GetClass()->GetName();
	ClassName.RemoveFromStart(TEXT("BP_"));
	ClassName.RemoveFromEnd(TEXT("_C"));
	return FText::FromString(FName::NameToDisplayString(ClassName, false));
}

UDIVEDeviceRuntimeState *UDIVEInspectableComponent::GetRuntimeState() const
{
	check(IsInGameThread());
	if (!RuntimeState)
	{
		RuntimeState = NewObject<UDIVEDeviceRuntimeState>(const_cast<UDIVEInspectableComponent *>(this));
	}
	return RuntimeState;
}

UDIVEActionExecutor *UDIVEInspectableComponent::GetActionExecutor() const
{
	check(IsInGameThread());
	if (!ActionExecutor)
		ActionExecutor = NewObject<UDIVEActionExecutor>(const_cast<UDIVEInspectableComponent *>(this));
	return ActionExecutor;
}

void UDIVEInspectableComponent::PostInitProperties()
{
	Super::PostInitProperties();
	SeedDefaultBindingsIfNeeded();
}

void UDIVEInspectableComponent::OnComponentCreated()
{
	Super::OnComponentCreated();
	SeedDefaultBindingsIfNeeded();
}

void UDIVEInspectableComponent::OnRegister()
{
	Super::OnRegister();
	InstanceForeignPrivateActions();
	RebuildInstancedCatalogBindings();
}

void UDIVEInspectableComponent::PreSave(FObjectPreSaveContext SaveContext)
{
	InstanceForeignPrivateActions();
	Super::PreSave(SaveContext);
}

void UDIVEInspectableComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld *World = GetWorld())
	{
		for (UDIVEMonitorSession *Session : UDIVEMonitorSession::ForDevice(this))
		{
			if (Session->GetActiveInspectable() == this)
			{
				Session->EndSession(EDIVESessionEndReason::Forced);
			}
		}
	}
	EndActiveInteraction(false);
	UnregisterDevice();
	Super::EndPlay(EndPlayReason);
}

bool UDIVEInspectableComponent::ShouldSkipDefaultBindingSeed() const
{
	const UPackage *Package = GetOutermost();
	return HasAnyFlags(RF_ClassDefaultObject | RF_NeedLoad) || !Package || Package->HasAnyPackageFlags(PKG_CompiledIn);
}

void UDIVEInspectableComponent::SeedDefaultBindingsIfNeeded()
{
	if (ShouldSkipDefaultBindingSeed() || !Bindings.IsEmpty())
	{
		return;
	}

	if (Sections.IsEmpty())
	{
		FDIVEMenuSection StandardSection;
		StandardSection.SectionId = DIVE::kSectionStandard;
		Sections.Add(StandardSection);
	}

	// RF_Public: placed map instances may legally reference these inners on the BP template.
	UDIVEFocusAction *FocusAction = GetOrCreateNamedAction<UDIVEFocusAction>(this, DIVE::kSeededFocusAction);
	UDIVEIsolateAction *IsolateAction = GetOrCreateNamedAction<UDIVEIsolateAction>(this, DIVE::kSeededIsolateAction);
	if (FocusAction)
	{
		FocusAction->Presentation = EDIVEActionPresentation::Session;
	}
	if (IsolateAction)
	{
		IsolateAction->Presentation = EDIVEActionPresentation::Session;
	}

	FDIVEActionBinding StandardBinding;
	StandardBinding.BindingId = DIVE::kBindingBuiltInStandard;
	StandardBinding.Targets.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
	StandardBinding.SectionId = DIVE::kSectionStandard;
	StandardBinding.Actions.Add(FocusAction);
	StandardBinding.Actions.Add(IsolateAction);
	Bindings.Add(StandardBinding);
}

#if WITH_EDITOR
void UDIVEInspectableComponent::PostEditChangeProperty(FPropertyChangedEvent &PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	const FName PropertyName =
	    PropertyChangedEvent.MemberProperty ? PropertyChangedEvent.MemberProperty->GetFName() : NAME_None;
	if (PropertyName == GET_MEMBER_NAME_CHECKED(UDIVEInspectableComponent, ActionCatalog))
	{
		RebuildInstancedCatalogBindings();
	}
}
#endif

void UDIVEInspectableComponent::InstanceForeignPrivateActions()
{
	if (HasAnyFlags(RF_NeedLoad))
	{
		return;
	}

	const UPackage *Package = GetOutermost();
	if (!Package || Package->HasAnyPackageFlags(PKG_CompiledIn))
	{
		return;
	}

	for (FDIVEActionBinding &Binding : Bindings)
	{
		for (TObjectPtr<UDIVEDeviceAction> &Action : Binding.Actions)
		{
			UDIVEDeviceAction *Existing = Action.Get();
			if (!Existing || Existing->IsIn(this))
			{
				continue;
			}

			// Same package: private inners are legal exports. RF_Public / CDO stay (seed chrome, catalog templates).
			if (Existing->GetOutermost() == Package || Existing->HasAnyFlags(RF_Public | RF_ClassDefaultObject))
			{
				continue;
			}

			UDIVEDeviceAction *InstancedAction = DuplicateObject<UDIVEDeviceAction>(Existing, this);
			if (InstancedAction)
			{
				InstancedAction->SetFlags(RF_Public | RF_Transactional);
				Action = InstancedAction;
			}
		}
	}
}

bool UDIVEInspectableComponent::IsInstancedCatalogAction(const UDIVEDeviceAction *Action) const
{
	if (!Action)
	{
		return false;
	}

	for (const FDIVEActionBinding &Binding : InstancedCatalogBindings)
	{
		for (const TObjectPtr<UDIVEDeviceAction> &Candidate : Binding.Actions)
		{
			if (Candidate.Get() == Action)
			{
				return true;
			}
		}
	}

	return false;
}

void UDIVEInspectableComponent::DestroyInstancedCatalogActions()
{
	TArray<UDIVEDeviceAction *> OldActions;
	for (FDIVEActionBinding &Binding : InstancedCatalogBindings)
	{
		for (TObjectPtr<UDIVEDeviceAction> &Action : Binding.Actions)
		{
			if (UDIVEDeviceAction *Obj = Action.Get())
			{
				OldActions.Add(Obj);
			}
			Action = nullptr;
		}
	}
	InstancedCatalogBindings.Reset();

	for (UDIVEDeviceAction *Obj : OldActions)
	{
		if (!Obj)
		{
			continue;
		}

		Obj->Rename(nullptr, GetTransientPackage(), REN_DoNotDirty | REN_DontCreateRedirectors);
		Obj->MarkAsGarbage();
	}
}

void UDIVEInspectableComponent::RebuildInstancedCatalogBindings()
{
	if (HasAnyFlags(RF_ClassDefaultObject | RF_NeedLoad))
	{
		return;
	}
	if (RuntimeState && RuntimeState->IsDeviceRegistered())
	{
		auto *Requested = ActionCatalog.Get();
		ActionCatalog = PublishedCatalog;
		SetActionCatalog(Requested);
		return;
	}
	if (ActionExecutor)
		ActionExecutor->InvalidateDefinitions();

	if (auto *Execution = GetActiveActionExecution())
	{
		if (IsInstancedCatalogAction(Execution->GetAction()))
		{
			EndActiveInteraction(false);
		}
	}

	if (UWorld *World = GetWorld())
	{
		for (UDIVEMonitorSession *Session : UDIVEMonitorSession::ForDevice(this))
		{
			for (const FDIVEActionBinding &Binding : InstancedCatalogBindings)
			{
				for (const TObjectPtr<UDIVEDeviceAction> &Action : Binding.Actions)
				{
					Session->EndSessionGestureIfAction(Action.Get(), false);
				}
			}
		}
	}

	DestroyInstancedCatalogActions();
	PublishedCatalog = ActionCatalog;

	if (!ActionCatalog)
	{
		return;
	}

	InstancedCatalogBindings.Reserve(ActionCatalog->Bindings.Num());
	for (const FDIVEActionBinding &Source : ActionCatalog->Bindings)
	{
		FDIVEActionBinding Copy = Source;
		Copy.Actions.Reset();
		Copy.Actions.Reserve(Source.Actions.Num());
		for (UDIVEDeviceAction *Template : Source.Actions)
		{
			if (!Template)
			{
				Copy.Actions.Add(nullptr);
				continue;
			}

			UDIVEDeviceAction *Instanced = DuplicateObject<UDIVEDeviceAction>(Template, this);
			if (Instanced)
			{
				Instanced->ClearFlags(RF_Public | RF_Standalone | RF_Transactional);
				Instanced->SetFlags(RF_Transient | RF_DuplicateTransient);
				Instanced->OnExecuted.Clear();
				if (UDIVEContinuousDeviceAction *Continuous = Cast<UDIVEContinuousDeviceAction>(Instanced))
				{
					Continuous->OnValueChanged.Clear();
				}
			}
			Copy.Actions.Add(Instanced);
		}
		InstancedCatalogBindings.Add(MoveTemp(Copy));
	}
}

bool UDIVEInspectableComponent::RequestInspection(APlayerController *Controller, const FDIVESessionParams &Params)
{
	if (bDeviceRegistrationChanging || !Controller || Controller->GetWorld() != GetWorld())
		return false;
	auto *Session = UDIVEMonitorSession::ForController(Controller);
	FDIVESessionParams Effective = Params;
	if (Effective.InitialFocusId.IsNone())
		Effective.InitialFocusId = DefaultStartFocusId;
	return Session && Session->RequestInspection(GetOwner(), this, Effective).IsAccepted();
}

void UDIVEInspectableComponent::BuildSemanticRegistry() const
{
	if (RuntimeState && RuntimeState->IsDeviceRegistered())
		return;
	SemanticRegistry.Nodes.Reset();

	// Walk the full device hierarchy (owner + all attached child actors) so that anchors placed on
	// child actors of modular devices are registered, matching the coverage of PickAtScreenPosition
	// and TryResolveStartFocusTarget.
	DIVE::ForEachDeviceActor(GetOwner(), [this](AActor *Actor) {
		if (!Actor)
		{
			return;
		}

		TArray<UDIVEAnchorComponent *> Anchors;
		Actor->GetComponents<UDIVEAnchorComponent>(Anchors);
		for (UDIVEAnchorComponent *Anchor : Anchors)
		{
			if (!Anchor)
			{
				continue;
			}

			const FName ResolvedPartId = Anchor->GetResolvedPartId();
			FDIVEPartNode Node;
			Node.PartId = ResolvedPartId;
			Node.DisplayName = Anchor->DisplayName.IsEmpty() ? FText::FromName(ResolvedPartId) : Anchor->DisplayName;
			Node.SceneComponent = Anchor;
			SemanticRegistry.Nodes.Add(Node);
		}
	});
}

TArray<FName> UDIVEInspectableComponent::GetAvailableSectionIds() const
{
	TArray<FName> Result = {DIVE::kSectionStandard, DIVE::kSectionAdmin};
	TArray<FDIVEMenuSection> AllSections;
	GatherAuthoredSections(AllSections);
	for (const FDIVEMenuSection &Section : AllSections)
	{
		if (!Section.SectionId.IsNone())
		{
			Result.AddUnique(Section.SectionId);
		}
	}
	return Result;
}

TArray<FName> UDIVEInspectableComponent::GetAvailableBindingIds() const
{
	TArray<FName> Result;
	TArray<const FDIVEActionBinding *> AuthoredBindings;
	GatherAuthoredBindings(AuthoredBindings);
	for (const FDIVEActionBinding *Binding : AuthoredBindings)
	{
		if (Binding && !Binding->BindingId.IsNone())
		{
			Result.AddUnique(Binding->BindingId);
		}
	}
	return Result;
}

FName UDIVEInspectableComponent::ResolveSemanticPartId(const UPrimitiveComponent *Primitive) const
{
	if (!Primitive)
	{
		return NAME_None;
	}

	if (const auto *Topology = RuntimeState ? RuntimeState->GetTopology() : nullptr)
	{
		const auto *Index = Topology->ComponentIndex.Find(const_cast<UPrimitiveComponent *>(Primitive));
		return Index ? Topology->Components[*Index].SemanticId : NAME_None;
	}
	FName BestPartId = NAME_None;
	int32 BestDepth = INDEX_NONE;
	for (const FDIVEPartNode &Node : SemanticRegistry.Nodes)
	{
		if (USceneComponent *AnchorComponent = Node.SceneComponent.Get())
		{
			const int32 Depth = DIVE::GetAttachDepthToAncestor(Primitive, AnchorComponent);
			if (Depth != INDEX_NONE && (BestDepth == INDEX_NONE || Depth < BestDepth))
			{
				BestDepth = Depth;
				BestPartId = Node.PartId;
			}
		}
	}

	return BestPartId;
}

bool UDIVEInspectableComponent::IsPrimitivePickable(const UPrimitiveComponent *Primitive) const
{
	if (!Primitive)
	{
		return false;
	}

	if (!SkipComponentTag.IsNone() && Primitive->ComponentHasTag(SkipComponentTag))
	{
		return false;
	}

	// A primitive hidden via SetHiddenInGame (e.g. by isolation) is logically invisible even when
	// IsVisible() still returns true (IsVisible reflects the render-thread flag, not bHiddenInGame).
	const bool bVisible = Primitive->IsVisible() && !Primitive->bHiddenInGame;
	const bool bPickProxy = IsPickProxyPrimitive(Primitive);

	if (!bVisible && !bPickProxy)
	{
		return false;
	}

	if (!bVisible && bPickProxy && Primitive->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
	{
		return false;
	}

	if (MinPickBoundsRadius > 0.f)
	{
		const float MinExtent = Primitive->Bounds.BoxExtent.GetMin();
		if (MinExtent < MinPickBoundsRadius)
		{
			return false;
		}
	}

	return true;
}

bool UDIVEInspectableComponent::IsPickProxyPrimitive(const UPrimitiveComponent *Primitive) const
{
	if (!Primitive)
	{
		return false;
	}

	if (Primitive->IsA(UShapeComponent::StaticClass()))
	{
		return true;
	}

	return !PickProxyComponentTag.IsNone() && Primitive->ComponentHasTag(PickProxyComponentTag);
}

bool UDIVEInspectableComponent::IsPrimitiveExcludedFromPickInteraction(const UPrimitiveComponent *Primitive) const
{
	if (!Primitive || PickInteractionExclusions.IsEmpty())
	{
		return false;
	}

	if (PickInteractionExclusions.Contains(Primitive->GetFName()))
	{
		return true;
	}

	const FName SemanticPartId = ResolveSemanticPartId(Primitive);
	return !SemanticPartId.IsNone() && PickInteractionExclusions.Contains(SemanticPartId);
}

bool UDIVEInspectableComponent::IsPrimitiveInteractive(const UPrimitiveComponent *Primitive) const
{
	return IsPrimitivePickable(Primitive) && !IsPrimitiveExcludedFromPickInteraction(Primitive);
}

bool UDIVEInspectableComponent::HasPickHoverOverlay() const
{
	if (DefaultPickHoverOverlayMaterial.ToSoftObjectPath().IsValid())
	{
		return true;
	}

	for (const TPair<FName, TSoftObjectPtr<UMaterialInterface>> &Pair : PickHoverOverlayByComponent)
	{
		if (Pair.Value.ToSoftObjectPath().IsValid())
		{
			return true;
		}
	}

	return false;
}

float UDIVEInspectableComponent::GetEffectiveOrbitSensitivity() const
{
	return GetEffectiveCameraSettings().OrbitSensitivity;
}

float UDIVEInspectableComponent::GetEffectiveZoomSensitivity() const
{
	return GetEffectiveCameraSettings().ZoomSensitivity;
}

bool UDIVEInspectableComponent::GetEffectiveScaleZoomWithOrbitDistance() const
{
	return GetEffectiveCameraSettings().bScaleZoomWithOrbitDistance;
}

float UDIVEInspectableComponent::GetEffectiveZoomDistanceReferenceCm() const
{
	return GetEffectiveCameraSettings().ZoomDistanceReferenceCm;
}

float UDIVEInspectableComponent::GetEffectiveMinOrbitDistanceCm() const
{
	return GetEffectiveCameraSettings().MinOrbitDistanceCm;
}

float UDIVEInspectableComponent::GetEffectiveMaxOrbitDistanceCm() const
{
	return GetEffectiveCameraSettings().MaxOrbitDistanceCm;
}

float UDIVEInspectableComponent::GetEffectiveFocusOrbitFitMultiplier() const
{
	return GetEffectiveCameraSettings().FocusOrbitFitMultiplier;
}

float UDIVEInspectableComponent::GetEffectiveFocusNearPaddingFactor() const
{
	return GetEffectiveCameraSettings().FocusNearPaddingFactor;
}

float UDIVEInspectableComponent::GetEffectiveDefaultOrbitDistance() const
{
	return GetEffectiveCameraSettings().DefaultOrbitDistance;
}

FDIVECameraSettings UDIVEInspectableComponent::GetEffectiveCameraSettings() const
{
	if (bUseDeviceDefinitionSettings && DeviceDefinition)
	{
		return DeviceDefinition->CameraSettings;
	}

	return CameraSettings;
}

float UDIVEInspectableComponent::ComputeOrbitDistanceForFocus(const FDIVEFocusTarget &Target) const
{
	const FDIVECameraSettings Settings = GetEffectiveCameraSettings();
	const float MinDistance = Settings.MinOrbitDistanceCm;
	const float MaxDistance = FMath::Max(Settings.MaxOrbitDistanceCm, MinDistance);

	if (Target.Kind == EDIVEFocusKind::Primitive)
	{
		if (const UPrimitiveComponent *Primitive = Target.Primitive.Get())
		{
			const float Radius = FMath::Max(Primitive->Bounds.SphereRadius, 1.f);
			return FMath::Clamp(Radius * Settings.FocusOrbitFitMultiplier, MinDistance, MaxDistance);
		}
	}

	return FMath::Clamp(Settings.DefaultOrbitDistance, MinDistance, MaxDistance);
}

float UDIVEInspectableComponent::ComputeFocusClearanceRadius(const FDIVEFocusTarget &Target) const
{
	if (Target.Kind != EDIVEFocusKind::Primitive)
	{
		return 0.f;
	}

	const UPrimitiveComponent *Primitive = Target.Primitive.Get();
	if (!Primitive)
	{
		return 0.f;
	}

	const float Radius = FMath::Max(Primitive->Bounds.SphereRadius, 0.f);
	return Radius * GetEffectiveCameraSettings().FocusNearPaddingFactor;
}

bool UDIVEInspectableComponent::TryResolveStartFocusTarget(FName FocusObjectId, FDIVEFocusTarget &OutTarget) const
{
	OutTarget = FDIVEFocusTarget::MakeDeviceRoot();

	if (FocusObjectId.IsNone() || !GetOwner())
	{
		return false;
	}

	FDIVEPartNode AnchorNode;
	if (FindAnchorNode(FocusObjectId, AnchorNode))
	{
		if (USceneComponent *AnchorComponent = AnchorNode.SceneComponent.Get())
		{
			OutTarget = FDIVEFocusTarget::FromAnchor(AnchorComponent, AnchorNode.PartId);
			return true;
		}
	}

	AActor *DeviceHost = GetOwner();
	bool bResolved = false;
	DIVE::ForEachDeviceActor(DeviceHost, [this, FocusObjectId, &OutTarget, &bResolved](AActor *Actor) {
		if (bResolved)
		{
			return;
		}

		TArray<UPrimitiveComponent *> Primitives;
		Actor->GetComponents<UPrimitiveComponent>(Primitives);

		for (UPrimitiveComponent *Primitive : Primitives)
		{
			if (!Primitive || !MatchesComponentNameValue(Primitive, FocusObjectId))
			{
				continue;
			}

			if (!IsPrimitivePickable(Primitive))
			{
				continue;
			}

			OutTarget = FDIVEFocusTarget::FromPrimitive(Primitive, ResolveSemanticPartId(Primitive));
			bResolved = true;
			return;
		}
	});

	return bResolved;
}

bool UDIVEInspectableComponent::FindAnchorNode(FName PartId, FDIVEPartNode &OutNode) const
{
	if (PartId.IsNone())
	{
		return false;
	}

	if (const FDIVEPartNode *Node = SemanticRegistry.FindNode(PartId))
	{
		OutNode = *Node;
		return true;
	}

	AActor *Owner = GetOwner();
	if (!Owner)
	{
		return false;
	}

	bool bResolved = false;
	DIVE::ForEachDeviceActor(Owner, [PartId, &OutNode, &bResolved](AActor *Actor) {
		if (bResolved || !Actor)
		{
			return;
		}

		TArray<UDIVEAnchorComponent *> Anchors;
		Actor->GetComponents<UDIVEAnchorComponent>(Anchors);
		for (UDIVEAnchorComponent *Anchor : Anchors)
		{
			if (!Anchor)
			{
				continue;
			}

			const FName ResolvedPartId = Anchor->GetResolvedPartId();
			if (ResolvedPartId != PartId && Anchor->GetFName() != PartId)
			{
				continue;
			}

			OutNode.PartId = ResolvedPartId;
			OutNode.DisplayName = Anchor->DisplayName.IsEmpty() ? FText::FromName(ResolvedPartId) : Anchor->DisplayName;
			OutNode.SceneComponent = Anchor;
			bResolved = true;
			return;
		}
	});

	return bResolved;
}

bool UDIVEInspectableComponent::IsSessionActive() const
{
	return !UDIVEMonitorSession::ForDevice(this).IsEmpty();
}

void UDIVEInspectableComponent::NotifySessionLifecycle(bool bActive)
{
	OnSessionLifecycle.Broadcast(bActive);
}

void UDIVEInspectableComponent::NotifyActionExecuted(UDIVEDeviceAction *Action, const FDIVEActionContext &Context)
{
	if (!Action)
	{
		return;
	}

	OnActionExecuted.Broadcast(Action, Context);
	Action->OnExecuted.Broadcast(Action, Context);
}

void UDIVEInspectableComponent::NotifyActionValueChanged(UDIVEDeviceAction *Action, const FDIVEActionContext &Context,
                                                         const FDIVEInteractionValue &Value)
{
	if (!Action)
	{
		return;
	}

	OnActionValueChanged.Broadcast(Action, Context, Value);
}

void UDIVEInspectableComponent::GatherAuthoredBindings(TArray<const FDIVEActionBinding *> &OutBindings) const
{
	OutBindings.Reset();
	for (const FDIVEActionBinding &Binding : Bindings)
	{
		OutBindings.Add(&Binding);
	}

	for (const FDIVEActionBinding &Binding : InstancedCatalogBindings)
	{
		OutBindings.Add(&Binding);
	}
}

void UDIVEInspectableComponent::GatherAuthoredSections(TArray<FDIVEMenuSection> &OutSections) const
{
	OutSections.Reset();
	TSet<FName> SeenIds;

	auto AddSection = [&OutSections, &SeenIds](const FDIVEMenuSection &Section) {
		if (Section.SectionId.IsNone())
		{
			return;
		}

		if (SeenIds.Contains(Section.SectionId))
		{
			for (FDIVEMenuSection &Existing : OutSections)
			{
				if (Existing.SectionId == Section.SectionId && Existing.Header.IsEmpty() && !Section.Header.IsEmpty())
				{
					Existing.Header = Section.Header;
					break;
				}
			}
			return;
		}

		SeenIds.Add(Section.SectionId);
		OutSections.Add(Section);
	};

	for (const FDIVEMenuSection &Section : Sections)
	{
		AddSection(Section);
	}

	if (ActionCatalog)
	{
		for (const FDIVEMenuSection &Section : ActionCatalog->Sections)
		{
			AddSection(Section);
		}
	}
}

bool UDIVEInspectableComponent::MatchesComponentNameValue(const UPrimitiveComponent *Primitive,
                                                          const FName MatchValue) const
{
	// Name-only: exact FName, then BP-stable token. Do not call TryResolveStartFocusTarget.
	if (!Primitive || MatchValue.IsNone())
	{
		return false;
	}

	if (Primitive->GetFName() == MatchValue)
	{
		return true;
	}

	const FString PrimitiveToken = DIVE::NormalizeComponentToken(Primitive->GetName());
	const FString MatchToken = DIVE::NormalizeComponentToken(MatchValue.ToString());
	if (!PrimitiveToken.IsEmpty() && !MatchToken.IsEmpty() &&
	    PrimitiveToken.Equals(MatchToken, ESearchCase::IgnoreCase))
	{
		return true;
	}

	return false;
}

bool UDIVEInspectableComponent::DoesTargetQueryMatchPick(const FDIVETargetQuery &Query,
                                                         const FDIVEFocusTarget &PickTarget) const
{
	if (PickTarget.Kind != EDIVEFocusKind::Primitive)
	{
		return false;
	}

	const UPrimitiveComponent *Primitive = PickTarget.Primitive.Get();
	if (!Primitive)
	{
		return false;
	}

	if (const auto *Topology = RuntimeState ? RuntimeState->GetTopology() : nullptr)
	{
		TArray<UPrimitiveComponent *> Matches;
		Topology->Resolve(Query, Matches);
		return Matches.Contains(Primitive);
	}
	if (Query.MatchMode == EDIVETargetMatchMode::AnyPrimitive)
	{
		return true;
	}

	if (Query.MatchValues.IsEmpty())
	{
		return false;
	}

	switch (Query.MatchMode)
	{
	case EDIVETargetMatchMode::ComponentTag:
		for (const FName MatchTag : Query.MatchValues)
		{
			if (!MatchTag.IsNone() && Primitive->ComponentHasTag(MatchTag))
			{
				return true;
			}
		}
		return false;

	case EDIVETargetMatchMode::ComponentName:
		for (const FName MatchValue : Query.MatchValues)
		{
			if (MatchesComponentNameValue(Primitive, MatchValue))
			{
				return true;
			}
		}
		return false;

	case EDIVETargetMatchMode::PartId:
		if (PickTarget.SemanticPartId.IsNone())
		{
			return false;
		}
		for (const FName MatchValue : Query.MatchValues)
		{
			if (!MatchValue.IsNone() && MatchValue == PickTarget.SemanticPartId)
			{
				return true;
			}
		}
		return false;

	default:
		return false;
	}
}

FName UDIVEInspectableComponent::ResolveTargetKeyForQuery(const FDIVETargetQuery &Query,
                                                          const FDIVEFocusTarget &PickTarget) const
{
	const UPrimitiveComponent *Primitive = PickTarget.Primitive.Get();

	switch (Query.MatchMode)
	{
	case EDIVETargetMatchMode::ComponentName:
		if (Primitive)
		{
			for (const FName MatchValue : Query.MatchValues)
			{
				if (MatchesComponentNameValue(Primitive, MatchValue))
				{
					return MatchValue;
				}
			}
		}
		break;

	case EDIVETargetMatchMode::PartId:
		if (!PickTarget.SemanticPartId.IsNone())
		{
			return PickTarget.SemanticPartId;
		}
		break;

	case EDIVETargetMatchMode::ComponentTag:
	default:
		break;
	}

	return Primitive ? Primitive->GetFName() : PickTarget.SemanticPartId;
}

void UDIVEInspectableComponent::CollectPrimitivesMatchingQuery(const FDIVETargetQuery &Query,
                                                               TArray<UPrimitiveComponent *> &OutPrimitives) const
{

	if (const auto *Topology = RuntimeState ? RuntimeState->GetTopology() : nullptr)
	{
		Topology->Resolve(Query, OutPrimitives);
		OutPrimitives.RemoveAll(
		    [this](const UPrimitiveComponent *Primitive) { return !IsPrimitiveInteractive(Primitive); });
		return;
	}
	OutPrimitives.Reset();

	AActor *Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	BuildSemanticRegistry();

	TArray<UPrimitiveComponent *> DevicePrimitives;
	DIVE::CollectDevicePrimitives(Owner, DevicePrimitives);
	for (UPrimitiveComponent *Primitive : DevicePrimitives)
	{
		if (!Primitive || !IsPrimitiveInteractive(Primitive))
		{
			continue;
		}

		const FDIVEFocusTarget PickTarget =
		    FDIVEFocusTarget::FromPrimitive(Primitive, ResolveSemanticPartId(Primitive));
		if (DoesTargetQueryMatchPick(Query, PickTarget))
		{
			OutPrimitives.Add(Primitive);
		}
	}
}

void UDIVEInspectableComponent::CollectPrimitivesMatchingQueryUnfiltered(
    const FDIVETargetQuery &Query, TArray<UPrimitiveComponent *> &OutPrimitives) const
{

	if (const auto *Topology = RuntimeState ? RuntimeState->GetTopology() : nullptr)
	{
		Topology->Resolve(Query, OutPrimitives);
		return;
	}
	OutPrimitives.Reset();

	AActor *Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	BuildSemanticRegistry();

	TArray<UPrimitiveComponent *> DevicePrimitives;
	DIVE::CollectDevicePrimitives(Owner, DevicePrimitives);
	for (UPrimitiveComponent *Primitive : DevicePrimitives)
	{
		if (!Primitive)
		{
			continue;
		}

		const FDIVEFocusTarget PickTarget =
		    FDIVEFocusTarget::FromPrimitive(Primitive, ResolveSemanticPartId(Primitive));
		if (DoesTargetQueryMatchPick(Query, PickTarget))
		{
			OutPrimitives.Add(Primitive);
		}
	}
}

void UDIVEInspectableComponent::GatherMatchingBindings(const FDIVEFocusTarget &PickTarget,
                                                       TArray<const FDIVEActionBinding *> &OutBindings) const
{
	OutBindings.Reset();
	TArray<const FDIVEActionBinding *> AllBindings;
	GatherAuthoredBindings(AllBindings);

	// Authored order only (component Bindings, then catalog). Menu row order follows this list.
	for (const FDIVEActionBinding *Binding : AllBindings)
	{
		if (Binding && DoesTargetQueryMatchPick(Binding->Targets, PickTarget))
		{
			OutBindings.Add(Binding);
		}
	}
}

TArray<UDIVEDeviceAction *> UDIVEInspectableComponent::GetActionInstances(FName BindingId) const
{
	TArray<UDIVEDeviceAction *> Result;
	if (BindingId.IsNone())
	{
		return Result;
	}

	TArray<const FDIVEActionBinding *> AuthoredBindings;
	GatherAuthoredBindings(AuthoredBindings);
	for (const FDIVEActionBinding *Binding : AuthoredBindings)
	{
		if (!Binding || Binding->BindingId != BindingId)
		{
			continue;
		}

		for (UDIVEDeviceAction *Action : Binding->Actions)
		{
			if (Action)
			{
				Result.Add(Action);
			}
		}
	}

	return Result;
}

UDIVEDeviceAction *UDIVEInspectableComponent::FindActionInstance(TSubclassOf<UDIVEDeviceAction> ActionClass,
                                                                 FName BindingId) const
{
	if (!ActionClass)
	{
		return nullptr;
	}

	TArray<const FDIVEActionBinding *> AuthoredBindings;
	GatherAuthoredBindings(AuthoredBindings);
	for (const FDIVEActionBinding *Binding : AuthoredBindings)
	{
		if (!Binding)
		{
			continue;
		}

		if (!BindingId.IsNone() && Binding->BindingId != BindingId)
		{
			continue;
		}

		for (UDIVEDeviceAction *Action : Binding->Actions)
		{
			if (Action && Action->IsA(ActionClass))
			{
				return Action;
			}
		}
	}

	return nullptr;
}

bool UDIVEInspectableComponent::TryResolvePrimaryAction(const FDIVEFocusTarget &PickTarget,
                                                        UDIVEDeviceAction *&OutAction, FName &OutTargetKey,
                                                        FName &OutBindingId, const FDIVEActionHostHandle &Host,
                                                        EDIVEActionReason *OutReason) const
{
	if (OutReason)
		*OutReason = EDIVEActionReason::InvalidAction;
	bool bHasRefusal = false;
	OutAction = nullptr;
	OutTargetKey = NAME_None;
	OutBindingId = NAME_None;

	TArray<const FDIVEActionBinding *> Matched;
	GatherMatchingBindings(PickTarget, Matched);

	TArray<const FDIVEActionBinding *> Primaries;
	Primaries.Reserve(Matched.Num());
	for (const FDIVEActionBinding *Binding : Matched)
	{
		if (Binding && Binding->GetPrimaryAction())
		{
			Primaries.Add(Binding);
		}
	}

	Algo::StableSort(Primaries, [](const FDIVEActionBinding *A, const FDIVEActionBinding *B) {
		return GetTargetMatchSpecificity(A->Targets.MatchMode) > GetTargetMatchSpecificity(B->Targets.MatchMode);
	});

	UWorld *World = GetWorld();
	for (const FDIVEActionBinding *Binding : Primaries)
	{
		UDIVEDeviceAction *Candidate = Binding->GetPrimaryAction();
		if (!Candidate)
		{
			continue;
		}

		const FName TargetKey = ResolveTargetKeyForQuery(Binding->Targets, PickTarget);
		FDIVEActionContext Context =
		    MakeHostActionContext(Host, PickTarget, TargetKey, FVector2D::ZeroVector, FHitResult(), Binding->BindingId);

		const auto Prepared = GetActionExecutor()->PrepareInvocation(
		    World,
		    Host.IsSet() ? Host : GetActionExecutor()->RegisterHost(const_cast<UDIVEInspectableComponent *>(this)),
		    Candidate, Context);
		if (!Prepared.Availability.bEnabled)
		{
			if (!bHasRefusal && OutReason)
				*OutReason = Prepared.Availability.Reason;
			bHasRefusal = true;
			continue;
		}
		Context = Prepared.GetResolvedContext();

		if (OutReason)
			*OutReason = EDIVEActionReason::None;
		OutAction = Candidate;
		OutTargetKey = Context.TargetKey;
		OutBindingId = Binding->BindingId;
		return true;
	}

	return false;
}

FDIVEActionContext UDIVEInspectableComponent::MakeActionContext(const FDIVEFocusTarget &PickTarget, FName TargetKey,
                                                                const FVector2D &ScreenPosition,
                                                                const FHitResult &PickHit, FName BindingId,
                                                                const bool bOverrideView, const FVector ViewLocation,
                                                                const FRotator ViewRotation) const
{
	FDIVEActionContext Context;
	Context.DeviceHost = GetOwner();
	Context.SourceComponent = const_cast<UDIVEInspectableComponent *>(this);
	Context.Target = PickTarget.Primitive.Get();
	Context.TargetKey =
	    TargetKey.IsNone() ? (Context.Target ? Context.Target->GetFName() : PickTarget.SemanticPartId) : TargetKey;
	Context.BindingId = BindingId;
	Context.PickTarget = PickTarget;
	Context.ScreenPosition = ScreenPosition;
	Context.PickHit = PickHit;

	Context.bHasViewSample = bOverrideView;
	if (bOverrideView)
	{
		Context.ViewLocation = ViewLocation;
		Context.ViewRotation = ViewRotation;
	}

	Context.PickRayDir = Context.ViewRotation.Vector();
	if (PickHit.bBlockingHit || !PickHit.TraceStart.Equals(PickHit.TraceEnd))
	{
		Context.PickRayDir = (PickHit.TraceEnd - PickHit.TraceStart).GetSafeNormal();
	}
	if (Context.PickRayDir.IsNearlyZero())
	{
		Context.PickRayDir = Context.ViewRotation.Vector();
	}

	return Context;
}

FDIVEActionContext UDIVEInspectableComponent::MakeHostActionContext(const FDIVEActionHostHandle &Host,
                                                                    const FDIVEFocusTarget &PickTarget, FName TargetKey,
                                                                    const FVector2D &ScreenPosition,
                                                                    const FHitResult &PickHit, FName BindingId) const
{
	const auto *Session = Cast<UDIVEMonitorSession>(Host.Owner.Get());
	const auto *Rig = Session && Session->IsSessionActive() && Session->GetActiveInspectable() == this
	                      ? Session->GetActiveCameraRig()
	                      : nullptr;
	return MakeActionContext(PickTarget, TargetKey, ScreenPosition, PickHit, BindingId, Rig != nullptr,
	                         Rig ? Rig->GetActorLocation() : FVector::ZeroVector,
	                         Rig ? Rig->GetActorRotation() : FRotator::ZeroRotator);
}

bool UDIVEInspectableComponent::ExecuteAction(UDIVEDeviceAction *Action, const FDIVEActionContext &Context)
{
	if (!IsInGameThread() || !IsValid(Action) || bDispatchingHeadless)
		return false;
	auto *Executor = GetActionExecutor();
	if (!Executor->IsTopologyMutationSafe())
		return false;
	const bool Continuous = Action->IsA<UDIVEContinuousDeviceAction>();
	if (Continuous && HasActiveInteraction())
		return false;
	const auto Host = Executor->RegisterHost(this);
	const auto Prepared = Executor->PrepareInvocation(GetWorld(), Host, Action, Context);
	TGuardValue<bool> Dispatch(bDispatchingHeadless, true);
	const auto Result = Executor->SubmitWithReceipt(Prepared, [&](const FDIVEActionResult &Receipt) {
		if (Continuous)
			HeadlessExecution = Executor->GetExecution(Host, Receipt.Handle);
	});
	if (HeadlessExecution.IsValid() && HeadlessExecution->IsTerminal())
		HeadlessExecution.Reset();
	return Result.IsAccepted();
}

void UDIVEInspectableComponent::UpdateActiveInteraction(const FDIVEInteractionUpdate &Update)
{
	if (!IsInGameThread() || bDispatchingHeadless)
		return;
	if (auto *Execution = GetActiveActionExecution())
	{
		TGuardValue<bool> Dispatch(bDispatchingHeadless, true);
		GetActionExecutor()->UpdateAction(Execution->GetHost(), Execution->GetHandle(), Update);
	}
	if (HeadlessExecution.IsValid() && HeadlessExecution->IsTerminal())
		HeadlessExecution.Reset();
}

void UDIVEInspectableComponent::EndActiveInteraction(const bool bCommit)
{
	if (!IsInGameThread())
		return;
	if (auto *Execution = GetActiveActionExecution())
	{
		TGuardValue<bool> Dispatch(bDispatchingHeadless, true);
		Execution->RequestEnd(bCommit);
	}
	if (HeadlessExecution.IsValid() && HeadlessExecution->IsTerminal())
		HeadlessExecution.Reset();
}

bool UDIVEInspectableComponent::HasActiveInteraction() const
{
	const auto *Execution = GetActiveActionExecution();
	return Execution && Execution->GetPhase() != EDIVEExecutionPhase::Ending;
}

void UDIVEInspectableComponent::HandleContinuousActionValueChanged(UDIVEDeviceAction *Action,
                                                                   const FDIVEActionContext &Context,
                                                                   const FDIVEInteractionValue &Value)
{
	if (ActionExecutor)
		ActionExecutor->HandleValue(Action, Value);
}

void UDIVEInspectableComponent::AppendConfiguredContextMenuEntries(const FDIVEFocusTarget &PickTarget,
                                                                   TArray<FDIVEContextMenuEntry> &InOutEntries,
                                                                   const EDIVEActionPresentation PresentationFilter,
                                                                   const FDIVEActionHostHandle &Host) const
{
	TArray<const FDIVEActionBinding *> Matched;
	GatherMatchingBindings(PickTarget, Matched);
	if (Matched.IsEmpty())
	{
		return;
	}

	TArray<FDIVEMenuSection> AuthoredSections;
	GatherAuthoredSections(AuthoredSections);

	struct FPendingRow
	{
		UDIVEDeviceAction *Action = nullptr;
		FText DisplayName;
		EDIVEActionReason Reason = EDIVEActionReason::None;
		bool bEnabled = true;
		bool bChecked = false;
		FName TargetKey = NAME_None;
		FName BindingId = NAME_None;
	};

	TMap<FName, TArray<FPendingRow>> RowsBySection;

	for (const FDIVEActionBinding *Binding : Matched)
	{
		if (!Binding)
		{
			continue;
		}

		const FName SectionId = Binding->SectionId.IsNone() ? DIVE::kSectionStandard : Binding->SectionId;
		const FName TargetKey = ResolveTargetKeyForQuery(Binding->Targets, PickTarget);
		const FDIVEActionContext Context =
		    MakeHostActionContext(Host, PickTarget, TargetKey, FVector2D::ZeroVector, FHitResult(), Binding->BindingId);
		UWorld *ContextWorld = GetOwner() ? GetOwner()->GetWorld() : nullptr;

		for (UDIVEDeviceAction *Action : Binding->Actions)
		{
			if (!Action)
			{
				continue;
			}

			if (!ActionMatchesPresentationFilter(Action->Presentation, PresentationFilter))
			{
				continue;
			}

			const FDIVEActionDisplayState Display =
			    GetActionExecutor()->EvaluateDisplayState(Action, Context, ContextWorld, Host);
			if (!Display.bVisible)
			{
				continue;
			}

			FPendingRow Row;
			Row.Action = Action;
			Row.DisplayName = Display.DisplayName;
			Row.bEnabled = Display.bEnabled;
			Row.Reason = Display.Reason;
			Row.bChecked = Display.bChecked;
			Row.TargetKey = TargetKey;
			Row.BindingId = Binding->BindingId;
			RowsBySection.FindOrAdd(SectionId).Add(Row);
		}
	}

	auto AppendSectionRows = [&](FName SectionId) {
		TArray<FPendingRow> *Rows = RowsBySection.Find(SectionId);
		if (!Rows || Rows->IsEmpty())
		{
			return;
		}

		TSet<FString> SeenLabels;
		for (const FPendingRow &Row : *Rows)
		{
			const FString LabelKey = Row.DisplayName.ToString();
			if (SeenLabels.Contains(LabelKey))
			{
				UE_LOG(LogDIVE, Warning, TEXT("Duplicate context-menu DisplayName '%s' in section '%s' on '%s'."),
				       *LabelKey, *SectionId.ToString(), *GetNameSafe(GetOwner()));
			}
			else
			{
				SeenLabels.Add(LabelKey);
			}

			FDIVEContextMenuEntry Entry;
			Entry.Action = Row.Action;
			Entry.DisplayName = Row.DisplayName;
			Entry.bEnabled = Row.bEnabled;
			Entry.Reason = Row.Reason;
			Entry.bChecked = Row.bChecked;
			Entry.TargetKey = Row.TargetKey;
			Entry.BindingId = Row.BindingId;
			Entry.bIsSeparator = false;
			InOutEntries.Add(Entry);
		}

		RowsBySection.Remove(SectionId);
	};

	TArray<FName> SectionOrder;
	TMap<FName, FText> HeaderBySection;
	for (const FDIVEMenuSection &Section : AuthoredSections)
	{
		SectionOrder.Add(Section.SectionId);
		if (!Section.Header.IsEmpty())
		{
			HeaderBySection.Add(Section.SectionId, Section.Header);
		}
	}
	for (const FDIVEActionBinding *Binding : Matched)
	{
		if (!Binding)
		{
			continue;
		}

		const FName SectionId = Binding->SectionId.IsNone() ? DIVE::kSectionStandard : Binding->SectionId;
		SectionOrder.AddUnique(SectionId);
	}

	for (const FName SectionId : SectionOrder)
	{
		if (!RowsBySection.Contains(SectionId) || RowsBySection[SectionId].IsEmpty())
		{
			continue;
		}

		const FText *Header = HeaderBySection.Find(SectionId);
		const bool bHasHeader = Header && !Header->IsEmpty();
		const bool bNeedDividerBefore = !InOutEntries.IsEmpty() && !InOutEntries.Last().bIsSeparator;
		if (bNeedDividerBefore || (InOutEntries.IsEmpty() && bHasHeader))
		{
			FDIVEContextMenuEntry Separator;
			Separator.bIsSeparator = true;
			if (bHasHeader)
			{
				Separator.DisplayName = *Header;
			}
			InOutEntries.Add(Separator);
		}

		AppendSectionRows(SectionId);
	}
}

bool UDIVEInspectableComponent::FindPickHoverOverlaySoftMaterial(
    const FDIVEFocusTarget &PickTarget, TSoftObjectPtr<UMaterialInterface> &OutSoftMaterial) const
{
	OutSoftMaterial.Reset();

	if (PickTarget.Kind != EDIVEFocusKind::Primitive)
	{
		return false;
	}

	if (const UPrimitiveComponent *Primitive = PickTarget.Primitive.Get())
	{
		if (const TSoftObjectPtr<UMaterialInterface> *Found = PickHoverOverlayByComponent.Find(Primitive->GetFName()))
		{
			OutSoftMaterial = *Found;
			return true;
		}
	}

	if (!PickTarget.SemanticPartId.IsNone())
	{
		if (const TSoftObjectPtr<UMaterialInterface> *Found =
		        PickHoverOverlayByComponent.Find(PickTarget.SemanticPartId))
		{
			OutSoftMaterial = *Found;
			return true;
		}
	}

	return false;
}

namespace
{
UMaterialInterface *ResolveSoftMaterial(const TSoftObjectPtr<UMaterialInterface> &SoftMaterial)
{
	if (!SoftMaterial.ToSoftObjectPath().IsValid())
	{
		return nullptr;
	}

	if (UMaterialInterface *Loaded = SoftMaterial.Get())
	{
		return Loaded;
	}

	return SoftMaterial.LoadSynchronous();
}
} // namespace

UMaterialInterface *UDIVEInspectableComponent::ResolvePickHoverOverlayMaterial(const FDIVEFocusTarget &PickTarget) const
{
	if (PickTarget.Kind != EDIVEFocusKind::Primitive)
	{
		return nullptr;
	}

	if (const UPrimitiveComponent *Primitive = PickTarget.Primitive.Get())
	{
		if (!IsPrimitiveInteractive(Primitive))
		{
			return nullptr;
		}
	}

	TSoftObjectPtr<UMaterialInterface> SoftMaterial;
	if (FindPickHoverOverlaySoftMaterial(PickTarget, SoftMaterial) && SoftMaterial.ToSoftObjectPath().IsValid())
	{
		if (UMaterialInterface *Material = ResolveSoftMaterial(SoftMaterial))
		{
			return Material;
		}
	}

	return ResolveSoftMaterial(DefaultPickHoverOverlayMaterial);
}

void UDIVEInspectableComponent::PreloadPickHoverOverlays()
{
	ResolveSoftMaterial(DefaultPickHoverOverlayMaterial);
	for (const TPair<FName, TSoftObjectPtr<UMaterialInterface>> &Pair : PickHoverOverlayByComponent)
	{
		ResolveSoftMaterial(Pair.Value);
	}
}

#if WITH_EDITOR

void UDIVEInspectableComponent::AppendDeviceAuthoringValidation(FDataValidationContext &Context) const
{
	FDIVEAuthoringAnalysis::Analyze(this, Context);
}
EDataValidationResult UDIVEInspectableComponent::IsDataValid(FDataValidationContext &Context) const
{
	if (!GetOwner() || GetOwner()->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
		return EDataValidationResult::NotValidated;
	FDIVEAuthoringAnalysis::Analyze(this, Context);
	for (const auto &Issue : Context.GetIssues())
		if (Issue.Severity == EMessageSeverity::Error)
			return EDataValidationResult::Invalid;
	return EDataValidationResult::Valid;
}

#endif // WITH_EDITOR

FDIVEPreparedInvocation UDIVEInspectableComponent::PrepareAction(const FDIVEActionHostHandle &Host,
                                                                 UDIVEDeviceAction *Action,
                                                                 const FDIVEActionContext &Context)
{
	if (!IsInGameThread())
		return FDIVEPreparedInvocation();
	return GetActionExecutor()->PrepareInvocation(GetWorld(), Host, Action, Context);
}

void UDIVEInspectableComponent::BeginPlay()
{
	Super::BeginPlay();
	RegisterDevice();
}
void UDIVEInspectableComponent::OnUnregister()
{
	UnregisterDevice();
	Super::OnUnregister();
}
EDIVEActionReason UDIVEInspectableComponent::RegisterDevice()
{
	if (!IsInGameThread())
		return EDIVEActionReason::WrongThread;
	if (bDeviceRegistrationChanging)
		return EDIVEActionReason::ReentrantCommand;
	if (RuntimeState && RuntimeState->IsDeviceRegistered())
		return RuntimeState->IsTopologyDirty() ? EDIVEActionReason::TopologyMismatch : EDIVEActionReason::None;
	return RebindDevice();
}
EDIVEActionReason UDIVEInspectableComponent::RebindDevice()
{
	if (!IsInGameThread())
		return EDIVEActionReason::WrongThread;
	if (bDeviceRegistrationChanging || (ActionExecutor && !ActionExecutor->IsTopologyMutationSafe()))
		return EDIVEActionReason::ReentrantCommand;
	if (!IsValid(GetOwner()) || !GetWorld())
		return EDIVEActionReason::InvalidHost;
	TGuardValue<bool> Guard(bDeviceRegistrationChanging, true);
	TArray<const FDIVEActionBinding *> All;
	GatherAuthoredBindings(All);
	FDIVECompiledDeviceTopology Candidate;
	auto *State = GetRuntimeState();
	if (!FDIVECompiledDeviceTopology::Compile(this, All, State->GetTopology(), Candidate, TopologyError))
	{
		if (State->IsDeviceRegistered())
		{
			State->NotifyExternalChange();
			if (ActionExecutor)
				ActionExecutor->InvalidateDefinitions();
		}
		return EDIVEActionReason::TopologyMismatch;
	}
	if (!State->PublishTopology(MoveTemp(Candidate)))
	{
		TopologyError = TEXT("Primitive already registered by another device");
		return EDIVEActionReason::TopologyMismatch;
	}
	SemanticRegistry = State->GetTopology()->SemanticRegistry;
	if (ActionExecutor)
		ActionExecutor->InvalidateDefinitions();
	return EDIVEActionReason::None;
}
void UDIVEInspectableComponent::UnregisterDevice()
{
	if (!IsInGameThread() || bDeviceRegistrationChanging)
		return;
	bDeviceRegistrationChanging = true;
	if (GetWorld())
		for (auto *Session : UDIVEMonitorSession::ForDevice(this))
			if (Session->GetActiveInspectable() == this)
				Session->EndSession(EDIVESessionEndReason::Forced);
	auto Cleanup = [Weak = TWeakObjectPtr<UDIVEInspectableComponent>(this)]() {
		if (auto *Device = Weak.Get())
		{
			if (Device->RuntimeState)
				Device->RuntimeState->UnregisterDevice();
			Device->ActionExecutor = nullptr;
			Device->HeadlessExecution.Reset();
			Device->SemanticRegistry.Nodes.Reset();
			Device->bDeviceRegistrationChanging = false;
		}
	};
	// Existing Begin/Update/End hooks unwind against their own baseline before the epoch is retired.
	if (ActionExecutor)
		ActionExecutor->RetireDevice(MoveTemp(Cleanup));
	else
		Cleanup();
}
void UDIVEInspectableComponent::NotifyExternalChange()
{
	if (!IsInGameThread() || !RuntimeState)
		return;
	RuntimeState->NotifyExternalChange();
	if (ActionExecutor)
		ActionExecutor->InvalidateDefinitions(EDIVEActionReason::TopologyMismatch);
}
EDIVEActionReason UDIVEInspectableComponent::SetActionCatalog(UDIVEActionCatalogAsset *Catalog)
{
	if (!IsInGameThread())
		return EDIVEActionReason::WrongThread;
	if (bDeviceRegistrationChanging || (ActionExecutor && !ActionExecutor->IsTopologyMutationSafe()))
		return EDIVEActionReason::ReentrantCommand;
	TGuardValue<bool> Guard(bDeviceRegistrationChanging, true);
	TArray<FDIVEActionBinding> Copies;
	if (Catalog)
		for (const auto &Source : Catalog->Bindings)
		{
			auto Copy = Source;
			Copy.Actions.Reset();
			for (UDIVEDeviceAction *Template : Source.Actions)
			{
				auto *Action = Template ? DuplicateObject<UDIVEDeviceAction>(Template, this) : nullptr;
				if (Action)
				{
					Action->ClearFlags(RF_Public | RF_Standalone | RF_Transactional);
					Action->SetFlags(RF_Transient | RF_DuplicateTransient);
					Action->OnExecuted.Clear();
					if (auto *Continuous = Cast<UDIVEContinuousDeviceAction>(Action))
						Continuous->OnValueChanged.Clear();
				}
				Copy.Actions.Add(Action);
			}
			Copies.Add(MoveTemp(Copy));
		}
	FDIVECompiledDeviceTopology Candidate;
	if (RuntimeState && RuntimeState->IsDeviceRegistered())
	{
		TArray<const FDIVEActionBinding *> All;
		for (const auto &Binding : Bindings)
			All.Add(&Binding);
		for (const auto &Binding : Copies)
			All.Add(&Binding);
		if (!FDIVECompiledDeviceTopology::Compile(this, All, RuntimeState->GetTopology(), Candidate, TopologyError))
			return EDIVEActionReason::TopologyMismatch;
		if (!RuntimeState->PublishTopology(MoveTemp(Candidate)))
			return EDIVEActionReason::TopologyMismatch;
	}
	if (RuntimeState && RuntimeState->IsDeviceRegistered())
		SemanticRegistry = RuntimeState->GetTopology()->SemanticRegistry;
	ActionCatalog = Catalog;
	PublishedCatalog = Catalog;
	InstancedCatalogBindings = MoveTemp(Copies);
	if (ActionExecutor)
		ActionExecutor->InvalidateDefinitions();
	return EDIVEActionReason::None;
}
