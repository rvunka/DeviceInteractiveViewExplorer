// Copyright (c) 2026. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "DIVEDisassembly.h"
#include "DIVECompiledDeviceTopology.h"
#include "UObject/Object.h"
#include "DIVEDeviceRuntimeState.generated.h"

class UDIVEDeviceRuntimeState;

/** Per-primitive rest pose + committed travel owned by the device. */
struct DIVERUNTIME_API FDrivenPrimitiveRest
{
	FTransform RelativeTransform = FTransform::Identity;
	float CommittedAngleDegrees = 0.f;
	float CommittedTurns = 0.f;
};

struct DIVERUNTIME_API FDrivenRestStore
{
	TMap<TWeakObjectPtr<const UPrimitiveComponent>, FDrivenPrimitiveRest> Rests;
	TWeakObjectPtr<UDIVEDeviceRuntimeState> Owner;

	void Compact();
	FDrivenPrimitiveRest &GetOrCapture(const UPrimitiveComponent *Target);
	FDrivenPrimitiveRest *Find(const UPrimitiveComponent *Target);
	void CommitAngle(const UPrimitiveComponent *Target, float AngleDegrees);
	void CommitTurns(const UPrimitiveComponent *Target, float Turns);
};

/** One part's authored installation record. All component links are weak. */
struct DIVERUNTIME_API FDIVEPartInstallation
{
	TWeakObjectPtr<UPrimitiveComponent> Root;
	FName BindingId;
	bool bDemounted = false;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FDIVEPartInstallRest> Rest;
};

/** Mutable device state. Owned by Inspectable, never by a Catalog or action. */
UCLASS(Transient)
class DIVERUNTIME_API UDIVEDeviceRuntimeState : public UObject
{
	GENERATED_BODY()
  public:
	bool IsDeviceRegistered() const
	{
		return bRegistered;
	}
	bool IsTopologyDirty() const
	{
		return bTopologyDirty;
	}
	uint64 GetTopologyRevision() const
	{
		return TopologyRevision;
	}
	uint64 GetStateRevision() const
	{
		return StateRevision;
	}
	uint64 GetPresentationRevision() const
	{
		return PresentationRevision;
	}
	void NotifyPresentationChanged(const UPrimitiveComponent *Member = nullptr, bool bStructureChanged = false);
	void NotifyStateChanged(const UPrimitiveComponent *Member = nullptr, bool bStructureChanged = false);
	/** Bounded, non-consuming journal: each local presenter has its own cursor. False requests a full refresh. */
	bool ReadPresentationChanges(uint64 Since, TSet<FGuid> &Parts, bool &bStructureChanged) const;
	void NotifyExternalChange()
	{
		bTopologyDirty = true;
		NotifyPresentationChanged();
	}
	const FDIVECompiledDeviceTopology *GetTopology() const
	{
		return bRegistered ? &Topology : nullptr;
	}
	bool PublishTopology(FDIVECompiledDeviceTopology &&Candidate);
	void UnregisterDevice();
	bool ValidateProjection(const UPrimitiveComponent *Target = nullptr) const;
	bool IsPartSeated(const UPrimitiveComponent *Member) const;
	FGuid GetDeviceEpoch() const
	{
		return DeviceEpoch;
	}
	uint64 AllocateExecutionSequence()
	{
		check(IsInGameThread());
		return ++NextExecutionSequence;
	}
	FDrivenRestStore &GetDrivenRest()
	{
		DrivenRest.Owner = this;
		return DrivenRest;
	}
	/** Capture once, before the first movement/detachment; subsequent operations reuse it. */
	FDIVEPartInstallation *CaptureInstallation(UPrimitiveComponent *Root, FName BindingId,
	                                           TArrayView<UPrimitiveComponent *const> Members);
	FDIVEPartInstallation *FindInstallation(UPrimitiveComponent *Member);
	const FDIVEPartInstallation *FindInstallation(const UPrimitiveComponent *Member) const;
	bool InstallPart(UPrimitiveComponent *Root);

  private:
	bool bRegistered = false;
	bool bTopologyDirty = false;
	uint64 TopologyRevision = 0, StateRevision = 0, PresentationRevision = 0;
	struct FPresentationChange
	{
		uint64 Revision;
		TSet<FGuid> Parts;
		bool bStructureChanged = false;
		bool bFull = false;
	};
	TArray<FPresentationChange> PresentationChanges;
	FDIVECompiledDeviceTopology Topology;
	FGuid DeviceEpoch = FGuid::NewGuid();
	uint64 NextExecutionSequence = 0;
	FDrivenRestStore DrivenRest;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FDIVEPartInstallation> Installations;
};
