#include "DIVEDevActions.h"
#include "DIVEConvention.h"
#include "DIVEMonitorSession.h"
#include "DIVEInspectableComponent.h"
#include "Components/PrimitiveComponent.h"
namespace
{
bool CanDebug(const FDIVEActionContext &C)
{
	const auto *Session = Cast<UDIVEMonitorSession>(C.HostOwner.Get());
	return Session && Session->IsSessionActive() && Session->GetActiveInspectable() == C.SourceComponent &&
	       IsValid(C.Target.Get());
}
} // namespace
UDIVESimulatePhysicsDevAction::UDIVESimulatePhysicsDevAction()
{
	RequiredCapabilities = int32(EDIVEHostCapability::Mutate) | int32(EDIVEHostCapability::Admin);
	DisplayName = NSLOCTEXT("DIVE", "ContextMenuSimulatePhysics", "Simulate Physics");
}
UDIVEDeleteMeshDevAction::UDIVEDeleteMeshDevAction()
{
	RequiredCapabilities = int32(EDIVEHostCapability::Mutate) | int32(EDIVEHostCapability::Admin);
	DisplayName = NSLOCTEXT("DIVE", "ContextMenuDeleteMesh", "Delete Mesh");
}
bool UDIVESimulatePhysicsDevAction::CanExecute_Implementation(const FDIVEActionContext &C) const
{
	return CanDebug(C) && UDIVEDeviceAction::CanExecute_Implementation(C);
}
FDIVEActionDisplayState UDIVESimulatePhysicsDevAction::GetDisplayState_Implementation(const FDIVEActionContext &C) const
{
	FDIVEActionDisplayState S;
	S.DisplayName = GetResolvedDisplayName();
	S.bVisible = true;
	S.bEnabled = CanExecute(C);
	S.bChecked = C.Target && C.Target->IsSimulatingPhysics();
	return S;
}
bool UDIVESimulatePhysicsDevAction::Execute_Implementation(const FDIVEActionContext &C)
{
	if (!CanExecute(C))
		return false;
	C.Target->SetMobility(EComponentMobility::Movable);
	C.Target->SetSimulatePhysics(!C.Target->IsSimulatingPhysics());
	if (auto *Device = Cast<UDIVEInspectableComponent>(C.SourceComponent))
		Device->NotifyExternalChange();
	return true;
}
bool UDIVEDeleteMeshDevAction::CanExecute_Implementation(const FDIVEActionContext &C) const
{
	return CanDebug(C) && UDIVEDeviceAction::CanExecute_Implementation(C);
}
FDIVEActionDisplayState UDIVEDeleteMeshDevAction::GetDisplayState_Implementation(const FDIVEActionContext &C) const
{
	FDIVEActionDisplayState S;
	S.DisplayName = GetResolvedDisplayName();
	S.bVisible = true;
	S.bEnabled = CanExecute(C);
	return S;
}
bool UDIVEDeleteMeshDevAction::Execute_Implementation(const FDIVEActionContext &C)
{
	if (!CanExecute(C))
		return false;
	C.Target->DestroyComponent();
	if (auto *Device = Cast<UDIVEInspectableComponent>(C.SourceComponent))
		Device->NotifyExternalChange();
	return true;
}

bool UDIVEDevActionLibrary::AddDebugDefaults(UDIVEInspectableComponent *Device)
{
	if (!IsValid(Device) || !IsInGameThread())
		return false;
	auto *Binding =
	    Device->Bindings.FindByPredicate([](const auto &B) { return B.BindingId == DIVE::kBindingBuiltInAdmin; });
	if (!Binding)
	{
		FDIVEActionBinding New;
		New.BindingId = DIVE::kBindingBuiltInAdmin;
		New.SectionId = DIVE::kSectionAdmin;
		New.Targets.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
		Binding = &Device->Bindings.Add_GetRef(New);
	}
	if (!Binding->Actions.ContainsByPredicate(
	        [](const TObjectPtr<UDIVEDeviceAction> &A) { return A && A->IsA<UDIVESimulatePhysicsDevAction>(); }))
		Binding->Actions.Add(NewObject<UDIVESimulatePhysicsDevAction>(Device, NAME_None, RF_Public | RF_Transactional));
	if (!Binding->Actions.ContainsByPredicate(
	        [](const TObjectPtr<UDIVEDeviceAction> &A) { return A && A->IsA<UDIVEDeleteMeshDevAction>(); }))
		Binding->Actions.Add(NewObject<UDIVEDeleteMeshDevAction>(Device, NAME_None, RF_Public | RF_Transactional));
	if (!Device->Sections.ContainsByPredicate([](const auto &S) { return S.SectionId == DIVE::kSectionAdmin; }))
	{
		FDIVEMenuSection Section;
		Section.SectionId = DIVE::kSectionAdmin;
		Section.Header = NSLOCTEXT("DIVE", "DevAdminSection", "Development");
		Device->Sections.Add(Section);
	}
	return true;
}
