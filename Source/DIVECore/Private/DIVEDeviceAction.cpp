// Copyright (c) 2026. All Rights Reserved.

#include "DIVEDeviceAction.h"
#include "DIVEActionDefinition.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Components/PrimitiveComponent.h"
#include "Internationalization/Text.h"
#include "UObject/UnrealType.h"

bool UDIVEActionCondition::Evaluate_Implementation(const FDIVEActionContext &Context) const
{
	(void)Context;
	return true;
}

UWorld *UDIVEDeviceAction::GetWorld() const
{
	if (HasAnyFlags(RF_ClassDefaultObject))
	{
		return nullptr;
	}

	// Frozen definition parameters never acquire a world through their device/executor Outer chain.
	if (GetOuter() && GetOuter()->IsA<UDIVEActionDefinition>())
		return nullptr;

	// Prefer injected ExecutionWorld. Inspectable copies also walk Outer to the actor.
	if (UWorld *Injected = ExecutionWorld.Get())
	{
		return Injected;
	}

	for (const UObject *Outer = GetOuter(); Outer; Outer = Outer->GetOuter())
	{
		if (UWorld *World = Outer->GetWorld())
		{
			return World;
		}
	}

	return nullptr;
}

bool UDIVEDeviceAction::CanExecute_Implementation(const FDIVEActionContext &Context) const
{
	return EvaluateOwnCondition(Context);
}

FDIVEActionDisplayState UDIVEDeviceAction::GetDisplayState_Implementation(const FDIVEActionContext &Context) const
{
	FDIVEActionDisplayState State;
	State.DisplayName = GetResolvedDisplayName();
	State.bEnabled = CanExecute(Context);
	State.bVisible = EvaluateOwnCondition(Context);
	State.bChecked = false;
	return State;
}

bool UDIVEDeviceAction::Execute_Implementation(const FDIVEActionContext &Context)
{
	(void)Context;
	return false;
}

FText UDIVEDeviceAction::GetResolvedDisplayName() const
{
	if (!DisplayName.IsEmpty())
	{
		return DisplayName;
	}

	const UClass *ActionClass = GetClass();
	if (!ActionClass)
	{
		return FText::GetEmpty();
	}
#if WITH_EDITOR
	return ActionClass->GetDisplayNameText();
#else
	return FText::FromName(ActionClass->GetFName());
#endif
}

bool UDIVEContinuousDeviceAction::BeginInteraction_Implementation(const FDIVEActionContext &Context)
{
	(void)Context;
	return false;
}

void UDIVEContinuousDeviceAction::UpdateInteraction_Implementation(const FDIVEInteractionUpdate &Update)
{
	(void)Update;
}

void UDIVEContinuousDeviceAction::EndInteraction_Implementation(bool bCommit)
{
	(void)bCommit;
	NotifyInteractionCompleted();
}

void UDIVEContinuousDeviceAction::MarkInteractionActive(const FDIVEActionContext &Context)
{
	// At most one interaction per action instance (ensure fires if Begin overlaps).
	ensure(!bInteractionActive);
	bInteractionActive = true;
	ActiveContext.Capture(Context);
}

FDIVEActionContext UDIVEContinuousDeviceAction::GetInteractionContext() const
{
	return ActiveContext.Resolve();
}

void FDIVEActionContextSnapshot::Capture(const FDIVEActionContext &Context)
{
	Metadata = Context;
	DeviceHost = Context.DeviceHost.Get();
	SourceComponent = Context.SourceComponent.Get();
	Target = Context.Target.Get();
	PickPrimitive = Context.PickTarget.Primitive.Get();
	PickAnchor = Context.PickTarget.Anchor.Get();
	bHadTarget = Context.Target != nullptr;
	Metadata.DeviceHost = nullptr;
	Metadata.SourceComponent = nullptr;
	Metadata.Target = nullptr;
	Metadata.PickTarget.Primitive = nullptr;
	Metadata.PickTarget.Anchor = nullptr;
}

FDIVEActionContext FDIVEActionContextSnapshot::Resolve() const
{
	FDIVEActionContext Context = Metadata;
	Context.DeviceHost = DeviceHost.Get();
	Context.SourceComponent = SourceComponent.Get();
	Context.Target = Target.Get();
	Context.PickTarget.Primitive = PickPrimitive.Get();
	Context.PickTarget.Anchor = PickAnchor.Get();
	return Context;
}

namespace
{
FDIVEInteractionValue ClampNormalized(FDIVEInteractionValue Value)
{
	Value.Normalized = FMath::Clamp(Value.Normalized, 0.f, 1.f);
	return Value;
}

FText FormatNumber(const float Number, const int32 MaxFractionDigits)
{
	FNumberFormattingOptions Options;
	Options.MinimumFractionalDigits = 0;
	Options.MaximumFractionalDigits = MaxFractionDigits;
	Options.RoundingMode = ERoundingMode::HalfFromZero;
	return FText::AsNumber(Number, &Options);
}
} // namespace

FText DIVE::FormatInteractionValueReadout(const FText &Label, const FDIVEInteractionValue &Value)
{
	if (Value.bHasDomainRange)
	{
		FText Suffix = Value.DisplaySuffix;
		if (Suffix.IsEmpty())
			switch (Value.Unit)
			{
			case EDIVEInteractionValueUnit::Degrees:
				Suffix = FText::AsCultureInvariant(TEXT("°"));
				break;
			case EDIVEInteractionValueUnit::Centimeters:
				Suffix = FText::AsCultureInvariant(TEXT("cm"));
				break;
			case EDIVEInteractionValueUnit::Turns:
				Suffix = NSLOCTEXT("DIVE", "ValueReadoutUnitTurns", "turns");
				break;
			default:
				break;
			}

		return FText::Format(NSLOCTEXT("DIVE", "ValueReadoutDomainRange", "{0}: {1} [{2}…{3}] {4}"), Label,
		                     FormatNumber(Value.Absolute, 2), FormatNumber(Value.AbsoluteMin, 2),
		                     FormatNumber(Value.AbsoluteMax, 2), Suffix);
	}
	const bool bDomainStyle = !Value.DisplaySuffix.IsEmpty() ||
	                          (Value.Unit == EDIVEInteractionValueUnit::None && Value.AbsoluteMax > KINDA_SMALL_NUMBER);

	if (bDomainStyle)
	{
		if (Value.AbsoluteMax > KINDA_SMALL_NUMBER)
		{
			if (!Value.DisplaySuffix.IsEmpty())
			{
				return FText::Format(NSLOCTEXT("DIVE", "ValueReadoutDomainSpan", "{0}: {1} / {2} {3}"), Label,
				                     FormatNumber(Value.Absolute, 2), FormatNumber(Value.AbsoluteMax, 2),
				                     Value.DisplaySuffix);
			}
			return FText::Format(NSLOCTEXT("DIVE", "ValueReadoutDomainSpanNoSuffix", "{0}: {1} / {2}"), Label,
			                     FormatNumber(Value.Absolute, 2), FormatNumber(Value.AbsoluteMax, 2));
		}
		return FText::Format(NSLOCTEXT("DIVE", "ValueReadoutDomain", "{0}: {1} {2}"), Label,
		                     FormatNumber(Value.Absolute, 2), Value.DisplaySuffix);
	}

	switch (Value.Unit)
	{
	case EDIVEInteractionValueUnit::Degrees:
		return FText::Format(NSLOCTEXT("DIVE", "ValueReadoutDegrees", "{0}: {1}°"), Label,
		                     FormatNumber(Value.Absolute, 1));
	case EDIVEInteractionValueUnit::Turns:
		if (Value.AbsoluteMax > KINDA_SMALL_NUMBER)
		{
			return FText::Format(NSLOCTEXT("DIVE", "ValueReadoutTurnsSpan", "{0}: {1} / {2}"), Label,
			                     FormatNumber(Value.Absolute, 2), FormatNumber(Value.AbsoluteMax, 2));
		}
		return FText::Format(NSLOCTEXT("DIVE", "ValueReadoutTurns", "{0}: {1}"), Label,
		                     FormatNumber(Value.Absolute, 2));
	case EDIVEInteractionValueUnit::Centimeters:
		if (Value.AbsoluteMax > KINDA_SMALL_NUMBER)
		{
			return FText::Format(NSLOCTEXT("DIVE", "ValueReadoutCentimetersSpan", "{0}: {1} / {2} cm"), Label,
			                     FormatNumber(Value.Absolute, 2), FormatNumber(Value.AbsoluteMax, 2));
		}
		return FText::Format(NSLOCTEXT("DIVE", "ValueReadoutCentimeters", "{0}: {1} cm"), Label,
		                     FormatNumber(Value.Absolute, 2));
	case EDIVEInteractionValueUnit::None:
	default:
		return FText::Format(NSLOCTEXT("DIVE", "ValueReadoutNormalized", "{0}: {1}"), Label,
		                     FormatNumber(Value.Normalized, 2));
	}
}

void UDIVEContinuousDeviceAction::NotifyValueChanged(const float NormalizedValue)
{
	FDIVEInteractionValue Value;
	Value.Normalized = NormalizedValue;
	NotifyInteractionValue(Value);
}

void UDIVEContinuousDeviceAction::NotifyInteractionValue(const FDIVEInteractionValue &Value)
{
	const FDIVEActionContext Context = GetInteractionContext();
	OnValueChanged.Broadcast(this, Context, ClampNormalized(Value));
}

void UDIVEContinuousDeviceAction::NotifyInteractionCompleted()
{
	bInteractionActive = false;
	ActiveContext = FDIVEActionContextSnapshot();
}

bool UDIVEContinuousDeviceAction::Execute_Implementation(const FDIVEActionContext &Context)
{
	(void)Context;
	return false;
}

FDIVEActionHookScope::FDIVEActionHookScope(UDIVEDeviceAction *InAction, FName Hook) : Action(InAction)
{
	if (Action)
	{
		Previous = Action->AuthorizedHook;
		Action->AuthorizedHook = Hook;
	}
}
FDIVEActionHookScope::~FDIVEActionHookScope()
{
	if (Action)
		Action->AuthorizedHook = Previous;
}
void UDIVEDeviceAction::ProcessEvent(UFunction *Function, void *Parameters)
{
	const FName Name = Function ? Function->GetFName() : NAME_None;
	const bool bMutation = Name == TEXT("Execute") || Name == TEXT("BeginInteraction") ||
	                       Name == TEXT("UpdateInteraction") || Name == TEXT("EndInteraction");
	if (bMutation)
	{
		if (!IsInGameThread() || AuthorizedHook != Name)
		{
			if (Function && Parameters)
				if (auto *Return = CastField<FBoolProperty>(Function->GetReturnProperty()))
					Return->SetPropertyValue_InContainer(Parameters, false);
			return;
		}
		// The permitted event is consumed before entering native/BP code. Recursive calls are commands, not hooks.
		TGuardValue<FName> Guard(AuthorizedHook, NAME_None);
		Super::ProcessEvent(Function, Parameters);
		return;
	}
	Super::ProcessEvent(Function, Parameters);
}

bool UDIVEDeviceAction::DispatchExecute(const FDIVEActionContext &Context)
{
	struct FParameters
	{
		FDIVEActionContext Context;
		bool ReturnValue = false;
	} Parameters;
	Parameters.Context = Context;
	ProcessEvent(FindFunctionChecked(TEXT("Execute")), &Parameters);
	return Parameters.ReturnValue;
}
bool UDIVEContinuousDeviceAction::DispatchBegin(const FDIVEActionContext &Context)
{
	struct FParameters
	{
		FDIVEActionContext Context;
		bool ReturnValue = false;
	} Parameters;
	Parameters.Context = Context;
	ProcessEvent(FindFunctionChecked(TEXT("BeginInteraction")), &Parameters);
	return Parameters.ReturnValue;
}
void UDIVEContinuousDeviceAction::DispatchUpdate(const FDIVEInteractionUpdate &Update)
{
	struct FParameters
	{
		FDIVEInteractionUpdate Update;
	} Parameters;
	Parameters.Update = Update;
	ProcessEvent(FindFunctionChecked(TEXT("UpdateInteraction")), &Parameters);
}
void UDIVEContinuousDeviceAction::DispatchEnd(bool bCommit)
{
	struct FParameters
	{
		bool bCommit;
	} Parameters{bCommit};
	ProcessEvent(FindFunctionChecked(TEXT("EndInteraction")), &Parameters);
}

bool UDIVEDeviceAction::EvaluateOwnCondition(const FDIVEActionContext &Context) const
{
	return PreparedCondition.IsSet() ? PreparedCondition.GetValue() : (!Condition || Condition->Evaluate(Context));
}
FDIVEActionPredicateScope::FDIVEActionPredicateScope(UDIVEDeviceAction *InAction, bool Result) : Action(InAction)
{
	if (Action)
	{
		Previous = Action->PreparedCondition;
		Action->PreparedCondition = Result;
	}
}
FDIVEActionPredicateScope::~FDIVEActionPredicateScope()
{
	if (Action)
		Action->PreparedCondition = Previous;
}
