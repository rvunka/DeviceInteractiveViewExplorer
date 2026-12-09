// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DIVEActionBinding.h"
#include "Components/PrimitiveComponent.h"

#include "DIVEDisassembly.generated.h"

class AActor;
class UPrimitiveComponent;
class UDIVEDeviceAction;
class UDIVEInspectableComponent;

UENUM(BlueprintType)
enum class EDIVEPartDisposition : uint8
{
	/** Detach + Simulate Physics (default; matches legacy Threaded). */
	Release UMETA(DisplayName = "Release"),
	/** Detach, keep kinematic; optional world offset on the root. */
	Kinematic UMETA(DisplayName = "Kinematic"),
	/** Detach + HiddenInGame + NoCollision + DIVE.Stash tag. */
	Stash UMETA(DisplayName = "Stash")
};

UENUM(BlueprintType)
enum class EDIVEOutlinerRowKind : uint8
{
	Primitive,
	SectionHeader
};

UENUM(BlueprintType)
enum class EDIVEOutlinerPartStatus : uint8
{
	Seated,
	Blocked,
	Demounted
};

/** Flattened query-tree row for the session outliner (not a Components copy). */
USTRUCT(BlueprintType)
struct DIVERUNTIME_API FDIVEOutlinerRow
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	FGuid PartId;

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	EDIVEOutlinerRowKind Kind = EDIVEOutlinerRowKind::Primitive;

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	TObjectPtr<UPrimitiveComponent> Primitive = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	int32 Indent = 0;

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	EDIVEOutlinerPartStatus Status = EDIVEOutlinerPartStatus::Seated;

	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	bool bStashed = false;

	/** Seated Holders names when Status is Blocked (presentation only). */
	UPROPERTY(BlueprintReadOnly, Category = "DIVE")
	TArray<FName> BlockedHolderNames;
};

/** Attach rest captured before Demount/Threaded Disposition (for Install). */
struct DIVERUNTIME_API FDIVEPartInstallRest
{
	TWeakObjectPtr<USceneComponent> FormerParent;
	FTransform RelativeToParent = FTransform::Identity;
	FName SocketName;
	ECollisionEnabled::Type Collision = ECollisionEnabled::QueryOnly;
	bool bHiddenInGame = false;
	FName CollisionProfile;
	FCollisionResponseContainer CollisionResponses;
	ECollisionChannel ObjectType = ECC_WorldDynamic;
	EComponentMobility::Type Mobility = EComponentMobility::Movable;
	bool bAutoWeld = false;
	bool bSimulating = false;
	bool bEnableGravity = true;
};

/**
 * Disassembly helpers (status, independent set, Demount aggregate, disposition).
 * Canon: Docs/Design_DeviceDisassembly.md Rev 3.2.
 */
namespace DIVEDisassembly
{
/** Owning Binding for an action instance (pointer match after Catalog DuplicateObject). */
DIVERUNTIME_API const FDIVEActionBinding *FindOwningBinding(const UDIVEInspectableComponent *Inspectable,
                                                            const UDIVEDeviceAction *Action);

/**
 * Independent primitives: every Threaded match, every Holders-query match,
 * and the explicit root per Demount Binding. Registered devices read the compiled snapshot.
 */
DIVERUNTIME_API void CollectIndependentPrimitives(const UDIVEInspectableComponent *Inspectable, AActor *DeviceHost,
                                                  TSet<UPrimitiveComponent *> &OutIndependent);

/**
 * Explicit compiled Demount root for the Binding that owns DemountAction.
 * Pick may be the root or any same-query payload mesh.
 */
DIVERUNTIME_API UPrimitiveComponent *ResolveDemountRoot(const UDIVEInspectableComponent *Inspectable,
                                                        const UDIVEDeviceAction *DemountAction,
                                                        UPrimitiveComponent *PickPrimitive);

/**
 * Reparent leftover independent under Root's former parent (KeepWorld), then collect
 * root + attach descendants minus independent + same-Binding payload siblings.
 */
DIVERUNTIME_API void BuildDemountAggregate(const UDIVEInspectableComponent *Inspectable,
                                           const UDIVEDeviceAction *DemountAction, UPrimitiveComponent *Root,
                                           TArray<UPrimitiveComponent *> &OutAggregate);

/**
 * Threaded release scope: Target + attach descendants minus independent.
 * Does not include same-query Demount payload siblings.
 */
DIVERUNTIME_API void BuildThreadedReleaseAggregate(const UDIVEInspectableComponent *Inspectable, AActor *DeviceHost,
                                                   UPrimitiveComponent *Target,
                                                   TArray<UPrimitiveComponent *> &OutAggregate);

/**
 * Apply disposition to every primitive in Aggregate.
 * KinematicOffset is applied in world space to every member when Disposition is Kinematic.
 * OutSavedCollision (optional) records pre-Stash collision for Install (phase 3).
 */
DIVERUNTIME_API void ApplyDisposition(TArrayView<UPrimitiveComponent *const> Aggregate,
                                      EDIVEPartDisposition Disposition,
                                      const FVector &KinematicOffset = FVector::ZeroVector,
                                      TMap<TWeakObjectPtr<UPrimitiveComponent>, uint8> *OutSavedCollision = nullptr);

/** Snapshot attach parent + relative transform for every primitive before detach. */
DIVERUNTIME_API void CaptureInstallRest(TArrayView<UPrimitiveComponent *const> Aggregate,
                                        TMap<TWeakObjectPtr<UPrimitiveComponent>, FDIVEPartInstallRest> &OutRest);

/**
 * Reattach KeepRelative in parent-before-child order, restore collision, clear Stash/Hidden.
 * Clears Rest and Collision maps for applied primitives. Returns false if nothing installed.
 */
DIVERUNTIME_API bool ApplyInstall(TMap<TWeakObjectPtr<UPrimitiveComponent>, FDIVEPartInstallRest> &RestByPrimitive,
                                  TMap<TWeakObjectPtr<UPrimitiveComponent>, uint8> *CollisionByPrimitive = nullptr);

/**
 * Resolve DriveTarget query relative to Pick. Empty query → Pick.
 * Exactly one match is required; ambiguous queries return nullptr.
 */
DIVERUNTIME_API UPrimitiveComponent *ResolveDriveTarget(const UDIVEInspectableComponent *Inspectable,
                                                        const FDIVETargetQuery &DriveTarget,
                                                        UPrimitiveComponent *PickPrimitive);

/**
 * Assembly/disassembly index: independent nodes (Threaded, Holders, Demount roots).
 * Seated Demount roots nest their seated Holders; everything else goes under Free.
 * No pick-interactive filter. Demount Holders still mark Blocked.
 */
DIVERUNTIME_API void BuildOutlinerRows(const UDIVEInspectableComponent *Inspectable, AActor *DeviceHost,
                                       TArray<FDIVEOutlinerRow> &OutRows);
/** Refresh one existing row without traversing the device or changing list membership. */
DIVERUNTIME_API bool RefreshOutlinerRow(const UDIVEInspectableComponent *Inspectable, FDIVEOutlinerRow &Row);
} // namespace DIVEDisassembly
