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
