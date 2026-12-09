#include "DIVEGRIPPhysicalDriveProvider.h"
#include "DIVEInspectableComponent.h"
#include "DIVEPlayerComponent.h"
#include "DIVEDeviceRuntimeState.h"
#include "DIVEActionExecutor.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Dom/JsonObject.h"
#if DIVE_ACCEPTANCE_WITH_GRIP
#include "Hand/GRIPRigComponent.h"
#include "Hand/GRIPHandComponent.h"
#endif

bool DIVEAcceptanceBridgeSmoke(UWorld *World, APlayerController *PC, APawn *Pawn, UDIVEPlayerComponent *Player,
                               TSharedRef<FJsonObject> Report)
{
	bool Passed = true;
	auto Check = [&](const TCHAR *Name, bool OK) {
		Report->SetBoolField(Name, OK);
		Passed &= OK;
	};
	auto *BodyActor = World->SpawnActor<AActor>();
	auto *Body = NewObject<USphereComponent>(BodyActor);
	BodyActor->AddInstanceComponent(Body);
	BodyActor->SetRootComponent(Body);
	Body->SetSphereRadius(15.f);
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetCollisionProfileName(TEXT("PhysicsActor"));
	Body->SetEnableGravity(false);
	Body->BodyInstance.bAutoWeld = false;
	Body->RegisterComponent();
	Body->SetWorldLocation(FVector(200, 0, 150));
	Body->SetSimulatePhysics(true);
	auto *Device = NewObject<UDIVEInspectableComponent>(BodyActor);
	BodyActor->AddInstanceComponent(Device);
	Device->RegisterComponent();
	Check(TEXT("physical_part_registered"), Device->RegisterDevice() == EDIVEActionReason::None);
	auto *Provider = NewObject<UDIVEGRIPPhysicalDriveProvider>(Player);
#if DIVE_ACCEPTANCE_WITH_GRIP
	auto *Rig = NewObject<UGRIPRigComponent>(Pawn);
	Pawn->AddInstanceComponent(Rig);
	Rig->RegisterComponent();
	Provider->GripRigComponent.OverrideComponent = Rig;
#endif
	Provider->InitializeOnPawn(Pawn);
	FDIVEPawnPhysicalDriveContext Context;
	Context.HitComponent = Body;
	Context.FocusTarget = FDIVEFocusTarget::FromPrimitive(Body, NAME_None);
	Context.ViewLocation = FVector(0, 0, 150);
	Context.PickRayDir = FVector::ForwardVector;
	Context.PickHit = FHitResult(BodyActor, Body, Body->GetComponentLocation(), -FVector::ForwardVector);
	Context.PickHit.bBlockingHit = true;
	Report->SetBoolField(TEXT("diagnostic_locally_controlled"), Pawn->IsLocallyControlled());
	Report->SetBoolField(TEXT("diagnostic_target_simulating"), Body->IsSimulatingPhysics());
	FString SetupError;
	Report->SetStringField(TEXT("diagnostic_setup"), StaticEnum<EDIVEActionReason>()->GetNameStringByValue(
	                                                     int64(Provider->ValidateSetup(Pawn, SetupError))) +
	                                                     TEXT(":") + SetupError);
	const auto Prepared = Provider->PrepareDrive(Context);
	Report->SetStringField(TEXT("diagnostic_prepare_reason"),
	                       StaticEnum<EDIVEActionReason>()->GetNameStringByValue(int64(Prepared.Reason)));
	const auto Started = Provider->BeginDrive(Context);
	Report->SetStringField(TEXT("diagnostic_begin_reason"),
	                       StaticEnum<EDIVEActionReason>()->GetNameStringByValue(int64(Started.Reason)));
#if DIVE_ACCEPTANCE_WITH_GRIP
	Check(TEXT("real_grip_started"), Started.Status == EDIVEActionStatus::Active);
	auto *Hand = Rig->GetHand(Provider->GripRigSlotId);
	Report->SetBoolField(TEXT("diagnostic_hand_can_grip"), Hand && Hand->CanGripPrimitive(Body));
	Check(TEXT("real_hand_grabs_target"), Hand && Hand->IsGrabbing() && Hand->GetGrabbedPrimitive() == Body);
	auto *Successor = NewObject<UDIVEGRIPPhysicalDriveProvider>(Player);
	Successor->GripRigComponent.OverrideComponent = Rig;
	Successor->InitializeOnPawn(Pawn);
	const auto Transferred = Provider->TransferDrive(Started.Handle, Successor);
	Check(TEXT("lease_and_claim_handoff"), Transferred.Status == EDIVEActionStatus::Active);
	Provider->EndDrive(Started.Handle, false);
	Check(TEXT("stale_owner_cannot_release_successor"), Hand && Hand->IsGrabbing());
	Successor->EndDrive(Transferred.Handle, true);
	Check(TEXT("successor_release_ends_real_grab"), Hand && !Hand->IsGrabbing());
	const auto Second = Provider->BeginDrive(Context);
	Check(TEXT("second_grab_started"), Second.Status == EDIVEActionStatus::Active);
	if (Hand)
		Hand->ReleaseGrab();
	Provider->TickDrive(0.f);
	Check(TEXT("external_release_revokes_old_handle"),
	      Provider->EndDrive(Second.Handle, false).Reason == EDIVEActionReason::StaleHandle);
    // Real backend ownership failures must release only this provider's claim.
    FGRIPDriveLease Foreign;
    Check(TEXT("foreign_lease_acquired"), Rig->AcquireSlotDrive(Provider->GripRigSlotId, Pawn, 1000, Foreign) == EGRIPDriveLeaseResult::Success);
    const auto Denied = Provider->BeginDrive(Context);
    Check(TEXT("real_backend_denies_busy_lease"), Denied.Reason == EDIVEActionReason::LeaseDenied && !Denied.Handle.IsSet());
    Check(TEXT("denial_preserves_foreign_lease"), Rig->FeedSlotDrive(Foreign, FTransform::Identity) == EGRIPDriveLeaseResult::Success);
    Rig->ReleaseSlotDrive(Foreign);
    const auto Cancelled = Provider->BeginDrive(Context);
    Check(TEXT("grab_after_denial_has_no_leaked_claim"), Cancelled.Status == EDIVEActionStatus::Active);
    Provider->EndDrive(Cancelled.Handle, false);
    Check(TEXT("cancel_releases_actual_grab"), Hand && !Hand->IsGrabbing());
    const auto Preempted = Provider->BeginDrive(Context);
    Check(TEXT("grab_before_preemption"), Preempted.Status == EDIVEActionStatus::Active);
    Check(TEXT("foreign_preemption_acquired"), Rig->AcquireSlotDrive(Provider->GripRigSlotId, Pawn, 1000, Foreign) == EGRIPDriveLeaseResult::Success);
    Provider->TickDrive(0.f);
    Check(TEXT("preemption_revokes_old_execution"), Provider->EndDrive(Preempted.Handle, false).Reason == EDIVEActionReason::StaleHandle);
    Check(TEXT("preemption_preserves_foreign_token"), Rig->FeedSlotDrive(Foreign, FTransform::Identity) == EGRIPDriveLeaseResult::Success);
    Rig->ReleaseSlotDrive(Foreign);
    Check(TEXT("preemption_keeps_actual_grab_until_external_release"), Hand && Hand->IsGrabbing());
    if (Hand) Hand->ReleaseGrab();
    Provider->TickDrive(0.f);
    const auto LostSimulation = Provider->BeginDrive(Context);
    Check(TEXT("grab_before_simulation_loss"), LostSimulation.Status == EDIVEActionStatus::Active);
    Body->SetSimulatePhysics(false);
    Provider->TickDrive(0.f);
    Check(TEXT("simulation_loss_revokes_execution"), Provider->EndDrive(LostSimulation.Handle, false).Reason == EDIVEActionReason::StaleHandle);
    Body->SetSimulatePhysics(true);
    const auto LostSlot = Provider->BeginDrive(Context);
    Check(TEXT("grab_before_rig_removal"), LostSlot.Status == EDIVEActionStatus::Active);
    Rig->DestroyComponent();
    Provider->TickDrive(0.f);
    Check(TEXT("rig_removal_revokes_execution"), Provider->EndDrive(LostSlot.Handle, false).Reason == EDIVEActionReason::StaleHandle);
    Provider->ShutdownOnPawn();
    Rig = NewObject<UGRIPRigComponent>(Pawn);
    Pawn->AddInstanceComponent(Rig);
    Rig->RegisterComponent();
    Provider->GripRigComponent.OverrideComponent = Rig;
    Provider->InitializeOnPawn(Pawn);
    const auto LostHand = Provider->BeginDrive(Context);
    Check(TEXT("grab_before_hand_removal"), LostHand.Status == EDIVEActionStatus::Active);
    Hand = Rig->GetHand(Provider->GripRigSlotId);
    if (Hand) Hand->DestroyComponent();
    Provider->TickDrive(0.f);
    Check(TEXT("hand_removal_revokes_execution"), Provider->EndDrive(LostHand.Handle, false).Reason == EDIVEActionReason::StaleHandle);
	Successor->ShutdownOnPawn();
#else
	Check(TEXT("missing_backend_is_explicit"), Started.Reason == EDIVEActionReason::MissingBackend);
	Check(TEXT("missing_backend_has_no_execution_handle"), !Started.Handle.IsSet());
#endif
	Provider->ShutdownOnPawn();
	BodyActor->Destroy();
	return Passed;
}
