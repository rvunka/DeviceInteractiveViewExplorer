#pragma once
#include "CoreMinimal.h"
#if WITH_EDITOR
#include "DIVECompiledDeviceTopology.h"
#include "DIVEActionProtocol.h"
class FDataValidationContext;
class UDIVEInspectableComponent;
struct DIVERUNTIME_API FDIVEAuthoringRow
{
	FName BindingId;
	TWeakObjectPtr<const UDIVEDeviceAction> Action;
	TWeakObjectPtr<UPrimitiveComponent> Pick, Driven, Root;
	TArray<FString> Payload, Holders, HeldBy;
	bool bPrimaryCandidate = false, bEffectivePrimary = false;
	FDIVEActionAvailability Availability;
	EDIVEActionReason Reason = EDIVEActionReason::None;
};
/** One immutable compiler snapshot for all consumers; never registers or mutates the device. */
struct DIVERUNTIME_API FDIVEAuthoringAnalysis
{
	FDIVECompiledDeviceTopology Topology;
	TArray<FDIVEAuthoringRow> Rows;
	bool bCompiled = false;
	static FDIVEAuthoringAnalysis Analyze(const UDIVEInspectableComponent *Device, FDataValidationContext &Context,
	                                      const FDIVEActionHostHandle &Host = {});
};
#endif
