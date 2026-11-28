// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"
#include "DIVEActionBinding.h"
#include "DIVEDisassembly.h"
class UDIVEInspectableComponent;

#if WITH_DEV_AUTOMATION_TESTS
struct FDIVETopologyDiagnostics
{
	uint64 CompileCalls = 0, ResolveCalls = 0, UncachedQueryScans = 0;
};
#endif
/** Immutable registration snapshot. All scene references are weak; no runtime action state. */
struct DIVERUNTIME_API FDIVECompiledComponent
{
	FString Key;
	TWeakObjectPtr<UPrimitiveComponent> Component;
	FName SemanticId;
	TArray<FName> Tags;
	FDIVEPartInstallRest Rest;
	TWeakObjectPtr<UPrimitiveComponent> BodyAlias;
};
struct DIVERUNTIME_API FDIVECompiledPart
{
	FGuid Id;
	FString Key;
	FName BindingId;
	TWeakObjectPtr<UPrimitiveComponent> Root;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> Members;
	TArray<FGuid> Holders;
	TArray<FGuid> HeldBy;
	TArray<FString> Resources;
	bool bStructural = false;
};
struct DIVERUNTIME_API FDIVECompiledBinding
{
	FName Id;
	FDIVETargetQuery Targets;
};
struct DIVERUNTIME_API FDIVECompiledDeviceTopology
{
	TArray<FDIVECompiledBinding> Bindings;
	TMap<TWeakObjectPtr<const UDIVEDeviceAction>, int32> BindingByAction;
	FDIVEPartTree SemanticRegistry;
	TArray<FDIVECompiledComponent> Components;
	TArray<FDIVECompiledPart> Parts;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, int32> ComponentIndex;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, int32> PartByComponent;
	TMap<FGuid, int32> PartById;
	TMap<FString, TArray<TWeakObjectPtr<UPrimitiveComponent>>> Queries;
	TMap<FName, TWeakObjectPtr<UPrimitiveComponent>> DemountRoots;
	TSet<TWeakObjectPtr<UPrimitiveComponent>> Independent;
	const FDIVECompiledPart *FindPart(const UPrimitiveComponent *Component) const;
	void Resolve(const FDIVETargetQuery &Query, TArray<UPrimitiveComponent *> &Out) const;
#if WITH_DEV_AUTOMATION_TESTS
	static FDIVETopologyDiagnostics GetDiagnostics();
	static void ResetDiagnostics();
#endif
	static FString QueryKey(const FDIVETargetQuery &Query);
	static bool Compile(const UDIVEInspectableComponent *Device, TArrayView<const FDIVEActionBinding *const> Bindings,
	                    const FDIVECompiledDeviceTopology *Previous, FDIVECompiledDeviceTopology &Out, FString &Error);
};
