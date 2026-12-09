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
	Successor->ShutdownOnPawn();
#else
	Check(TEXT("missing_backend_is_explicit"), Started.Reason == EDIVEActionReason::MissingBackend);
	Check(TEXT("missing_backend_has_no_execution_handle"), !Started.Handle.IsSet());
#endif
	Provider->ShutdownOnPawn();
	BodyActor->Destroy();
	return Passed;
}
