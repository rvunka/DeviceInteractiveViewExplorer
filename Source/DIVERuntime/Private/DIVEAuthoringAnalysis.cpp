#include "DIVEAuthoringAnalysis.h"
#if WITH_EDITOR
#include "DIVEActionBindingValidation.h"
#include "DIVEControlProfile.h"
#include "DIVEActionExecutor.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVEInspectableComponent.h"
#include "Actions/DIVEBuiltInActions.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"
#include "Misc/DataValidation.h"
#include "UObject/UnrealType.h"
FDIVEAuthoringAnalysis FDIVEAuthoringAnalysis::Analyze(const UDIVEInspectableComponent *Device,
                                                       FDataValidationContext &Context,
                                                       const FDIVEActionHostHandle &Host)
{
	FDIVEAuthoringAnalysis Result;
	if (!IsInGameThread() || !IsValid(Device) || !Device->GetOwner())
	{
		Context.AddError(FText::FromString(TEXT("DIVE InvalidHost: device owner/world required")));
		return Result;
	}
	auto Error = [&](FName Binding, const UObject *Target, const TCHAR *Field, EDIVEActionReason Reason,
	                 const FString &Detail) {
		Context.AddError(FText::FromString(
		    FString::Printf(TEXT("Device '%s', binding '%s', target '%s', field '%s': %s: %s"), *Device->GetPathName(),
		                    *Binding.ToString(), *GetNameSafe(Target), Field,
		                    *StaticEnum<EDIVEActionReason>()->GetNameStringByValue(int64(Reason)), *Detail)));
	};
	TArray<UDIVEInspectableComponent *> Roots;
	Device->GetOwner()->GetComponents(Roots);
	if (Roots.Num() > 1)
		Error(NAME_None, Device, TEXT("InspectableRoots"), EDIVEActionReason::InvalidHost,
		      TEXT("One device feature root per actor required"));
	TArray<const FDIVEActionBinding *> Bindings;
	Device->GatherAuthoredBindings(Bindings);
	TArray<FDIVEMenuSection> Sections;
	Device->GatherAuthoredSections(Sections);
	TSet<FName> KnownSections;
	DIVEActionBindingValidation::ValidateSections(Sections, KnownSections, Context);
	DIVEActionBindingValidation::ValidateBindings(Bindings, KnownSections, Context);

	for (const auto *B : Bindings)
		if (B && B->PrimaryActionIndex == INDEX_NONE && B->Actions.Num() == 1 && B->Actions[0] &&
		    !B->Actions[0]->IsA<UDIVEContinuousDeviceAction>())
			Context.AddWarning(FText::FromString(FString::Printf(
			    TEXT(
			        "Binding '%s': single instant action has PrimaryActionIndex none; set PrimaryActionIndex=0 for LMB"),
			    *B->BindingId.ToString())));
	if (Device->ActionCatalog)
		for (const auto &B : Device->ActionCatalog->Bindings)
			for (const auto &A : B.Actions)
				if (A && (A->OnExecuted.IsBound() || (A->IsA<UDIVEContinuousDeviceAction>() &&
				                                      Cast<UDIVEContinuousDeviceAction>(A)->OnValueChanged.IsBound())))
					Context.AddWarning(FText::FromString(FString::Printf(
					    TEXT(
					        "Catalog template '%s': OnExecuted or OnValueChanged bound on asset; bind device Action/Value Event instead"),
					    *GetNameSafe(A.Get()))));
	if (!Device->GetWorld())
		return Result; // Templates receive structural checks on a placed/preview instance.
	FString CompileError;
	const auto *State = Device->FindRuntimeState();
	Result.bCompiled = FDIVECompiledDeviceTopology::Compile(Device, Bindings, State ? State->GetTopology() : nullptr,
	                                                        Result.Topology, CompileError);
	if (!Result.bCompiled)
	{
		Error(NAME_None, Device, TEXT("Bindings/Root/Holders"), EDIVEActionReason::TopologyMismatch, CompileError);
		return Result;
	}
	const auto Camera = Device->GetEffectiveCameraSettings();
	if (Camera.OrbitSensitivity <= 0 || Camera.ZoomSensitivity <= 0 || Camera.DefaultOrbitDistance <= 0 ||
	    Camera.MinOrbitDistanceCm <= 0 || Camera.MaxOrbitDistanceCm < Camera.MinOrbitDistanceCm ||
	    Camera.FocusBlendDuration < 0 || (Camera.bScaleZoomWithOrbitDistance && Camera.ZoomDistanceReferenceCm <= 0))
		Error(NAME_None, Device, TEXT("CameraSettings"), EDIVEActionReason::InvalidRequest,
		      TEXT("Positive sensitivities/distances, Min <= Max and nonnegative blend required"));
	if (!Device->HasPickHoverOverlay())
		Context.AddWarning(
		    FText::FromString(TEXT("DefaultPickHoverOverlayMaterial: no hover overlay material assigned")));
	for (const auto *Binding : Bindings)
	{
		TArray<UPrimitiveComponent *> Picks;
		Result.Topology.Resolve(Binding->Targets, Picks);
		if (Picks.IsEmpty() && Binding->Targets.MatchMode != EDIVETargetMatchMode::AnyPrimitive)
			Error(Binding->BindingId, Device, TEXT("Targets"), EDIVEActionReason::TargetLost,
			      TEXT("No compiled matches"));
		for (auto *Pick : Picks)
			for (const auto &ActionPtr : Binding->Actions)
			{
				const auto *Action = ActionPtr.Get();
				if (!Action)
					continue;
				FDIVEAuthoringRow Row;
				Row.BindingId = Binding->BindingId;
				Row.Action = Action;
				Row.Pick = Pick;
				Row.Driven = Pick;
				Row.bPrimaryCandidate = Binding->GetPrimaryAction() == Action;
				if (!Action->DriveTarget.IsEmpty())
				{
					TArray<UPrimitiveComponent *> Driven;
					Result.Topology.Resolve(Action->DriveTarget, Driven);
					if (Driven.Num() == 1)
						Row.Driven = Driven[0];
					else
						Row.Reason = EDIVEActionReason::AmbiguousTarget;
				}
				if (Action->IsA<UDIVEDemountPartAction>())
					if (const auto *Root = Result.Topology.DemountRoots.Find(Binding->BindingId))
						Row.Driven = *Root;
				if (const auto *Part = Result.Topology.FindPart(Row.Driven.Get()))
				{
					Row.Root = Part->Root;
					for (const auto &Member : Part->Members)
						Row.Payload.Add(GetNameSafe(Member.Get()));
					for (const auto &Id : Part->Holders)
						Row.Holders.Add(
						    GetNameSafe(Result.Topology.Parts[Result.Topology.PartById.FindChecked(Id)].Root.Get()));
					for (const auto &Id : Part->HeldBy)
						Row.HeldBy.Add(
						    GetNameSafe(Result.Topology.Parts[Result.Topology.PartById.FindChecked(Id)].Root.Get()));
				}
				const auto *Installation = State ? State->FindInstallation(Row.Driven.Get()) : nullptr;
				const bool bRuntimeDemounted = Installation && Installation->bDemounted;
				if (!bRuntimeDemounted &&
				    (Action->IsA<UDIVEPolarDriveAction>() || Action->IsA<UDIVELinearDriveAction>()) &&
				    !DIVE::IsKinematicControlProfile(Row.Driven.Get()))
					Row.Reason = EDIVEActionReason::UnsupportedProfile;
				if (Action->GetClass() == UDIVESimulatePhysicsAction::StaticClass() ||
				    Action->GetClass() == UDIVEDeleteMeshAction::StaticClass() ||
				    (Action->IsDevelopmentOnly() && Device->GetWorld()->WorldType == EWorldType::Editor))
					Row.Reason = EDIVEActionReason::InvalidAction;
				if (Row.Reason != EDIVEActionReason::None)
					Error(Row.BindingId, Row.Driven.Get(),
					      Row.Reason == EDIVEActionReason::UnsupportedProfile
					          ? DIVE::KinematicControlProfileField(Row.Driven.Get())
					          : TEXT("Actions/DriveTarget"),
					      Row.Reason, TEXT("Use supported kinematic profile or migrate legacy admin action"));
				Row.Availability.bVisible = true;
				Row.Availability.bEnabled = false;
				Row.Availability.Reason =
				    Row.Reason == EDIVEActionReason::None ? EDIVEActionReason::InvalidHost : Row.Reason;
				if (Host.IsSet() && State && State->IsDeviceRegistered())
				{
					const auto PickTarget = FDIVEFocusTarget::FromPrimitive(Pick, Device->ResolveSemanticPartId(Pick));
					const auto ActionContext = Device->MakeActionContext(
					    PickTarget, Pick->GetFName(), FVector2D::ZeroVector, FHitResult(), Binding->BindingId);
					Row.Availability = Device->GetActionExecutor()
					                       ->PrepareInvocation(Device->GetWorld(), Host,
					                                           const_cast<UDIVEDeviceAction *>(Action), ActionContext)
					                       .Availability;
				}
				Result.Rows.Add(MoveTemp(Row));
			}
	}
	TMap<FName, int32> Ranks;
	for (const auto *B : Bindings)
		Ranks.Add(B->BindingId, GetTargetMatchSpecificity(B->Targets.MatchMode));
	TMap<UPrimitiveComponent *, int32> BestPrimary;
	for (int32 Index = 0; Index < Result.Rows.Num(); ++Index)
	{
		const auto &Row = Result.Rows[Index];
		if (!Row.bPrimaryCandidate || !Row.Availability.bEnabled)
			continue;
		const int32 *Best = BestPrimary.Find(Row.Pick.Get());
		if (!Best || Ranks.FindChecked(Row.BindingId) > Ranks.FindChecked(Result.Rows[*Best].BindingId))
			BestPrimary.Add(Row.Pick.Get(), Index);
	}
	for (const auto &Pair : BestPrimary)
		Result.Rows[Pair.Value].bEffectivePrimary = true;
	TArray<UWidgetComponent *> Widgets;
	Device->GetOwner()->GetComponents(Widgets);
	const auto *Hardware = FindFProperty<FBoolProperty>(UWidgetComponent::StaticClass(), TEXT("bReceiveHardwareInput"));
	for (const auto *Widget : Widgets)
		if (Hardware && Hardware->GetPropertyValue_InContainer(Widget))
			Error(NAME_None, Widget, TEXT("ReceiveHardwareInput"), EDIVEActionReason::InvalidRequest,
			      TEXT("Disable hardware input; DIVE uses per-player WidgetInteraction"));
	return Result;
}
#endif
