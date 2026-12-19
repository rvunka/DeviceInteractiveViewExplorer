#pragma once
#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
/** Shared by authoring validation, Prepare and the execution hook. */
namespace DIVE
{
inline const TCHAR *KinematicControlProfileField(const UPrimitiveComponent *Target, bool bRequireParent = true)
{
	if (!IsValid(Target))
		return TEXT("DriveTarget");
	const FVector Scale = Target->GetComponentScale();
	if (!FMath::IsFinite(Scale.X) || !FMath::IsFinite(Scale.Y) || !FMath::IsFinite(Scale.Z) ||
	    Scale.X <= KINDA_SMALL_NUMBER || Scale.Y <= KINDA_SMALL_NUMBER || Scale.Z <= KINDA_SMALL_NUMBER)
		return TEXT("Scale.PositiveNonzero");
	for (const USceneComponent *Node = Target; Node; Node = Node->GetAttachParent())
	{
		const FVector RelativeScale = Node->GetRelativeScale3D();
		if (!FMath::IsFinite(RelativeScale.X) || !FMath::IsFinite(RelativeScale.Y) ||
		    !FMath::IsFinite(RelativeScale.Z) || RelativeScale.X <= KINDA_SMALL_NUMBER ||
		    RelativeScale.Y <= KINDA_SMALL_NUMBER || RelativeScale.Z <= KINDA_SMALL_NUMBER)
			return TEXT("Scale.PositiveNonzero");
	}
	if (Target->Mobility != EComponentMobility::Movable)
		return TEXT("Mobility");
	if (Target->IsWelded())
		return TEXT("WeldedBody");
	if (Target->BodyInstance.bAutoWeld)
		return TEXT("AutoWeld");
	if (Target->IsSimulatingPhysics() || Target->BodyInstance.bSimulatePhysics)
		return TEXT("SimulatePhysics");
	if (!CollisionEnabledHasQuery(Target->GetCollisionEnabled()))
		return TEXT("CollisionEnabled.Query");
	if (bRequireParent && !IsValid(Target->GetAttachParent()))
		return TEXT("AttachParent");
	return nullptr;
}
inline bool IsKinematicControlProfile(const UPrimitiveComponent *Target, bool bRequireParent = true)
{
	return KinematicControlProfileField(Target, bRequireParent) == nullptr;
}
} // namespace DIVE
