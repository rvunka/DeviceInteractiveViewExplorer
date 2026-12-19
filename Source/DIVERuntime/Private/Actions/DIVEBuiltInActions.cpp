// Copyright (c) 2026. All Rights Reserved.

#include "Actions/DIVEBuiltInActions.h"
#include "DIVEControlProfile.h"

#include "Components/PrimitiveComponent.h"
#include "DIVEDisassembly.h"
#include "DIVEDriveMapping.h"
#include "DIVEHierarchy.h"
#include "DIVEInspectableComponent.h"
#include "DIVEMonitorSession.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"

static bool IsPartSeated(const UPrimitiveComponent *Primitive, AActor *Host)
{
	if (Host)
		if (const auto *Device = Host->FindComponentByClass<UDIVEInspectableComponent>())
			if (const auto *State = Device->FindRuntimeState())
				if (State->IsDeviceRegistered())
					return State->IsPartSeated(Primitive);
	return DIVE::IsPrimitiveSeatedOnDevice(Primitive, Host);
}

namespace
{
UDIVEMonitorSession *ResolveSessionSubsystem(const UObject *WorldContext, const FDIVEActionContext &Context)
{
	return Cast<UDIVEMonitorSession>(Context.HostOwner.Get());
}

void ApplyDomainReadout(FDIVEInteractionValue &Value, const float DomainMin, const float DomainMax, const FText &Suffix)
{
	Value.Absolute = FMath::Lerp(DomainMin, DomainMax, Value.Normalized);
	Value.bHasDomainRange = true;
	Value.AbsoluteMin = DomainMin;
	Value.AbsoluteMax = DomainMax;
	Value.DisplaySuffix = Suffix;
	Value.Unit = EDIVEInteractionValueUnit::None;
}

float ClampToLimits(const float Value, const bool bLimit, const float BoundA, const float BoundB)
{
	if (!bLimit)
	{
		return Value;
	}
	return FMath::Clamp(Value, FMath::Min(BoundA, BoundB), FMath::Max(BoundA, BoundB));
}

float IntegrateAgainstLimits(const float Accumulated, const float Delta, const bool bLimit, const float BoundA,
                             const float BoundB)
{
	return ClampToLimits(Accumulated + Delta, bLimit, BoundA, BoundB);
}
} // namespace

UDIVEFocusAction::UDIVEFocusAction()
{
	RequiredCapabilities = int32(EDIVEHostCapability::Focus);
	bRequiresTargetClaim = false;
	DisplayName = NSLOCTEXT("DIVE", "ContextMenuFocus", "Focus");
	Presentation = EDIVEActionPresentation::Session;
}

bool UDIVEFocusAction::CanExecute_Implementation(const FDIVEActionContext &Context) const
{
	if (!Super::CanExecute_Implementation(Context))
	{
		return false;
	}

	return Context.PickTarget.Kind == EDIVEFocusKind::Primitive && Context.PickTarget.IsValidFocus();
}

bool UDIVEFocusAction::Execute_Implementation(const FDIVEActionContext &Context)
{
	UDIVEMonitorSession *Subsystem = ResolveSessionSubsystem(this, Context);
	if (!Subsystem || !CanExecute(Context))
	{
		return false;
	}

	return Subsystem->FocusTarget(Context.PickTarget, true);
}

UDIVEIsolateAction::UDIVEIsolateAction()
{
	RequiredCapabilities = int32(EDIVEHostCapability::Isolate);
	bRequiresTargetClaim = false;
	DisplayName = NSLOCTEXT("DIVE", "ContextMenuIsolate", "Isolate");
	Presentation = EDIVEActionPresentation::Session;
}

bool UDIVEIsolateAction::CanExecute_Implementation(const FDIVEActionContext &Context) const
{
	if (!Super::CanExecute_Implementation(Context))
	{
		return false;
	}

	UDIVEMonitorSession *Subsystem = ResolveSessionSubsystem(this, Context);
	return Subsystem && Subsystem->IsSessionActive() && Context.PickTarget.Kind == EDIVEFocusKind::Primitive &&
	       Context.PickTarget.IsValidFocus();
}

FDIVEActionDisplayState UDIVEIsolateAction::GetDisplayState_Implementation(const FDIVEActionContext &Context) const
{
	FDIVEActionDisplayState State = Super::GetDisplayState_Implementation(Context);
	if (const UDIVEMonitorSession *Subsystem = ResolveSessionSubsystem(this, Context))
	{
		State.bChecked = Subsystem->IsIsolationActiveForTarget(Context.PickTarget);
	}
	return State;
}

bool UDIVEIsolateAction::Execute_Implementation(const FDIVEActionContext &Context)
{
	UDIVEMonitorSession *Subsystem = ResolveSessionSubsystem(this, Context);
	if (!Subsystem || !CanExecute(Context))
	{
		return false;
	}

	return Subsystem->ToggleIsolationForTarget(Context.PickTarget);
}

UDIVENotifyAction::UDIVENotifyAction()
{
	DisplayName = NSLOCTEXT("DIVE", "ContextMenuNotify", "Notify");
}

bool UDIVENotifyAction::Execute_Implementation(const FDIVEActionContext &Context)
{
	if (!CanExecute(Context))
	{
		return false;
	}

	return true;
}

bool UDIVEPartsUnblockedCondition::Evaluate_Implementation(const FDIVEActionContext &Context) const
{
	if (Holders.IsEmpty())
	{
		return true;
	}

	const UDIVEInspectableComponent *Inspectable = Cast<UDIVEInspectableComponent>(Context.SourceComponent);
	AActor *DeviceHost = Context.DeviceHost.Get();
	if (!Inspectable || !DeviceHost)
	{
		return false;
	}

	TArray<UPrimitiveComponent *> Matches;
	Inspectable->CollectPrimitivesMatchingQueryUnfiltered(Holders, Matches);
	for (const UPrimitiveComponent *Primitive : Matches)
	{
		if (IsPartSeated(Primitive, DeviceHost))
		{
			return false;
		}
	}

	return true;
}

UDIVEDemountPartAction::UDIVEDemountPartAction()
{
	DisplayName = NSLOCTEXT("DIVE", "DemountPart", "Снять");
}

bool UDIVEDemountPartAction::CanExecute_Implementation(const FDIVEActionContext &Context) const
{
	if (!Super::CanExecute_Implementation(Context))
	{
		return false;
	}

	const UDIVEInspectableComponent *Inspectable = Cast<UDIVEInspectableComponent>(Context.SourceComponent);
	UPrimitiveComponent *Pick = Context.Target.Get();
	if (!Inspectable || !Pick)
	{
		return false;
	}

	UPrimitiveComponent *Root = DIVEDisassembly::ResolveDemountRoot(Inspectable, this, Pick);
	return Root && IsPartSeated(Root, Context.DeviceHost.Get());
}

FDIVEActionDisplayState UDIVEDemountPartAction::GetDisplayState_Implementation(const FDIVEActionContext &Context) const
{
	// Default GetDisplayState hides the row when Condition is false — Blocked covers must stay visible.
	// Hide entirely once Demounted so Install takes the menu slot.
	FDIVEActionDisplayState State;
	State.DisplayName = GetResolvedDisplayName();
	State.bChecked = false;

	const UDIVEInspectableComponent *Inspectable = Cast<UDIVEInspectableComponent>(Context.SourceComponent);
	UPrimitiveComponent *Pick = Context.Target.Get();
	UPrimitiveComponent *Root =
	    (Inspectable && Pick) ? DIVEDisassembly::ResolveDemountRoot(Inspectable, this, Pick) : nullptr;
	const bool bSeated = Root && IsPartSeated(Root, Context.DeviceHost.Get());
	State.bVisible = bSeated;
	State.bEnabled = CanExecute(Context);

	if (bSeated && !State.bEnabled && Inspectable)
	{
		if (const UDIVEPartsUnblockedCondition *Unblocked = Cast<UDIVEPartsUnblockedCondition>(Condition))
		{
			TArray<UPrimitiveComponent *> Holders;
			Inspectable->CollectPrimitivesMatchingQueryUnfiltered(Unblocked->Holders, Holders);
			TArray<FString> SeatedNames;
			constexpr int32 MaxHolderNames = 3;
			for (UPrimitiveComponent *Holder : Holders)
			{
				if (Holder && IsPartSeated(Holder, Context.DeviceHost.Get()))
				{
					SeatedNames.Add(Holder->GetFName().ToString());
					if (SeatedNames.Num() >= MaxHolderNames)
					{
						break;
					}
				}
			}
			if (SeatedNames.Num() > 0)
			{
				State.DisplayName =
				    FText::Format(NSLOCTEXT("DIVE", "DemountBlockedWithHolders", "{0}  [{1}]"),
				                  GetResolvedDisplayName(), FText::FromString(FString::Join(SeatedNames, TEXT(", "))));
			}
		}
	}

	return State;
}

bool UDIVEDemountPartAction::Execute_Implementation(const FDIVEActionContext &Context)
{
	if (!CanExecute(Context))
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable = Cast<UDIVEInspectableComponent>(Context.SourceComponent);
	UPrimitiveComponent *Pick = Context.Target.Get();
	if (!Inspectable || !Pick)
	{
		return false;
	}

	UPrimitiveComponent *Root = DIVEDisassembly::ResolveDemountRoot(Inspectable, this, Pick);
	if (!Root)
	{
		return false;
	}

	TArray<UPrimitiveComponent *> Aggregate;
	DIVEDisassembly::BuildDemountAggregate(Inspectable, this, Root, Aggregate);
	if (Aggregate.IsEmpty())
	{
		return false;
	}

	// Ensure root is first so Kinematic offset applies with the aggregate.
	Aggregate.Remove(Root);
	Aggregate.Insert(Root, 0);

	const FDIVEActionBinding *Binding = DIVEDisassembly::FindOwningBinding(Inspectable, this);
	FDIVEPartInstallation *Record = Inspectable->GetRuntimeState()->CaptureInstallation(
	    Root, Binding ? Binding->BindingId : Context.BindingId, Aggregate);
	if (!Record)
		return false;
	Record->bDemounted = true;
	Inspectable->GetRuntimeState()->NotifyStateChanged();
	DIVEDisassembly::ApplyDisposition(Aggregate, Disposition, KinematicOffset);
	return true;
}

namespace
{
struct FInstallRestSource
{
	const FDIVEPartInstallation *Record = nullptr;
	UPrimitiveComponent *Root = nullptr;
};

FInstallRestSource ResolveInstallRestSource(const UDIVEInspectableComponent *Inspectable,
                                            const UDIVEInstallPartAction *InstallAction, UPrimitiveComponent *Pick)
{
	FInstallRestSource Source;
	if (!Inspectable || !InstallAction || !Pick)
		return Source;
	const FDIVEActionBinding *Binding = DIVEDisassembly::FindOwningBinding(Inspectable, InstallAction);
	if (!Binding)
		return Source;
	TArray<UPrimitiveComponent *> Matches;
	Inspectable->CollectPrimitivesMatchingQueryUnfiltered(Binding->Targets, Matches);
	if (!Matches.Contains(Pick))
		return Source;
	const UDIVEDeviceRuntimeState *State = Inspectable->FindRuntimeState();
	const FDIVEPartInstallation *Record = State ? State->FindInstallation(Pick) : nullptr;
	if (Record && Record->BindingId == Binding->BindingId && Record->Root.IsValid())
	{
		Source.Record = Record;
		Source.Root = Record->Root.Get();
	}
	return Source;
}
} // namespace

UDIVEInstallPartAction::UDIVEInstallPartAction()
{
	DisplayName = NSLOCTEXT("DIVE", "InstallPart", "Установить");
}

bool UDIVEInstallPartAction::CanExecute_Implementation(const FDIVEActionContext &Context) const
{
	if (!Super::CanExecute_Implementation(Context))
	{
		return false;
	}

	const UDIVEInspectableComponent *Inspectable = Cast<UDIVEInspectableComponent>(Context.SourceComponent);
	UPrimitiveComponent *Pick = Context.Target.Get();
	const FInstallRestSource Source = ResolveInstallRestSource(Inspectable, this, Pick);
	if (!Source.Root || !Source.Record)
	{
		return false;
	}

	if (!Source.Record->bDemounted)
		return false;
	for (const auto &Pair : Source.Record->Rest)
	{
		if (!Pair.Key.IsValid() || !Pair.Value.FormerParent.IsValid())
			return false;
	}

	if (const auto *Topology = Inspectable->FindRuntimeState()->GetTopology())
	{
		const auto *Part = Topology->FindPart(Source.Root);
		if (!Part)
			return false;
		for (FGuid HeldId : Part->HeldBy)
		{
			const auto &Held = Topology->Parts[Topology->PartById.FindChecked(HeldId)];
			if (!Inspectable->FindRuntimeState()->IsPartSeated(Held.Root.Get()))
				return false;
		}
		return true;
	}
	// Inverse Holders: a fastener cannot be installed before the part it secures.
	TArray<const FDIVEActionBinding *> Bindings;
	Inspectable->GatherAuthoredBindings(Bindings);
	for (const FDIVEActionBinding *Binding : Bindings)
	{
		for (const auto &Action : Binding->Actions)
		{
			const UDIVEDemountPartAction *Demount = Cast<UDIVEDemountPartAction>(Action.Get());
			const UDIVEPartsUnblockedCondition *PartsCondition =
			    Demount ? Cast<UDIVEPartsUnblockedCondition>(Demount->Condition) : nullptr;
			if (!PartsCondition || PartsCondition->Holders.IsEmpty())
				continue;
			TArray<UPrimitiveComponent *> Holders;
			Inspectable->CollectPrimitivesMatchingQueryUnfiltered(PartsCondition->Holders, Holders);
			if (!Holders.Contains(Source.Root))
				continue;
			TArray<UPrimitiveComponent *> Parts;
			Inspectable->CollectPrimitivesMatchingQueryUnfiltered(Binding->Targets, Parts);
			if (Parts.IsEmpty())
				return false;
			UPrimitiveComponent *HeldRoot = DIVEDisassembly::ResolveDemountRoot(Inspectable, Demount, Parts[0]);
			if (!HeldRoot || !IsPartSeated(HeldRoot, Inspectable->GetOwner()))
				return false;
			const FDIVEPartInstallation *HeldRecord = Inspectable->FindRuntimeState()->FindInstallation(HeldRoot);
			if (HeldRecord && HeldRecord->bDemounted)
				return false;
		}
	}
	return true;
}

FDIVEActionDisplayState UDIVEInstallPartAction::GetDisplayState_Implementation(const FDIVEActionContext &Context) const
{
	FDIVEActionDisplayState State;
	State.DisplayName = GetResolvedDisplayName();
	State.bChecked = false;

	const UDIVEInspectableComponent *Inspectable = Cast<UDIVEInspectableComponent>(Context.SourceComponent);
	UPrimitiveComponent *Pick = Context.Target.Get();
	const FInstallRestSource Source = ResolveInstallRestSource(Inspectable, this, Pick);
	const bool bDemounted = Source.Record && Source.Record->bDemounted;
	State.bVisible = bDemounted;
	State.bEnabled = CanExecute(Context);
	return State;
}

bool UDIVEInstallPartAction::Execute_Implementation(const FDIVEActionContext &Context)
{
	if (!CanExecute(Context))
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable = Cast<UDIVEInspectableComponent>(Context.SourceComponent);
	UPrimitiveComponent *Pick = Context.Target.Get();
	FInstallRestSource Source = ResolveInstallRestSource(Inspectable, this, Pick);
	if (!Source.Record)
	{
		return false;
	}

	return Inspectable->GetRuntimeState()->InstallPart(Source.Root);
}

UDIVEMomentaryPressAction::UDIVEMomentaryPressAction()
{
	ResourceScope = EDIVEActionResourceScope::Control;
	DisplayName = NSLOCTEXT("DIVE", "MomentaryPress", "Press");
}

bool UDIVEMomentaryPressAction::BeginInteraction_Implementation(const FDIVEActionContext &Context)
{
	if (!CanExecute(Context))
	{
		return false;
	}

	NotifyValueChanged(1.f);
	return true;
}

void UDIVEMomentaryPressAction::UpdateInteraction_Implementation(const FDIVEInteractionUpdate &Update)
{
	(void)Update;
}

void UDIVEMomentaryPressAction::EndInteraction_Implementation(const bool bCommit)
{
	(void)bCommit;
	if (IsInteractionActive())
	{
		NotifyValueChanged(0.f);
	}
	NotifyInteractionCompleted();
}

namespace
{
FVector DriveAxisLocal(const EDIVEDriveAxis Axis)
{
	switch (Axis)
	{
	case EDIVEDriveAxis::X:
		return FVector::XAxisVector;
	case EDIVEDriveAxis::Y:
		return FVector::YAxisVector;
	default:
		return FVector::ZAxisVector;
	}
}

FVector DriveAxisWorld(const UPrimitiveComponent *Target, const EDIVEDriveAxis Axis)
{
	if (!Target)
	{
		return FVector::ZAxisVector;
	}
	return Target->GetComponentTransform().TransformVectorNoScale(DriveAxisLocal(Axis)).GetSafeNormal();
}

void SetDrivenRelativeRotation(UPrimitiveComponent *Target, const FQuat &NewRelativeQuat)
{
	if (Target)
	{
		Target->SetRelativeRotation(NewRelativeQuat, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void SetDrivenRelativeTransform(UPrimitiveComponent *Target, const FTransform &NewRelative)
{
	if (Target)
	{
		Target->SetRelativeTransform(NewRelative, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void ResetDrivenRestToCurrent(FDrivenPrimitiveRest &Rest, const UPrimitiveComponent *Target)
{
	Rest.RelativeTransform = Target->GetRelativeTransform();
	Rest.CommittedAngleDegrees = 0.f;
	Rest.CommittedTurns = 0.f;
}

float RotationDeltaDegrees(const FQuat &From, const FQuat &To)
{
	FVector DeltaAxis = FVector::ZeroVector;
	float DeltaRad = 0.f;
	(From.Inverse() * To).ToAxisAndAngle(DeltaAxis, DeltaRad);
	return FMath::Abs(FMath::UnwindDegrees(FMath::RadiansToDegrees(DeltaRad)));
}

bool IsRotationAroundAxis(const FQuat &From, const FQuat &To, const FVector &AxisLocal)
{
	FVector DeltaAxis = FVector::ZeroVector;
	float DeltaRad = 0.f;
	(From.Inverse() * To).ToAxisAndAngle(DeltaAxis, DeltaRad);
	const float Deg = FMath::Abs(FMath::UnwindDegrees(FMath::RadiansToDegrees(DeltaRad)));
	if (Deg <= 1.f || DeltaAxis.IsNearlyZero())
	{
		return true;
	}
	return FMath::Abs(FVector::DotProduct(DeltaAxis.GetSafeNormal(), AxisLocal.GetSafeNormal())) >= 0.98f;
}

bool IsOffsetAlongAxis(const FVector &From, const FVector &To, const FVector &AxisInParent)
{
	const FVector Axis = AxisInParent.GetSafeNormal();
	if (Axis.IsNearlyZero())
	{
		return false;
	}
	const FVector Delta = To - From;
	return (Delta - Axis * FVector::DotProduct(Delta, Axis)).Size() <= 0.1f;
}

// Recapture only when the part left this action's DOF. Full-transform Equals is unsafe at ±180.
void RecaptureLinearRestIfReoriented(FDrivenPrimitiveRest &Rest, const UPrimitiveComponent *Target)
{
	if (!Target)
	{
		return;
	}
	if (RotationDeltaDegrees(Rest.RelativeTransform.GetRotation(), Target->GetRelativeTransform().GetRotation()) > 1.f)
	{
		ResetDrivenRestToCurrent(Rest, Target);
	}
}

void RecaptureThreadedRestIfOffScrew(FDrivenPrimitiveRest &Rest, const UPrimitiveComponent *Target,
                                     const EDIVEDriveAxis Axis)
{
	if (!Target)
	{
		return;
	}

	const FTransform Current = Target->GetRelativeTransform();
	const FVector AxisLocal = DriveAxisLocal(Axis);
	if (!IsRotationAroundAxis(Rest.RelativeTransform.GetRotation(), Current.GetRotation(), AxisLocal))
	{
		ResetDrivenRestToCurrent(Rest, Target);
		return;
	}

	const FVector AxisInParent = Rest.RelativeTransform.TransformVectorNoScale(AxisLocal).GetSafeNormal();
	if (!IsOffsetAlongAxis(Rest.RelativeTransform.GetLocation(), Current.GetLocation(), AxisInParent))
	{
		ResetDrivenRestToCurrent(Rest, Target);
	}
}

float SignedDegreesAroundAxis(const FQuat &From, const FQuat &To, const FVector &AxisUnit)
{
	const FVector Axis = AxisUnit.GetSafeNormal();
	if (Axis.IsNearlyZero())
	{
		return 0.f;
	}

	const FQuat Delta = From.Inverse() * To;
	FVector DeltaAxis = FVector::ZeroVector;
	float DeltaRad = 0.f;
	Delta.ToAxisAndAngle(DeltaAxis, DeltaRad);
	if (DeltaAxis.IsNearlyZero())
	{
		return 0.f;
	}

	float Degrees = FMath::RadiansToDegrees(DeltaRad);
	if (FVector::DotProduct(DeltaAxis.GetSafeNormal(), Axis) < 0.f)
	{
		Degrees = -Degrees;
	}
	return FMath::UnwindDegrees(Degrees);
}

float UnwrapDegreesTowards(const float PrincipalDegrees, const float TowardsDegrees)
{
	return PrincipalDegrees + 360.f * FMath::RoundToFloat((TowardsDegrees - PrincipalDegrees) / 360.f);
}

float SeedUnwrappedDegrees(const float PrincipalDegrees, const float CommittedDegrees)
{
	const float Unwrapped = UnwrapDegreesTowards(PrincipalDegrees, CommittedDegrees);
	const float CommittedPrincipal = FMath::UnwindDegrees(CommittedDegrees);
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(PrincipalDegrees, CommittedPrincipal)) <= 2.f)
	{
		return Unwrapped;
	}
	return PrincipalDegrees;
}

float SeedTravelAlongAxis(const FTransform &Rest, const FTransform &Current, const FVector &AxisLocal)
{
	const FVector AxisInParent = Rest.TransformVectorNoScale(AxisLocal).GetSafeNormal();
	if (AxisInParent.IsNearlyZero())
	{
		return 0.f;
	}
	return FVector::DotProduct(Current.GetLocation() - Rest.GetLocation(), AxisInParent);
}

void ClearPolarGestureState(FVector &FrozenAxisWorld, FVector &AxisOrigin, FVector &PlaneBasisU, FVector &PlaneBasisV,
                            FVector &PreviousPlaneVector, bool &bAwaitingPolarSeed)
{
	FrozenAxisWorld = FVector::ZeroVector;
	AxisOrigin = FVector::ZeroVector;
	PlaneBasisU = FVector::ZeroVector;
	PlaneBasisV = FVector::ZeroVector;
	PreviousPlaneVector = FVector::ZeroVector;
	bAwaitingPolarSeed = false;
}

FTransform GestureFrame(const UPrimitiveComponent *Target)
{
	if (Target && Target->GetAttachParent())
		return Target->GetAttachParent()->GetSocketTransform(Target->GetAttachSocketName());
	return FTransform::Identity;
}

FDIVEInteractionUpdate InGestureFrame(const FDIVEInteractionUpdate &Update, const UPrimitiveComponent *Target)
{
	FDIVEInteractionUpdate Local = Update;
	const FTransform Frame = GestureFrame(Target);
	Local.ViewLocation = Frame.InverseTransformPosition(Update.ViewLocation);
	Local.PickRayDir = Frame.InverseTransformVector(Update.PickRayDir).GetSafeNormal();
	Local.ViewRotation = (Frame.GetRotation().Inverse() * Update.ViewRotation.Quaternion()).Rotator();
	return Local;
}

void InitializePolarGestureState(const FDIVEActionContext &Context, UPrimitiveComponent *Target,
                                 const EDIVEDriveAxis Axis, FVector &OutFrozenAxisWorld, FVector &OutAxisOrigin,
                                 FVector &OutPlaneBasisU, FVector &OutPlaneBasisV, FVector &OutPreviousPlaneVector,
                                 bool &bOutAwaitingPolarSeed)
{
	const FVector SeedPoint =
	    Context.PickHit.bBlockingHit ? FVector(Context.PickHit.ImpactPoint) : Target->GetComponentLocation();
	const FTransform Frame = GestureFrame(Target);
	OutFrozenAxisWorld = Frame.InverseTransformVectorNoScale(DriveAxisWorld(Target, Axis)).GetSafeNormal();
	OutAxisOrigin =
	    DIVE::ProjectPointOntoAxis(Frame.InverseTransformPosition(SeedPoint),
	                               Frame.InverseTransformPosition(Target->GetComponentLocation()), OutFrozenAxisWorld);
	DIVE::BuildAxisPlaneBasis(OutFrozenAxisWorld, OutPlaneBasisU, OutPlaneBasisV);
	// Live pointer seeds on the first Update. Using PickHit as previous would jump
	// when the gesture starts from the context menu (cursor is off the rim).
	OutPreviousPlaneVector = FVector::ZeroVector;
	bOutAwaitingPolarSeed = true;
}

} // namespace

bool UDIVEPolarDriveAction::CanExecute_Implementation(const FDIVEActionContext &Context) const
{
	return Super::CanExecute_Implementation(Context) && Context.Target != nullptr;
}

bool UDIVEPolarDriveAction::BeginInteraction_Implementation(const FDIVEActionContext &Context)
{
	UDIVEInspectableComponent *Device = Cast<UDIVEInspectableComponent>(Context.SourceComponent);
	if (!Device)
		return false;
	ActiveDeviceState = Device->GetRuntimeState();
	UPrimitiveComponent *Target = Context.Target.Get();
	if (!Target)
	{
		return false;
	}

	ActiveDeviceState->GetDrivenRest().Compact();
	if (!DIVE::IsKinematicControlProfile(Target, false))
		return false;
	ActiveTarget = Target;
	if (!SeedPolarFromRest(Target))
	{

		ActiveTarget.Reset();
		return false;
	}

	if (!IsInteractionActive())
	{
		ActiveTarget.Reset();
		return true;
	}

	InitializePolarGestureState(Context, Target, Axis, FrozenAxisWorld, AxisOrigin, PlaneBasisU, PlaneBasisV,
	                            PreviousPlaneVector, bAwaitingPolarSeed);
	GrabRadius = Context.PickHit.bBlockingHit
	                 ? FVector::VectorPlaneProject(
	                       GestureFrame(Target).InverseTransformPosition(Context.PickHit.ImpactPoint) - AxisOrigin,
	                       FrozenAxisWorld)
	                 : FVector::ZeroVector;
	bMappingChosen = false;
	bUseScreenDrag = false;
	ScreenDragDirection = FVector2D::ZeroVector;
	if (Context.bHasViewSample)
	{
		FDIVEInteractionUpdate Initial;
		Initial.ViewLocation = Context.ViewLocation;
		Initial.ViewRotation = Context.ViewRotation;
		Initial.PickRayDir = Context.PickRayDir;
		InitializePointerMapping(Initial, Target);
	}

	NotifyPolarValue();
	return true;
}

void UDIVEPolarDriveAction::InitializePointerMapping(const FDIVEInteractionUpdate &Update, UPrimitiveComponent *Target)
{
	const auto Local = InGestureFrame(Update, Target);
	const FVector Forward = Local.ViewRotation.Vector();
	const float Conditioning = FMath::Abs(FVector::DotProduct(Local.PickRayDir, FrozenAxisWorld));

	bMappingChosen = true;
	bUseScreenDrag = Conditioning < 0.25f;
	FVector Radius = GrabRadius;
	if (Radius.IsNearlyZero())
		Radius = FVector::VectorPlaneProject(-Forward, FrozenAxisWorld).GetSafeNormal();
	const FVector Tangent = GestureFrame(Target).TransformVector(FVector::CrossProduct(FrozenAxisWorld, Radius));
	ScreenDragDirection =
	    FVector2D(FVector::DotProduct(Tangent, Update.ViewRotation.RotateVector(FVector::RightVector)),
	              -FVector::DotProduct(Tangent, Update.ViewRotation.RotateVector(FVector::UpVector)))
	        .GetSafeNormal();
	if (ScreenDragDirection.IsNearlyZero())
		ScreenDragDirection = FVector2D(0.f, -1.f);
}

void UDIVEPolarDriveAction::UpdateInteraction_Implementation(const FDIVEInteractionUpdate &Update)
{
	UPrimitiveComponent *Target = ActiveTarget.Get();
	if (!Target || !IsInteractionActive() || ShouldStopPolarUpdates())
	{
		return;
	}

	const auto Local = InGestureFrame(Update, Target);
	const float Conditioning = FMath::Abs(FVector::DotProduct(Local.PickRayDir, FrozenAxisWorld));
	// Choose a gesture model once. No per-frame polar/fallback flip at the silhouette.
	if (!bMappingChosen)
		InitializePointerMapping(Update, Target);
	float DeltaDeg = 0.f;
	if (bUseScreenDrag)
	{
		DeltaDeg = FVector2D::DotProduct(Local.ScreenDelta, ScreenDragDirection) * DegreesPerPixel;
	}
	else
	{
		// A face-on gesture which becomes grazing pauses and rebases; never switches sign/gain.
		const float Radius = FMath::Max(GrabRadius.Size(), 0.001f);
		const auto Polar =
		    Conditioning >= 0.15f
		        ? DIVE::MapPointerToAxisAngle(AxisOrigin, FrozenAxisWorld, PlaneBasisU, PlaneBasisV, Local.ViewLocation,
		                                      Local.PickRayDir, PreviousPlaneVector, Radius * 0.05f)
		        : FDIVEPointerAxisAngleResult();
		if (bAwaitingPolarSeed || !Polar.bApplied || (Local.bHasScreenSample && Local.ScreenDelta.IsNearlyZero()))
		{
			PreviousPlaneVector = Polar.PlaneVector;
			bAwaitingPolarSeed = false;
		}
		else
		{
			DeltaDeg = Polar.DeltaDegrees;
			PreviousPlaneVector = Polar.PlaneVector;
			if (!Local.ScreenDelta.IsNearlyZero())
				DeltaDeg = FMath::Clamp(DeltaDeg, -Local.ScreenDelta.Size() * DegreesPerPixel * 4.f,
				                        Local.ScreenDelta.Size() * DegreesPerPixel * 4.f);
		}
	}
	if (FMath::IsNearlyZero(DeltaDeg))
	{
		return;
	}

	ApplyPolarDeltaDegrees(DeltaDeg);
	if (IsInteractionActive())
	{
		NotifyPolarValue();
	}
}

void UDIVEPolarDriveAction::EndInteraction_Implementation(const bool bCommit)
{
	if (UPrimitiveComponent *Target = ActiveTarget.Get())
	{
		if (bCommit)
		{
			CommitPolarRest(Target);
		}
		else
		{
			RestorePolarOnCancel(Target);
		}
	}

	ActiveTarget.Reset();
	ClearPolarAccumulated();
	ClearPolarGestureState(FrozenAxisWorld, AxisOrigin, PlaneBasisU, PlaneBasisV, PreviousPlaneVector,
	                       bAwaitingPolarSeed);
	NotifyInteractionCompleted();
}

UDIVERotaryDriveAction::UDIVERotaryDriveAction()
{
	ResourceScope = EDIVEActionResourceScope::Control;
	DisplayName = NSLOCTEXT("DIVE", "RotaryDrive", "Rotate");
}

bool UDIVERotaryDriveAction::SeedPolarFromRest(UPrimitiveComponent *Target)
{
	if (!Target)
	{
		return false;
	}

	StartRelativeRotation = Target->GetRelativeRotation();
	FDrivenPrimitiveRest &RestState = ActiveDeviceState->GetDrivenRest().GetOrCapture(Target);
	RestRelativeRotation = RestState.RelativeTransform.GetRotation();
	AccumulatedDegrees = SeedUnwrappedDegrees(
	    SignedDegreesAroundAxis(RestRelativeRotation, Target->GetRelativeRotation().Quaternion(), DriveAxisLocal(Axis)),
	    RestState.CommittedAngleDegrees);
	AccumulatedDegrees = ClampToLimits(AccumulatedDegrees, bLimitAngle, MinAngleDegrees, MaxAngleDegrees);
	ApplyAccumulated();
	return true;
}

void UDIVERotaryDriveAction::ApplyPolarDeltaDegrees(const float DeltaDegrees)
{
	AccumulatedDegrees =
	    IntegrateAgainstLimits(AccumulatedDegrees, DeltaDegrees, bLimitAngle, MinAngleDegrees, MaxAngleDegrees);
	ApplyAccumulated();
}

void UDIVERotaryDriveAction::CommitPolarRest(UPrimitiveComponent *Target)
{
	ActiveDeviceState->GetDrivenRest().CommitAngle(Target, GetAppliedDegrees());
}

void UDIVERotaryDriveAction::RestorePolarOnCancel(UPrimitiveComponent *Target)
{
	if (bRestoreOnCancel)
	{
		SetDrivenRelativeRotation(Target, FQuat(StartRelativeRotation));
		// The device listener must see the restored value before GestureEnded.
		SeedPolarFromRest(Target);
		NotifyPolarValue();
	}
}

void UDIVERotaryDriveAction::NotifyPolarValue()
{
	NotifyInteractionValue(MakeInteractionValue());
}

void UDIVERotaryDriveAction::ClearPolarAccumulated()
{
	AccumulatedDegrees = 0.f;
}

void UDIVERotaryDriveAction::ApplyAccumulated()
{
	UPrimitiveComponent *Target = ActiveTarget.Get();
	if (!Target)
	{
		return;
	}

	const FQuat DeltaQ(DriveAxisLocal(Axis), FMath::DegreesToRadians(GetAppliedDegrees()));
	const FQuat NewRelQuat = RestRelativeRotation * DeltaQ;
	SetDrivenRelativeRotation(Target, NewRelQuat);
}

float UDIVERotaryDriveAction::GetAppliedDegrees() const
{
	float Applied = AccumulatedDegrees;
	if (DetentStepDegrees > KINDA_SMALL_NUMBER)
	{
		Applied = FMath::GridSnap(Applied, DetentStepDegrees);
	}
	if (bLimitAngle)
	{
		const float Lo = FMath::Min(MinAngleDegrees, MaxAngleDegrees);
		const float Hi = FMath::Max(MinAngleDegrees, MaxAngleDegrees);
		Applied = FMath::Clamp(Applied, Lo, Hi);
	}
	return Applied;
}

float UDIVERotaryDriveAction::GetNormalizedValue() const
{
	const float Applied = GetAppliedDegrees();
	if (!bLimitAngle)
	{
		return FMath::Fmod(FMath::Abs(Applied), 360.f) / 360.f;
	}

	const float Lo = FMath::Min(MinAngleDegrees, MaxAngleDegrees);
	const float Hi = FMath::Max(MinAngleDegrees, MaxAngleDegrees);
	const float Span = Hi - Lo;
	if (Span <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	return (Applied - Lo) / Span;
}

FDIVEInteractionValue UDIVERotaryDriveAction::MakeInteractionValue() const
{
	FDIVEInteractionValue Value;
	Value.Normalized = GetNormalizedValue();
	if (bUseDomainReadout && bLimitAngle)
	{
		ApplyDomainReadout(Value, DomainMin, DomainMax, ReadoutSuffix);
	}
	else
	{
		Value.Absolute = GetAppliedDegrees();
		Value.bHasDomainRange = bLimitAngle;
		Value.AbsoluteMin = bLimitAngle ? FMath::Min(MinAngleDegrees, MaxAngleDegrees) : 0.f;
		Value.AbsoluteMax = bLimitAngle ? FMath::Max(MinAngleDegrees, MaxAngleDegrees) : 0.f;
		Value.Unit = EDIVEInteractionValueUnit::Degrees;
	}
	return Value;
}

UDIVEThreadedDriveAction::UDIVEThreadedDriveAction()
{
	DisplayName = NSLOCTEXT("DIVE", "ThreadedDrive", "Unscrew");
	DegreesPerPixel = 0.35f;
}

bool UDIVEThreadedDriveAction::BeginInteraction_Implementation(const FDIVEActionContext &Context)
{
	UDIVEInspectableComponent *Device = Cast<UDIVEInspectableComponent>(Context.SourceComponent);
	UPrimitiveComponent *Target = Context.Target.Get();
	if (!Device || !Target)
		return false;
	TArray<UPrimitiveComponent *> Aggregate;
	DIVEDisassembly::BuildThreadedReleaseAggregate(Device, Device->GetOwner(), Target, Aggregate);
	if (Aggregate.IsEmpty())
		Aggregate.Add(Target);
	const FDIVEActionBinding *Binding = DIVEDisassembly::FindOwningBinding(Device, this);
	FDIVEPartInstallation *Record = Device->GetRuntimeState()->CaptureInstallation(
	    Target, Binding ? Binding->BindingId : Context.BindingId, Aggregate);
	if (!Record || Record->bDemounted)
		return false;
	return Super::BeginInteraction_Implementation(Context);
}

bool UDIVEThreadedDriveAction::SeedPolarFromRest(UPrimitiveComponent *Target)
{
	if (!Target)
	{
		return false;
	}

	StartRelativeTransform = Target->GetRelativeTransform();
	FDrivenPrimitiveRest &RestState = ActiveDeviceState->GetDrivenRest().GetOrCapture(Target);
	if (!ActiveDeviceState->IsDeviceRegistered())
		RecaptureThreadedRestIfOffScrew(RestState, Target, Axis);
	RestRelativeTransform = RestState.RelativeTransform;
	if (PitchCmPerTurn > KINDA_SMALL_NUMBER)
	{
		AccumulatedTurns =
		    SeedTravelAlongAxis(RestRelativeTransform, StartRelativeTransform, DriveAxisLocal(Axis)) / PitchCmPerTurn;
	}
	else
	{
		const float PrincipalDegrees = SignedDegreesAroundAxis(
		    RestRelativeTransform.GetRotation(), StartRelativeTransform.GetRotation(), DriveAxisLocal(Axis));
		AccumulatedTurns = SeedUnwrappedDegrees(PrincipalDegrees, RestState.CommittedTurns * 360.f) / 360.f;
	}
	AccumulatedTurns = ClampToLimits(AccumulatedTurns, true, 0.f, TurnsToRelease);
	bReleased = false;
	ApplyAccumulated();
	if (GetAppliedTurns() >= TurnsToRelease - KINDA_SMALL_NUMBER)
	{
		ReleaseTarget();
	}
	return true;
}

void UDIVEThreadedDriveAction::ApplyPolarDeltaDegrees(const float DeltaDegrees)
{
	const float SignedTurns = (DeltaDegrees / 360.f) * (bPositiveDeltaLoosens ? 1.f : -1.f);
	AccumulatedTurns = IntegrateAgainstLimits(AccumulatedTurns, SignedTurns, true, 0.f, TurnsToRelease);
	ApplyAccumulated();
	if (GetAppliedTurns() >= TurnsToRelease - KINDA_SMALL_NUMBER)
	{
		ReleaseTarget();
	}
}

void UDIVEThreadedDriveAction::CommitPolarRest(UPrimitiveComponent *Target)
{
	ActiveDeviceState->GetDrivenRest().CommitTurns(Target, GetAppliedTurns());
}

void UDIVEThreadedDriveAction::RestorePolarOnCancel(UPrimitiveComponent *Target)
{
	if (!bReleased && bRestoreOnCancel)
	{
		SetDrivenRelativeTransform(Target, StartRelativeTransform);
		SeedPolarFromRest(Target);
		NotifyPolarValue();
	}
}

void UDIVEThreadedDriveAction::NotifyPolarValue()
{
	NotifyInteractionValue(MakeInteractionValue());
}

void UDIVEThreadedDriveAction::ClearPolarAccumulated()
{
	AccumulatedTurns = 0.f;
	bReleased = false;
}

bool UDIVEThreadedDriveAction::ShouldStopPolarUpdates() const
{
	return bReleased;
}

void UDIVEThreadedDriveAction::ApplyAccumulated()
{
	UPrimitiveComponent *Target = ActiveTarget.Get();
	if (!Target)
	{
		return;
	}

	const FVector AxisLocal = DriveAxisLocal(Axis);
	const float AppliedTurns = GetAppliedTurns();
	const FQuat DeltaQ(AxisLocal, FMath::DegreesToRadians(AppliedTurns * 360.f));
	const FVector AxisInParent = RestRelativeTransform.TransformVectorNoScale(AxisLocal).GetSafeNormal();
	const FVector RelOffset = AxisInParent * (AppliedTurns * PitchCmPerTurn);

	FTransform NewRel = RestRelativeTransform;
	NewRel.SetRotation(RestRelativeTransform.GetRotation() * DeltaQ);
	NewRel.SetTranslation(RestRelativeTransform.GetTranslation() + RelOffset);
	SetDrivenRelativeTransform(Target, NewRel);
}

void UDIVEThreadedDriveAction::ReleaseTarget()
{
	UPrimitiveComponent *Target = ActiveTarget.Get();
	if (!Target || bReleased)
	{
		return;
	}

	bReleased = true;

	const FDIVEActionContext Context = GetInteractionContext();
	UDIVEInspectableComponent *Inspectable = Cast<UDIVEInspectableComponent>(Context.SourceComponent);
	AActor *DeviceHost = Context.DeviceHost.Get();
	if (!DeviceHost)
	{
		DeviceHost = Target->GetOwner();
	}

	TArray<UPrimitiveComponent *> Aggregate;
	DIVEDisassembly::BuildThreadedReleaseAggregate(Inspectable, DeviceHost, Target, Aggregate);
	if (Aggregate.IsEmpty())
	{
		Aggregate.Add(Target);
	}
	else
	{
		Aggregate.Remove(Target);
		Aggregate.Insert(Target, 0);
	}

	FDIVEPartInstallation *Record = Inspectable ? Inspectable->GetRuntimeState()->FindInstallation(Target) : nullptr;
	if (!Record)
		return;
	Record->bDemounted = true;
	Inspectable->GetRuntimeState()->NotifyStateChanged();
	DIVEDisassembly::ApplyDisposition(Aggregate, Disposition, KinematicOffset);

	NotifyInteractionValue(MakeInteractionValue());
	NotifyInteractionCompleted();
}

float UDIVEThreadedDriveAction::GetAppliedTurns() const
{
	return FMath::Clamp(AccumulatedTurns, 0.f, TurnsToRelease);
}

float UDIVEThreadedDriveAction::GetNormalizedValue() const
{
	if (TurnsToRelease <= KINDA_SMALL_NUMBER)
	{
		return 1.f;
	}
	return FMath::Clamp(GetAppliedTurns() / TurnsToRelease, 0.f, 1.f);
}

FDIVEInteractionValue UDIVEThreadedDriveAction::MakeInteractionValue() const
{
	FDIVEInteractionValue Value;
	Value.Normalized = GetNormalizedValue();
	Value.Absolute = GetAppliedTurns();
	Value.bHasDomainRange = true;
	Value.AbsoluteMin = 0.f;
	Value.AbsoluteMax = TurnsToRelease;
	Value.Unit = EDIVEInteractionValueUnit::Turns;
	return Value;
}

UDIVELinearDriveAction::UDIVELinearDriveAction()
{
	ResourceScope = EDIVEActionResourceScope::Control;
	DisplayName = NSLOCTEXT("DIVE", "LinearDrive", "Slide");
}

bool UDIVELinearDriveAction::CanExecute_Implementation(const FDIVEActionContext &Context) const
{
	return Super::CanExecute_Implementation(Context) && Context.Target != nullptr;
}

namespace
{
void ClearLinearGestureState(FVector &FrozenAxisWorld, FVector &AxisOrigin, float &PreviousParameterCm,
                             bool &bHasPreviousParameter, bool &bAwaitingLinearSeed)
{
	FrozenAxisWorld = FVector::ZeroVector;
	AxisOrigin = FVector::ZeroVector;
	PreviousParameterCm = 0.f;
	bHasPreviousParameter = false;
	bAwaitingLinearSeed = false;
}

void InitializeLinearGestureState(const FDIVEActionContext &Context, UPrimitiveComponent *Target,
                                  const EDIVEDriveAxis Axis, FVector &OutFrozenAxisWorld, FVector &OutAxisOrigin,
                                  float &OutPreviousParameterCm, bool &bOutHasPreviousParameter,
                                  bool &bOutAwaitingLinearSeed)
{
	const FVector SeedPoint =
	    Context.PickHit.bBlockingHit ? FVector(Context.PickHit.ImpactPoint) : Target->GetComponentLocation();
	const FTransform Frame = GestureFrame(Target);
	OutFrozenAxisWorld = Frame.InverseTransformVectorNoScale(DriveAxisWorld(Target, Axis)).GetSafeNormal();
	OutAxisOrigin =
	    DIVE::ProjectPointOntoAxis(Frame.InverseTransformPosition(SeedPoint),
	                               Frame.InverseTransformPosition(Target->GetComponentLocation()), OutFrozenAxisWorld);
	// Live pointer seeds on the first Update. Using PickHit as previous would jump
	// when the gesture starts from the context menu (cursor is off the rail).
	OutPreviousParameterCm = 0.f;
	bOutHasPreviousParameter = false;
	bOutAwaitingLinearSeed = true;
}

} // namespace

bool UDIVELinearDriveAction::BeginInteraction_Implementation(const FDIVEActionContext &Context)
{
	UDIVEInspectableComponent *Device = Cast<UDIVEInspectableComponent>(Context.SourceComponent);
	if (!Device)
		return false;
	ActiveDeviceState = Device->GetRuntimeState();
	UPrimitiveComponent *Target = Context.Target.Get();
	if (!Target)
	{
		return false;
	}

	if (!DIVE::IsKinematicControlProfile(Target, false))
		return false;
	ActiveTarget = Target;
	StartRelativeTransform = Target->GetRelativeTransform();
	FDrivenPrimitiveRest &RestState = ActiveDeviceState->GetDrivenRest().GetOrCapture(Target);
	if (!ActiveDeviceState->IsDeviceRegistered())
		RecaptureLinearRestIfReoriented(RestState, Target);
	RestRelativeTransform = RestState.RelativeTransform;
	AccumulatedTravelCm = SeedTravelAlongAxis(RestRelativeTransform, StartRelativeTransform, DriveAxisLocal(Axis));
	AccumulatedTravelCm = ClampToLimits(AccumulatedTravelCm, bLimitTravel, MinTravelCm, MaxTravelCm);
	ApplyAccumulated();
	InitializeLinearGestureState(Context, Target, Axis, FrozenAxisWorld, AxisOrigin, PreviousParameterCm,
	                             bHasPreviousParameter, bAwaitingLinearSeed);
	bMappingChosen = false;
	bUseScreenDrag = false;
	if (Context.bHasViewSample)
	{
		FDIVEInteractionUpdate Initial;
		Initial.ViewLocation = Context.ViewLocation;
		Initial.ViewRotation = Context.ViewRotation;
		Initial.PickRayDir = Context.PickRayDir;
		InitializePointerMapping(Initial, Target);
	}

	NotifyInteractionValue(MakeInteractionValue());
	return true;
}

void UDIVELinearDriveAction::InitializePointerMapping(const FDIVEInteractionUpdate &Update, UPrimitiveComponent *Target)
{
	const auto Local = InGestureFrame(Update, Target);
	const float Conditioning = FVector::CrossProduct(Local.PickRayDir, FrozenAxisWorld).Size();

	bMappingChosen = true;
	bUseScreenDrag = Conditioning < 0.25f;
	const auto Right = Update.ViewRotation.RotateVector(FVector::RightVector);
	const auto Up = Update.ViewRotation.RotateVector(FVector::UpVector);
	const FVector WorldAxis = GestureFrame(Target).TransformVector(FrozenAxisWorld);
	ScreenDragDirection =
	    FVector2D(FVector::DotProduct(WorldAxis, Right), -FVector::DotProduct(WorldAxis, Up)).GetSafeNormal();
	if (ScreenDragDirection.IsNearlyZero())
		ScreenDragDirection = FVector2D(1.f, 0.f);
}

void UDIVELinearDriveAction::UpdateInteraction_Implementation(const FDIVEInteractionUpdate &Update)
{
	UPrimitiveComponent *Target = ActiveTarget.Get();
	if (!Target || !IsInteractionActive())
	{
		return;
	}

	const auto Local = InGestureFrame(Update, Target);
	const float Conditioning = FVector::CrossProduct(Local.PickRayDir, FrozenAxisWorld).Size();
	if (!bMappingChosen)
		InitializePointerMapping(Update, Target);
	float DeltaCm = 0.f;
	if (bUseScreenDrag)
		DeltaCm = FVector2D::DotProduct(Local.ScreenDelta, ScreenDragDirection) * CmPerPixel;
	else
	{
		const auto Travel =
		    Conditioning >= 0.15f
		        ? DIVE::MapPointerToAxisTravel(AxisOrigin, FrozenAxisWorld, Local.ViewLocation, Local.PickRayDir,
		                                       bHasPreviousParameter, PreviousParameterCm)
		        : FDIVEPointerAxisTravelResult();
		if (bAwaitingLinearSeed || !Travel.bApplied || (Local.bHasScreenSample && Local.ScreenDelta.IsNearlyZero()))
		{
			bHasPreviousParameter = Travel.bHasParameter;
			PreviousParameterCm = Travel.ParameterCm;
			bAwaitingLinearSeed = false;
		}
		else
		{
			DeltaCm = Travel.DeltaCm;
			PreviousParameterCm = Travel.ParameterCm;
			if (!Local.ScreenDelta.IsNearlyZero())
				DeltaCm = FMath::Clamp(DeltaCm, -Local.ScreenDelta.Size() * CmPerPixel * 4.f,
				                       Local.ScreenDelta.Size() * CmPerPixel * 4.f);
		}
	}
	if (FMath::IsNearlyZero(DeltaCm))
	{
		return;
	}
	AccumulatedTravelCm = IntegrateAgainstLimits(AccumulatedTravelCm, DeltaCm, bLimitTravel, MinTravelCm, MaxTravelCm);
	ApplyAccumulated();
	NotifyInteractionValue(MakeInteractionValue());
}

void UDIVELinearDriveAction::EndInteraction_Implementation(const bool bCommit)
{
	if (UPrimitiveComponent *Target = ActiveTarget.Get())
	{
		if (!bCommit && bRestoreOnCancel)
		{
			SetDrivenRelativeTransform(Target, StartRelativeTransform);
			AccumulatedTravelCm = ClampToLimits(
			    SeedTravelAlongAxis(RestRelativeTransform, StartRelativeTransform, DriveAxisLocal(Axis)),
			    bLimitTravel, MinTravelCm, MaxTravelCm);
			NotifyInteractionValue(MakeInteractionValue());
		}
	}

	ActiveTarget.Reset();
	AccumulatedTravelCm = 0.f;
	ClearLinearGestureState(FrozenAxisWorld, AxisOrigin, PreviousParameterCm, bHasPreviousParameter,
	                        bAwaitingLinearSeed);
	NotifyInteractionCompleted();
}

void UDIVELinearDriveAction::ApplyAccumulated()
{
	UPrimitiveComponent *Target = ActiveTarget.Get();
	if (!Target)
	{
		return;
	}

	const FVector AxisLocal = DriveAxisLocal(Axis);
	const FVector AxisInParent = RestRelativeTransform.TransformVectorNoScale(AxisLocal).GetSafeNormal();
	FTransform NewRel = StartRelativeTransform;
	NewRel.SetTranslation(RestRelativeTransform.GetTranslation() + AxisInParent * GetAppliedTravelCm());
	SetDrivenRelativeTransform(Target, NewRel);
}

float UDIVELinearDriveAction::GetAppliedTravelCm() const
{
	float Applied = AccumulatedTravelCm;
	if (DetentStepCm > KINDA_SMALL_NUMBER)
	{
		Applied = FMath::GridSnap(Applied, DetentStepCm);
	}
	if (bLimitTravel)
	{
		const float Lo = FMath::Min(MinTravelCm, MaxTravelCm);
		const float Hi = FMath::Max(MinTravelCm, MaxTravelCm);
		Applied = FMath::Clamp(Applied, Lo, Hi);
	}
	return Applied;
}

float UDIVELinearDriveAction::GetNormalizedValue() const
{
	if (!bLimitTravel)
	{
		// Unlimited: Normalized is not a position fraction. Consumers use Absolute (cm);
		// AbsoluteMax == 0 marks unbounded (HUD already prints Absolute cm).
		return 0.f;
	}

	const float Lo = FMath::Min(MinTravelCm, MaxTravelCm);
	const float Hi = FMath::Max(MinTravelCm, MaxTravelCm);
	const float Span = Hi - Lo;
	if (Span <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	return (GetAppliedTravelCm() - Lo) / Span;
}

FDIVEInteractionValue UDIVELinearDriveAction::MakeInteractionValue() const
{
	FDIVEInteractionValue Value;
	Value.Normalized = GetNormalizedValue();
	if (bUseDomainReadout && bLimitTravel)
	{
		ApplyDomainReadout(Value, DomainMin, DomainMax, ReadoutSuffix);
	}
	else
	{
		Value.Absolute = GetAppliedTravelCm();
		Value.bHasDomainRange = bLimitTravel;
		Value.AbsoluteMin = bLimitTravel ? FMath::Min(MinTravelCm, MaxTravelCm) : 0.f;
		Value.AbsoluteMax = bLimitTravel ? FMath::Max(MinTravelCm, MaxTravelCm) : 0.f;
		Value.Unit = EDIVEInteractionValueUnit::Centimeters;
	}
	return Value;
}
