// Copyright (c) 2026. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Actions/DIVEBuiltInActions.h"
#include "DIVEActionBinding.h"
#include "DIVEActionCatalogAsset.h"
#include "DIVECameraRig.h"
#include "DIVEConvention.h"
#include "DIVEDeviceAction.h"
#include "DIVEDisassembly.h"
#include "DIVEDriveMapping.h"
#include "DIVEHierarchy.h"
#include "DIVEInspectableComponent.h"
#include "DIVEDevActions.h"
#include "DIVEPlayerComponent.h"
#include "DIVEMonitorSession.h"
#include "DIVETypes.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/DIVEGeometryTestAccess.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Tests/DIVEActionValueSinkTestTypes.h"
#include "Tests/DIVEPawnPhysicalDriveTestTypes.h"
#include "UObject/Package.h"

#if WITH_EDITOR
#include "DIVEActionBindingValidation.h"
#include "Misc/DataValidation.h"
#endif

namespace
{
constexpr EAutomationTestFlags SmokeUnitTestFlags =
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::SmokeFilter;

ADIVETestPhysicalDrivePawn *SpawnSmokeHost(UWorld *World)
{
	if (!World)
	{
		return nullptr;
	}

	ADIVETestPhysicalDrivePawn *Host = World->SpawnActor<ADIVETestPhysicalDrivePawn>(
	    ADIVETestPhysicalDrivePawn::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	if (Host && !Host->GetRootComponent())
	{
		USceneComponent *Root = NewObject<USceneComponent>(Host, TEXT("TestDeviceRoot"));
		Root->SetMobility(EComponentMobility::Movable);
		Host->SetRootComponent(Root);
		Host->AddInstanceComponent(Root);
		Root->RegisterComponent();
	}
	return Host;
}

USphereComponent *MakeSphereOnHost(AActor *Host, const FName Name, const float Radius)
{
	if (!Host)
	{
		return nullptr;
	}

	USphereComponent *Sphere = NewObject<USphereComponent>(Host, Name);
	if (!Sphere)
	{
		return nullptr;
	}

	Sphere->SetSphereRadius(Radius);
	Sphere->BodyInstance.bAutoWeld = false;
	Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	if (USceneComponent *Root = Host->GetRootComponent())
	{
		Sphere->SetupAttachment(Root);
	}
	else
	{
		Host->SetRootComponent(Sphere);
	}

	Host->AddInstanceComponent(Sphere);
	if (!Sphere->IsRegistered())
	{
		Sphere->RegisterComponent();
	}

	return Sphere;
}

FDIVEInteractionUpdate MakePolarUpdateAroundAxis(const FVector &AxisWorld, const float AngleDegrees,
                                                 const float RimRadiusCm = 10.f, const float RayOffsetCm = 100.f)
{
	FDIVEInteractionUpdate Update;
	FVector BasisU = FVector::ZeroVector;
	FVector BasisV = FVector::ZeroVector;
	DIVE::BuildAxisPlaneBasis(AxisWorld, BasisU, BasisV);

	const FVector Axis = AxisWorld.GetSafeNormal();
	const float Rad = FMath::DegreesToRadians(AngleDegrees);
	const FVector RimPoint = BasisU * (RimRadiusCm * FMath::Cos(Rad)) + BasisV * (RimRadiusCm * FMath::Sin(Rad));
	// Offset along the axis so the ray is not parallel to the drive plane.
	const FVector RayStart = RimPoint + Axis * RayOffsetCm;
	Update.ViewLocation = RayStart;
	Update.PickRayDir = -Axis;
	Update.DeltaTime = 0.016f;
	return Update;
}

FDIVEInteractionUpdate MakeZUpPolarUpdate(const float AngleDegrees, const float RimRadiusCm = 10.f)
{
	return MakePolarUpdateAroundAxis(FVector::UpVector, AngleDegrees, RimRadiusCm);
}

FDIVEInteractionUpdate MakeXAxisPolarUpdate(const float AngleDegrees, const float RimRadiusCm = 10.f)
{
	return MakePolarUpdateAroundAxis(FVector::ForwardVector, AngleDegrees, RimRadiusCm);
}

/** Ray perpendicular to AxisWorld whose closest point on the axis sits at ParameterCm from the origin. */
FDIVEInteractionUpdate MakeLinearUpdateAlongAxis(const FVector &AxisWorld, const float ParameterCm,
                                                 const float LateralOffsetCm = 100.f)
{
	FDIVEInteractionUpdate Update;
	FVector BasisU = FVector::ZeroVector;
	FVector BasisV = FVector::ZeroVector;
	DIVE::BuildAxisPlaneBasis(AxisWorld, BasisU, BasisV);

	const FVector Axis = AxisWorld.GetSafeNormal();
	const FVector PointOnAxis = Axis * ParameterCm;
	const FVector RayStart = PointOnAxis + BasisU * LateralOffsetCm;
	Update.ViewLocation = RayStart;
	Update.PickRayDir = -BasisU;
	Update.DeltaTime = 0.016f;
	return Update;
}

FDIVEInteractionUpdate MakeXAxisLinearUpdate(const float ParameterCm)
{
	return MakeLinearUpdateAlongAxis(FVector::ForwardVector, ParameterCm);
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEContextMenuDefaultBindingsSmokeTest, "DIVE.ContextMenu.DefaultBindings",
                                 SmokeUnitTestFlags)

bool FDIVEContextMenuDefaultBindingsSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	// Native CDO must stay empty: seeding named NewObject actions on it makes device BPs
	// save-illegal (private Default__DIVEInspectableComponent:DefaultDeleteMeshAction refs).
	const UDIVEInspectableComponent *InspectableCdo =
	    UDIVEInspectableComponent::StaticClass()->GetDefaultObject<UDIVEInspectableComponent>();
	TestNotNull(TEXT("Inspectable CDO available"), InspectableCdo);
	if (!InspectableCdo)
	{
		return false;
	}
	TestTrue(TEXT("Native Inspectable CDO has no Bindings"), InspectableCdo->Bindings.IsEmpty());
	TestFalse(TEXT("CDO has no hover overlay authored"), InspectableCdo->HasPickHoverOverlay());
	UDIVEInspectableComponent *MutableCdo = const_cast<UDIVEInspectableComponent *>(InspectableCdo);
	TestNull(TEXT("CDO has no DefaultFocusAction inner"),
	         FindObject<UDIVEFocusAction>(MutableCdo, DIVE::kSeededFocusAction));
	TestNull(TEXT("CDO has no DefaultIsolateAction inner"),
	         FindObject<UDIVEIsolateAction>(MutableCdo, DIVE::kSeededIsolateAction));
	TestNull(TEXT("CDO has no DefaultSimulatePhysicsAction inner"),
	         FindObject<UObject>(MutableCdo, TEXT("DefaultSimulatePhysicsAction")));
	TestNull(TEXT("CDO has no DefaultDeleteMeshAction inner"),
	         FindObject<UObject>(MutableCdo, TEXT("DefaultDeleteMeshAction")));

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped instance default-binding asserts."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Host = SpawnSmokeHost(World);
	TestNotNull(TEXT("Spawned default-bindings host"), Host);
	if (!Host)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable =
	    NewObject<UDIVEInspectableComponent>(Host, UDIVEInspectableComponent::StaticClass(), TEXT("DIVEInspectable"));
	TestNotNull(TEXT("Inspectable instance"), Inspectable);
	if (!Inspectable)
	{
		Host->Destroy();
		return false;
	}

	Host->AddInstanceComponent(Inspectable);

	TestTrue(TEXT("New Inspectable seeds Bindings"), Inspectable->Bindings.Num() == 1);

	bool bSeededFocusOwned = false;
	bool bSeededInnersPublic = true;
	int32 SeededActionCount = 0;
	for (const FDIVEActionBinding &Binding : Inspectable->Bindings)
	{
		for (UDIVEDeviceAction *Action : Binding.Actions)
		{
			if (!Action)
			{
				continue;
			}

			++SeededActionCount;
			bSeededInnersPublic &= Action->HasAnyFlags(RF_Public);
			if (Action->IsA<UDIVEFocusAction>())
			{
				bSeededFocusOwned = Action->GetOuter() == Inspectable;
			}
		}
	}
	TestTrue(TEXT("Seeded Focus is owned by the Inspectable"), bSeededFocusOwned);
	TestTrue(TEXT("Seeded actions are RF_Public"), bSeededInnersPublic);
	TestTrue(TEXT("New Inspectable seeds only production Focus/Isolate actions"), SeededActionCount == 2);

	TArray<const FDIVEActionBinding *> GatheredBindings;
	Inspectable->GatherAuthoredBindings(GatheredBindings);

	bool bFoundFocus = false;
	bool bAnyPrimitiveBinding = false;
	bool bFoundAdmin = false;
	bool bFoundSimulate = false;
	bool bFoundDelete = false;
	const FDIVEActionBinding *StandardBinding = nullptr;
	for (const FDIVEActionBinding *Binding : GatheredBindings)
	{
		if (!Binding)
		{
			continue;
		}
		if (Binding->Targets.MatchMode == EDIVETargetMatchMode::AnyPrimitive)
		{
			bAnyPrimitiveBinding = true;
		}
		if (Binding->BindingId == DIVE::kBindingBuiltInStandard)
		{
			StandardBinding = Binding;
		}
		if (Binding->BindingId == DIVE::kBindingBuiltInAdmin)
		{
			bFoundAdmin = true;
		}
		for (UDIVEDeviceAction *Action : Binding->Actions)
		{
			bFoundFocus |= Action && Action->IsA<UDIVEFocusAction>();
			bFoundSimulate |= Action && Action->IsA<UDIVESimulatePhysicsDevAction>();
			bFoundDelete |= Action && Action->IsA<UDIVEDeleteMeshDevAction>();
		}
	}
	TestTrue(TEXT("Built-in Bindings include Focus"), bFoundFocus);
	TestTrue(TEXT("Built-in Bindings use AnyPrimitive"), bAnyPrimitiveBinding);
	TestNotNull(TEXT("Built-in Standard binding present"), StandardBinding);
	TestFalse(TEXT("Production defaults exclude: Built-in Admin binding present"), bFoundAdmin);
	TestFalse(TEXT("Production defaults exclude: Built-in Admin includes Simulate Physics"), bFoundSimulate);
	TestFalse(TEXT("Production defaults exclude: Built-in Admin includes Delete Mesh"), bFoundDelete);

	FDIVEFocusTarget DummyPick = FDIVEFocusTarget::FromPrimitive(nullptr, NAME_None);
	TestFalse(TEXT("AnyPrimitive does not match invalid primitive pick"),
	          StandardBinding && Inspectable->DoesTargetQueryMatchPick(StandardBinding->Targets, DummyPick));

	TArray<FDIVEMenuSection> Sections;
	Inspectable->GatherAuthoredSections(Sections);
	bool bFoundAdminHeader = false;
	for (const FDIVEMenuSection &Section : Sections)
	{
		if (Section.SectionId == DIVE::kSectionAdmin && !Section.Header.IsEmpty())
		{
			bFoundAdminHeader = true;
		}
	}
	TestFalse(TEXT("Production defaults exclude: Default Admin section has Header"), bFoundAdminHeader);

	UDIVEDeleteMeshDevAction *ForeignDelete = NewObject<UDIVEDeleteMeshDevAction>(
	    GetTransientPackage(), UDIVEDeleteMeshDevAction::StaticClass(), TEXT("ForeignDeleteMesh"));
	TestNotNull(TEXT("Foreign DeleteMesh action"), ForeignDelete);
	if (ForeignDelete)
	{
		FDIVEActionBinding ForeignBinding;
		ForeignBinding.BindingId = TEXT("Test.Foreign");
		ForeignBinding.Actions.Add(ForeignDelete);
		Inspectable->Bindings.Add(ForeignBinding);
	}

	if (Inspectable->IsRegistered())
	{
		Inspectable->UnregisterComponent();
	}
	Inspectable->RegisterComponent();
	Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.

	const FDIVEActionBinding *ForeignSlot = nullptr;
	for (const FDIVEActionBinding &Binding : Inspectable->Bindings)
	{
		if (Binding.BindingId == TEXT("Test.Foreign"))
		{
			ForeignSlot = &Binding;
			break;
		}
	}
	TestNotNull(TEXT("Inspectable Bindings has the foreign slot"), ForeignSlot);
	if (ForeignSlot && ForeignSlot->Actions.Num() == 1)
	{
		UDIVEDeviceAction *InstancedDelete = ForeignSlot->Actions[0];
		TestNotNull(TEXT("Instanced DeleteMesh after register"), InstancedDelete);
		TestEqual(TEXT("Foreign private action is instanced onto the Inspectable"),
		          InstancedDelete ? InstancedDelete->GetOuter() : nullptr, static_cast<UObject *>(Inspectable));
		TestTrue(TEXT("Instanced DeleteMesh is not the original foreign object"), InstancedDelete != ForeignDelete);
	}

	GatheredBindings.Reset();
	Inspectable->GatherAuthoredBindings(GatheredBindings);
	bool bFocusAfterCustomBinding = false;
	for (const FDIVEActionBinding *Binding : GatheredBindings)
	{
		if (!Binding)
		{
			continue;
		}
		for (UDIVEDeviceAction *Action : Binding->Actions)
		{
			if (Action && Action->IsA<UDIVEFocusAction>())
			{
				bFocusAfterCustomBinding = true;
			}
		}
	}
	TestTrue(TEXT("Built-in Focus remains after a custom Binding"), bFocusAfterCustomBinding);

	Host->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEExplicitPhysicalProvider, "DIVE.PawnPhysicalDrive.ExplicitProviderOnly",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext |
                                     EAutomationTestFlags::EngineFilter)
bool FDIVEExplicitPhysicalProvider::RunTest(const FString &)
{
	UWorld *World = nullptr;
	if (GEngine)
		for (const auto &Context : GEngine->GetWorldContexts())
			if (Context.World())
			{
				World = Context.World();
				break;
			}
	if (!TestNotNull(TEXT("Engine world exists"), World))
		return false;
	auto *Pawn = World->SpawnActor<ADIVETestPhysicalDrivePawn>();
	if (!TestNotNull(TEXT("Feature root pawn"), Pawn))
		return false;
	auto *Unexpected = NewObject<UDIVETestPawnPhysicalDriveComponent>(Pawn);
	Pawn->AddInstanceComponent(Unexpected);
	Unexpected->RegisterComponent();
	auto *Player = NewObject<UDIVEPlayerComponent>(Pawn);
	Pawn->AddInstanceComponent(Player);
	Player->RegisterComponent();
	const auto Result = Player->BeginPhysicalDrive(FDIVEPawnPhysicalDriveContext());
	TestEqual(TEXT("Unconfigured root returns typed MissingBackend"), Result.Reason, EDIVEActionReason::MissingBackend);
	TestFalse(TEXT("Refusal creates no drive handle"), Result.Handle.IsSet());
	TestEqual(TEXT("Arbitrary pawn interface is never queried"), Unexpected->PrepareCalls, 0);
	TestEqual(TEXT("Arbitrary pawn interface is never started"), Unexpected->BeginCalls, 0);
	Pawn->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEPlayerComponentValidationSmokeTest, "DIVE.Player.IsDataValid", SmokeUnitTestFlags)

bool FDIVEPlayerComponentValidationSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

#if !WITH_EDITOR
	AddInfo(TEXT("IsDataValid is editor-only — skipped."));
	return true;
#else
	UDIVEPlayerComponent *PlayerCDO = UDIVEPlayerComponent::StaticClass()->GetDefaultObject<UDIVEPlayerComponent>();
	TestNotNull(TEXT("Player CDO available"), PlayerCDO);
	if (PlayerCDO)
	{
		FDataValidationContext CdoContext;
		TestEqual(TEXT("Player CDO IsDataValid (no owner)"), PlayerCDO->IsDataValid(CdoContext),
		          EDataValidationResult::Valid);
	}

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped non-Pawn IsDataValid assert."));
		return true;
	}

	AActor *Marker = NewObject<AActor>(GetTransientPackage());
	TestNotNull(TEXT("Non-pawn owner actor"), Marker);
	if (Marker)
	{
		UDIVEPlayerComponent *PlayerOnActor = NewObject<UDIVEPlayerComponent>(Marker);
		TestNotNull(TEXT("Player on non-pawn"), PlayerOnActor);
		if (PlayerOnActor)
		{
			FDataValidationContext ActorContext;
			TestEqual(TEXT("Player IsDataValid invalid on non-Pawn owner"), PlayerOnActor->IsDataValid(ActorContext),
			          EDataValidationResult::Invalid);
		}
	}

	return true;
#endif
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEActionsBindingResolveSmokeTest, "DIVE.Actions.BindingResolve", SmokeUnitTestFlags)

bool FDIVEActionsBindingResolveSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	FDIVEActionBinding Binding;
	Binding.BindingId = TEXT("Bolts");
	Binding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	Binding.Targets.MatchValues = {TEXT("DIVE.Bolt")};
	Binding.SectionId = DIVE::kSectionStandard;
	Binding.PrimaryActionIndex = 0;

	TestEqual(TEXT("PrimaryAction null when Actions empty"), Binding.GetPrimaryAction(),
	          static_cast<UDIVEDeviceAction *>(nullptr));

	UDIVEFocusAction *Focus = NewObject<UDIVEFocusAction>();
	Binding.Actions.Add(Focus);
	TestEqual(TEXT("PrimaryAction resolves index 0"), Binding.GetPrimaryAction(),
	          static_cast<UDIVEDeviceAction *>(Focus));
	TestFalse(TEXT("Focus CanExecute is false without a valid primitive pick"),
	          Focus->CanExecute(FDIVEActionContext()));

	Binding.PrimaryActionIndex = 5;
	TestNull(TEXT("PrimaryAction null for invalid index"), Binding.GetPrimaryAction());

	{
		UDIVERotaryDriveAction *SoleRotary = NewObject<UDIVERotaryDriveAction>();
		TestNotNull(TEXT("Sole rotary for implicit primary"), SoleRotary);
		if (SoleRotary)
		{
			FDIVEActionBinding ImplicitRotary;
			ImplicitRotary.Actions.Add(SoleRotary);
			TestEqual(TEXT("Sole continuous action is implicit LMB primary"), ImplicitRotary.GetPrimaryAction(),
			          static_cast<UDIVEDeviceAction *>(SoleRotary));
		}

		UDIVEMomentaryPressAction *SolePress = NewObject<UDIVEMomentaryPressAction>();
		TestNotNull(TEXT("Sole momentary press for implicit primary"), SolePress);
		if (SolePress)
		{
			FDIVEActionBinding ImplicitPress;
			ImplicitPress.Actions.Add(SolePress);
			TestEqual(TEXT("Sole Momentary Press is implicit LMB primary"), ImplicitPress.GetPrimaryAction(),
			          static_cast<UDIVEDeviceAction *>(SolePress));
		}

		FDIVEActionBinding SoleFocus;
		SoleFocus.Actions.Add(Focus);
		TestNull(TEXT("Sole instant action is not implicit LMB primary"), SoleFocus.GetPrimaryAction());
	}

	// CDO, not NewObject — instance UActorComponent asserts in PostInitProperties until
	// EngineElements registers Typed Element type "Components" (see DefaultBindings smoke).
	const UDIVEInspectableComponent *Inspectable =
	    UDIVEInspectableComponent::StaticClass()->GetDefaultObject<UDIVEInspectableComponent>();
	TestNotNull(TEXT("Inspectable CDO for MakeActionContext"), Inspectable);
	if (Inspectable)
	{
		const FDIVEFocusTarget Pick = FDIVEFocusTarget::FromPrimitive(nullptr, NAME_None);
		const FDIVEActionContext Context = Inspectable->MakeActionContext(Pick, NAME_None, FVector2D::ZeroVector,
		                                                                  FHitResult(), FName(TEXT("CoverBolts")));
		TestEqual(TEXT("MakeActionContext copies BindingId"), Context.BindingId, FName(TEXT("CoverBolts")));
		const FDIVEActionContext EmptyBindingContext = Inspectable->MakeActionContext(Pick, NAME_None);
		TestTrue(TEXT("MakeActionContext BindingId defaults to None"), EmptyBindingContext.BindingId.IsNone());
	}

	UDIVEContinuousDeviceAction *Continuous = NewObject<UDIVEMomentaryPressAction>();
	TestNotNull(TEXT("Continuous action instance"), Continuous);
	if (Continuous)
	{
		TestFalse(TEXT("Continuous inactive by default"), Continuous->IsInteractionActive());
		FDIVEActionContext ContinuousContext;
		ContinuousContext.BindingId = TEXT("SmokeContinuous");
		Continuous->MarkInteractionActive(ContinuousContext);
		TestTrue(TEXT("MarkInteractionActive sets flag"), Continuous->IsInteractionActive());
		Continuous->NotifyValueChanged(1.5f);
		Continuous->NotifyValueChanged(-0.25f);
		Continuous->NotifyInteractionCompleted();
		TestFalse(TEXT("NotifyInteractionCompleted clears flag"), Continuous->IsInteractionActive());
	}

	UDIVENotifyAction *Notify = NewObject<UDIVENotifyAction>();
	TestNotNull(TEXT("Notify action instance"), Notify);
	if (Notify)
	{
		const FDIVEActionContext EmptyContext;
		TestTrue(TEXT("Notify CanExecute is true without a pick"), Notify->CanExecute(EmptyContext));
		TestTrue(TEXT("Notify Execute succeeds with no extra logic"), DIVEGeometryTests::Execute(Notify, EmptyContext));
	}

	// LMB primary: specificity beats authored order among unequal modes.
	{
		UDIVENotifyAction *NamePrimary = NewObject<UDIVENotifyAction>();
		UDIVEFocusAction *AnyPrimary = NewObject<UDIVEFocusAction>();
		TestNotNull(TEXT("Name primary action"), NamePrimary);
		TestNotNull(TEXT("Any primary action"), AnyPrimary);
		if (NamePrimary && AnyPrimary)
		{
			FDIVEActionBinding AnyBinding;
			AnyBinding.BindingId = TEXT("BuiltIn.Standard");
			AnyBinding.Targets.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
			AnyBinding.Actions.Add(AnyPrimary);
			AnyBinding.PrimaryActionIndex = 0;

			FDIVEActionBinding NameBinding;
			NameBinding.BindingId = TEXT("Switches");
			NameBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
			NameBinding.Targets.MatchValues = {TEXT("Switch1")};
			NameBinding.Actions.Add(NamePrimary);
			NameBinding.PrimaryActionIndex = 0;

			TArray<const FDIVEActionBinding *> Matched;
			Matched.Add(&AnyBinding);
			Matched.Add(&NameBinding);

			const FDIVEActionBinding *Winner = SelectPrimaryBinding(Matched);
			TestTrue(TEXT("ComponentName primary beats AnyPrimitive"), Winner == &NameBinding);
			TestEqual(TEXT("Specificity Name > Any"), GetTargetMatchSpecificity(EDIVETargetMatchMode::ComponentName),
			          3);
			TestEqual(TEXT("Specificity Any is 0"), GetTargetMatchSpecificity(EDIVETargetMatchMode::AnyPrimitive), 0);
		}
	}

	// Equal specificity: first in Matched (authored order) wins.
	{
		UDIVENotifyAction *FirstAction = NewObject<UDIVENotifyAction>();
		UDIVENotifyAction *SecondAction = NewObject<UDIVENotifyAction>();
		TestNotNull(TEXT("Equal-spec first action"), FirstAction);
		TestNotNull(TEXT("Equal-spec second action"), SecondAction);
		if (FirstAction && SecondAction)
		{
			FDIVEActionBinding First;
			First.BindingId = TEXT("SwitchA");
			First.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
			First.Actions.Add(FirstAction);
			First.PrimaryActionIndex = 0;

			FDIVEActionBinding Second;
			Second.BindingId = TEXT("SwitchB");
			Second.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
			Second.Actions.Add(SecondAction);
			Second.PrimaryActionIndex = 0;

			TArray<const FDIVEActionBinding *> Matched;
			Matched.Add(&First);
			Matched.Add(&Second);

			const FDIVEActionBinding *Winner = SelectPrimaryBinding(Matched);
			TestTrue(TEXT("Equal Name specificity keeps authored order"), Winner == &First);
		}
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEActionsPrimaryCanExecuteFallbackSmokeTest,
                                 "DIVE.Actions.PrimaryCanExecuteFallback", SmokeUnitTestFlags)

bool FDIVEActionsPrimaryCanExecuteFallbackSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped primary CanExecute fallback."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Host = SpawnSmokeHost(World);
	TestNotNull(TEXT("Host for primary fallback"), Host);
	if (!Host)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable =
	    NewObject<UDIVEInspectableComponent>(Host, UDIVEInspectableComponent::StaticClass(), TEXT("DIVEInspectable"));
	TestNotNull(TEXT("Inspectable for primary fallback"), Inspectable);
	if (!Inspectable)
	{
		Host->Destroy();
		return false;
	}

	Host->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}

	USphereComponent *Switch = MakeSphereOnHost(Host, TEXT("Switch1"), 12.f);
	TestNotNull(TEXT("Switch primitive"), Switch);
	if (!Switch)
	{
		Host->Destroy();
		return false;
	}

	Switch->ComponentTags.Add(TEXT("DIVE.Switch"));

	// More specific Name match: blocked action → CanExecute false.
	UDIVETestBlockedAction *Blocked = NewObject<UDIVETestBlockedAction>(Inspectable, TEXT("BlockedPrimary"));
	UDIVEMomentaryPressAction *TagPress = NewObject<UDIVEMomentaryPressAction>(Inspectable, TEXT("TagPress"));
	TestNotNull(TEXT("Blocked primary"), Blocked);
	TestNotNull(TEXT("Tag Press"), TagPress);
	if (!Blocked || !TagPress)
	{
		Host->Destroy();
		return false;
	}

	FDIVEActionBinding NameBinding;
	NameBinding.BindingId = TEXT("NameBlocked");
	NameBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
	NameBinding.Targets.MatchValues = {TEXT("Switch1")};
	NameBinding.SectionId = DIVE::kSectionStandard;
	NameBinding.PrimaryActionIndex = 0;
	NameBinding.Actions.Add(Blocked);

	FDIVEActionBinding TagBinding;
	TagBinding.BindingId = TEXT("TagPress");
	TagBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	TagBinding.Targets.MatchValues = {TEXT("DIVE.Switch")};
	TagBinding.SectionId = DIVE::kSectionStandard;
	TagBinding.Actions.Add(TagPress);

	UDIVENotifyAction *SoleInstant = NewObject<UDIVENotifyAction>(Inspectable, TEXT("SoleInstant"));
	FDIVEActionBinding SoleInstantBinding;
	SoleInstantBinding.BindingId = TEXT("SoleInstant");
	SoleInstantBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	SoleInstantBinding.Targets.MatchValues = {TEXT("DIVE.Switch")};
	SoleInstantBinding.SectionId = DIVE::kSectionStandard;
	SoleInstantBinding.Actions.Add(SoleInstant);

	Inspectable->Bindings.Add(NameBinding);
	Inspectable->Bindings.Add(TagBinding);
	Inspectable->Bindings.Add(SoleInstantBinding);

	const FDIVEFocusTarget Pick = FDIVEFocusTarget::FromPrimitive(Switch, NAME_None);
	UDIVEDeviceAction *Resolved = nullptr;
	FName TargetKey = NAME_None;
	FName BindingId = NAME_None;
	TestTrue(TEXT("Primary resolve succeeds when the more specific binding cannot execute"),
	         Inspectable->TryResolvePrimaryAction(Pick, Resolved, TargetKey, BindingId));
	TestTrue(TEXT("LMB falls back to Tag Press"), Resolved == TagPress);
	TestEqual(TEXT("Fallback BindingId is TagPress"), BindingId, FName(TEXT("TagPress")));

#if WITH_EDITOR
	FDataValidationContext Authoring;
	Inspectable->AppendDeviceAuthoringValidation(Authoring);
	bool bWarnedSoleInstant = false;
	for (const FDataValidationContext::FIssue &Issue : Authoring.GetIssues())
	{
		if (Issue.Message.ToString().Contains(TEXT("single instant action")))
		{
			bWarnedSoleInstant = true;
			break;
		}
	}
	TestTrue(TEXT("Scan warns that a sole Instant is not implicit LMB"), bWarnedSoleInstant);
#endif

	Host->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEActionsCatalogInstancesSmokeTest, "DIVE.Actions.CatalogInstances",
                                 SmokeUnitTestFlags)

bool FDIVEActionsCatalogInstancesSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped catalog instance copies."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *HostA = SpawnSmokeHost(World);
	ADIVETestPhysicalDrivePawn *HostB = SpawnSmokeHost(World);
	TestNotNull(TEXT("Host A"), HostA);
	TestNotNull(TEXT("Host B"), HostB);
	if (!HostA || !HostB)
	{
		if (HostA)
		{
			HostA->Destroy();
		}
		if (HostB)
		{
			HostB->Destroy();
		}
		return false;
	}

	UDIVEActionCatalogAsset *Catalog = NewObject<UDIVEActionCatalogAsset>(
	    GetTransientPackage(), UDIVEActionCatalogAsset::StaticClass(), TEXT("DIVECatalogTemplate"));
	UDIVERotaryDriveAction *TemplateRotary = NewObject<UDIVERotaryDriveAction>(Catalog, TEXT("CatalogRotary"));
	TestNotNull(TEXT("Catalog asset"), Catalog);
	TestNotNull(TEXT("Catalog rotary template"), TemplateRotary);
	if (!Catalog || !TemplateRotary)
	{
		HostA->Destroy();
		HostB->Destroy();
		return false;
	}

	TemplateRotary->bLimitAngle = false;
	FDIVEActionBinding CatalogBinding;
	CatalogBinding.BindingId = TEXT("CatalogRotary");
	CatalogBinding.Targets.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
	CatalogBinding.SectionId = DIVE::kSectionStandard;
	CatalogBinding.Actions.Add(TemplateRotary);
	Catalog->Bindings.Add(CatalogBinding);

	auto MakeInspectable = [](ADIVETestPhysicalDrivePawn *Host, UDIVEActionCatalogAsset *CatalogAsset,
	                          const TCHAR *Name) -> UDIVEInspectableComponent * {
		UDIVEInspectableComponent *Inspectable =
		    NewObject<UDIVEInspectableComponent>(Host, UDIVEInspectableComponent::StaticClass(), Name);
		if (!Inspectable)
		{
			return nullptr;
		}
		Inspectable->ActionCatalog = CatalogAsset;
		Host->AddInstanceComponent(Inspectable);
		if (!Inspectable->IsRegistered())
		{
			Inspectable->RegisterComponent();
			Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
		}
		return Inspectable;
	};

	UDIVEInspectableComponent *InspectableA = MakeInspectable(HostA, Catalog, TEXT("DIVEInspectableA"));
	UDIVEInspectableComponent *InspectableB = MakeInspectable(HostB, Catalog, TEXT("DIVEInspectableB"));
	TestNotNull(TEXT("Inspectable A"), InspectableA);
	TestNotNull(TEXT("Inspectable B"), InspectableB);
	if (!InspectableA || !InspectableB)
	{
		HostA->Destroy();
		HostB->Destroy();
		return false;
	}

	USphereComponent *SphereA = MakeSphereOnHost(HostA, TEXT("KnobA"), 8.f);
	USphereComponent *SphereB = MakeSphereOnHost(HostB, TEXT("KnobB"), 8.f);
	TestNotNull(TEXT("Sphere A"), SphereA);
	TestNotNull(TEXT("Sphere B"), SphereB);
	if (!SphereA || !SphereB)
	{
		HostA->Destroy();
		HostB->Destroy();
		return false;
	}

	UDIVEDeviceAction *CopyA =
	    InspectableA->FindActionInstance(UDIVERotaryDriveAction::StaticClass(), TEXT("CatalogRotary"));
	UDIVEDeviceAction *CopyB =
	    InspectableB->FindActionInstance(UDIVERotaryDriveAction::StaticClass(), TEXT("CatalogRotary"));
	TestNotNull(TEXT("Inspectable A has a catalog copy"), CopyA);
	TestNotNull(TEXT("Inspectable B has a catalog copy"), CopyB);
	TestTrue(TEXT("Copy A is not the catalog template"), CopyA != TemplateRotary);
	TestTrue(TEXT("Copy B is not the catalog template"), CopyB != TemplateRotary);
	TestTrue(TEXT("Copy A is owned by Inspectable A"), CopyA && CopyA->GetOuter() == InspectableA);
	TestTrue(TEXT("Copy B is owned by Inspectable B"), CopyB && CopyB->GetOuter() == InspectableB);
	TestTrue(TEXT("Two Inspectables do not share one action instance"), CopyA != CopyB);
	TestFalse(TEXT("Catalog copy is not RF_Public"), CopyA && CopyA->HasAnyFlags(RF_Public));

	const FDIVEFocusTarget PickA = FDIVEFocusTarget::FromPrimitive(SphereA, NAME_None);
	const FDIVEFocusTarget PickB = FDIVEFocusTarget::FromPrimitive(SphereB, NAME_None);
	const FDIVEActionContext ContextA =
	    InspectableA->MakeActionContext(PickA, NAME_None, FVector2D::ZeroVector, FHitResult(), TEXT("CatalogRotary"),
	                                    true, FVector(0.f, 0.f, 200.f), FRotator(-90.f, 0.f, 0.f));
	const FDIVEActionContext ContextB =
	    InspectableB->MakeActionContext(PickB, NAME_None, FVector2D::ZeroVector, FHitResult(), TEXT("CatalogRotary"),
	                                    true, FVector(0.f, 0.f, 200.f), FRotator(-90.f, 0.f, 0.f));

	TestTrue(TEXT("Catalog copy A Begin"), InspectableA->ExecuteAction(CopyA, ContextA));
	TestTrue(TEXT("Catalog copy B Begin while A is live"), InspectableB->ExecuteAction(CopyB, ContextB));
	TestTrue(TEXT("Inspectable A slot is active"), InspectableA->HasActiveInteraction());
	TestTrue(TEXT("Inspectable B slot is active"), InspectableB->HasActiveInteraction());
	TestFalse(TEXT("Catalog template itself is not the live interaction"), TemplateRotary->IsInteractionActive());

	InspectableA->EndActiveInteraction(false);
	InspectableB->EndActiveInteraction(false);

#if WITH_EDITOR
	UDIVETestActionValueSink *ExecSink = NewObject<UDIVETestActionValueSink>(GetTransientPackage());
	TestNotNull(TEXT("Executed sink"), ExecSink);
	if (ExecSink)
	{
		TemplateRotary->OnExecuted.AddDynamic(ExecSink, &UDIVETestActionValueSink::HandleExecuted);
		FDataValidationContext Authoring;
		InspectableA->AppendDeviceAuthoringValidation(Authoring);
		bool bWarnedTemplateDelegate = false;
		for (const FDataValidationContext::FIssue &Issue : Authoring.GetIssues())
		{
			if (Issue.Message.ToString().Contains(TEXT("OnExecuted or OnValueChanged")))
			{
				bWarnedTemplateDelegate = true;
				break;
			}
		}
		TestTrue(TEXT("Scan warns when the catalog template has OnExecuted bound"), bWarnedTemplateDelegate);
		TemplateRotary->OnExecuted.RemoveDynamic(ExecSink, &UDIVETestActionValueSink::HandleExecuted);
	}
#endif

	HostA->Destroy();
	HostB->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVECollectPrimitivesMatchingQuerySmokeTest, "DIVE.Actions.CollectMatchingPrimitives",
                                 SmokeUnitTestFlags)

bool FDIVECollectPrimitivesMatchingQuerySmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	const UDIVEInspectableComponent *InspectableCDO =
	    UDIVEInspectableComponent::StaticClass()->GetDefaultObject<UDIVEInspectableComponent>();
	TestNotNull(TEXT("Inspectable CDO available"), InspectableCDO);
	if (!InspectableCDO)
	{
		return false;
	}

	FDIVETargetQuery TagQuery;
	TagQuery.MatchMode = EDIVETargetMatchMode::ComponentTag;
	TagQuery.MatchValues = {TEXT("DIVE.Bolt")};

	TArray<UPrimitiveComponent *> Matches;
	InspectableCDO->CollectPrimitivesMatchingQuery(TagQuery, Matches);
	TestEqual(TEXT("CDO Collect (no owner) is empty for Tag"), Matches.Num(), 0);

	FDIVETargetQuery AnyQuery;
	AnyQuery.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
	InspectableCDO->CollectPrimitivesMatchingQuery(AnyQuery, Matches);
	TestEqual(TEXT("CDO Collect (no owner) is empty for AnyPrimitive"), Matches.Num(), 0);

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped owned CollectPrimitivesMatchingQuery assert."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Host = SpawnSmokeHost(World);
	TestNotNull(TEXT("Spawned collect-query host"), Host);
	if (!Host)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable =
	    NewObject<UDIVEInspectableComponent>(Host, UDIVEInspectableComponent::StaticClass(), TEXT("DIVEInspectable"));
	USphereComponent *Sphere = MakeSphereOnHost(Host, TEXT("BoltSphere"), 12.f);
	if (!Inspectable || !Sphere)
	{
		Host->Destroy();
		return false;
	}

	Host->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}
	Sphere->ComponentTags.Add(TEXT("DIVE.Bolt"));

	Inspectable->CollectPrimitivesMatchingQuery(TagQuery, Matches);
	TestTrue(TEXT("Owned Collect finds tagged sphere"), Matches.Contains(Sphere));

	Inspectable->CollectPrimitivesMatchingQuery(AnyQuery, Matches);
	TestTrue(TEXT("Owned Collect AnyPrimitive includes sphere"), Matches.Contains(Sphere));

	Host->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEComponentNameMatchSmokeTest, "DIVE.Actions.ComponentNameMatch",
                                 SmokeUnitTestFlags)

bool FDIVEComponentNameMatchSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	const UDIVEInspectableComponent *Inspectable =
	    UDIVEInspectableComponent::StaticClass()->GetDefaultObject<UDIVEInspectableComponent>();
	TestNotNull(TEXT("Inspectable CDO available"), Inspectable);
	if (!Inspectable)
	{
		return false;
	}

	TestEqual(TEXT("Normalize strips _GEN_VARIABLE"), DIVE::NormalizeComponentToken(TEXT("Switch_GEN_VARIABLE")),
	          FString(TEXT("Switch")));
	TestEqual(TEXT("Normalize strips numeric suffix"), DIVE::NormalizeComponentToken(TEXT("Switch_12")),
	          FString(TEXT("Switch")));

	const UStaticMeshComponent *MeshCDO = UStaticMeshComponent::StaticClass()->GetDefaultObject<UStaticMeshComponent>();
	TestNotNull(TEXT("StaticMesh CDO available"), MeshCDO);
	if (!MeshCDO)
	{
		return false;
	}

	const FDIVEFocusTarget Pick =
	    FDIVEFocusTarget::FromPrimitive(const_cast<UStaticMeshComponent *>(MeshCDO), NAME_None);

	FDIVETargetQuery ExactName;
	ExactName.MatchMode = EDIVETargetMatchMode::ComponentName;
	ExactName.MatchValues = {MeshCDO->GetFName()};
	TestTrue(TEXT("ComponentName matches exact FName"), Inspectable->DoesTargetQueryMatchPick(ExactName, Pick));

	FDIVETargetQuery FocusIdQuery;
	FocusIdQuery.MatchMode = EDIVETargetMatchMode::ComponentName;
	FocusIdQuery.MatchValues = {TEXT("StartFocusPart")};
	TestFalse(TEXT("ComponentName does not treat FocusId/PartId as a name match"),
	          Inspectable->DoesTargetQueryMatchPick(FocusIdQuery, Pick));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEActionWorldContextSmokeTest, "DIVE.Actions.ExecutionWorld", SmokeUnitTestFlags)

bool FDIVEActionWorldContextSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	// Mimic a catalog template: Outer is a package, not a world-bound object.
	UDIVEFocusAction *Action = NewObject<UDIVEFocusAction>(GetTransientPackage());
	TestNotNull(TEXT("Action instance"), Action);
	if (!Action)
	{
		return false;
	}

	TestNull(TEXT("Package-outered action has no world by default"), Action->GetWorld());

	// Do NOT CreateWorld/DestroyWorld here — Inactive CreateWorld crashes in Editor smoke
	// without a full world init path. Prefer an already-live Engine world when available.
	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (World)
	{
		{
			FDIVEActionWorldScope Outer(Action, World);
			TestEqual(TEXT("ExecutionWorld injected via scope"), Action->GetWorld(), World);
			{
				FDIVEActionWorldScope Inner(Action, World);
				TestEqual(TEXT("Nested WorldScope keeps injected world"), Action->GetWorld(), World);
			}
			TestEqual(TEXT("Nested WorldScope restores outer world"), Action->GetWorld(), World);
		}
		TestNull(TEXT("ExecutionWorld cleared after scope"), Action->GetWorld());
	}
	else
	{
		// Still verify RAII clear path without a live world pointer.
		{
			FDIVEActionWorldScope Scope(Action, nullptr);
			TestNull(TEXT("Scope with null world keeps GetWorld null"), Action->GetWorld());
		}
		TestNull(TEXT("ExecutionWorld still null after null scope"), Action->GetWorld());
		AddInfo(TEXT("No live Engine world — skipped non-null ExecutionWorld injection assert."));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEActionsHeadlessExecuteSmokeTest, "DIVE.Actions.HeadlessExecute",
                                 SmokeUnitTestFlags)

bool FDIVEActionsHeadlessExecuteSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped headless execute."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Device = SpawnSmokeHost(World);
	TestNotNull(TEXT("Headless host"), Device);
	if (!Device)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable =
	    NewObject<UDIVEInspectableComponent>(Device, UDIVEInspectableComponent::StaticClass(), TEXT("DIVEInspectable"));
	TestNotNull(TEXT("Inspectable"), Inspectable);
	if (!Inspectable)
	{
		Device->Destroy();
		return false;
	}

	Device->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}

	USphereComponent *HitSphere = MakeSphereOnHost(Device, TEXT("HitPrim"), 12.f);
	TestNotNull(TEXT("Hit sphere"), HitSphere);
	if (!HitSphere)
	{
		Device->Destroy();
		return false;
	}

	UDIVENotifyAction *Notify = NewObject<UDIVENotifyAction>(Inspectable, TEXT("HeadlessNotify"));
	TestNotNull(TEXT("Notify action"), Notify);
	if (!Notify)
	{
		Device->Destroy();
		return false;
	}

	FDIVEActionBinding Binding;
	Binding.BindingId = TEXT("HeadlessNotifyBinding");
	Binding.Targets.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
	Binding.SectionId = DIVE::kSectionStandard;
	Binding.PrimaryActionIndex = 0;
	Binding.Actions.Add(Notify);
	Inspectable->Bindings.Add(Binding);

	const FDIVEFocusTarget Pick = FDIVEFocusTarget::FromPrimitive(HitSphere, NAME_None);
	const FDIVEActionContext Context =
	    Inspectable->MakeActionContext(Pick, NAME_None, FVector2D(10.f, 10.f), FHitResult(), Binding.BindingId, true,
	                                   FVector(0.f, 0.f, 100.f), FRotator(-90.f, 0.f, 0.f));

	TestEqual(TEXT("View override applied"), Context.ViewLocation.Z, 100.0);
	TestFalse(TEXT("No camera session required"), Inspectable->IsSessionActive());

	TestTrue(TEXT("Headless Notify ExecuteAction"), Inspectable->ExecuteAction(Notify, Context));
	TestFalse(TEXT("Notify leaves no continuous slot"), Inspectable->HasActiveInteraction());

	// Continuous Begin/Update/End without a camera session (kinematic rotary on the hit sphere).
	UDIVERotaryDriveAction *Rotary = NewObject<UDIVERotaryDriveAction>(Inspectable, TEXT("HeadlessRotary"));
	TestNotNull(TEXT("Rotary action"), Rotary);
	if (Rotary)
	{
		Rotary->bLimitAngle = false;
		FDIVEActionBinding RotaryBinding;
		RotaryBinding.BindingId = TEXT("HeadlessRotary");
		RotaryBinding.Targets.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
		RotaryBinding.Actions = {Rotary};
		Inspectable->Bindings.Add(RotaryBinding);
		TestEqual(TEXT("Rebind late rotary definition"), Inspectable->RebindDevice(), EDIVEActionReason::None);
		const FDIVEActionContext RotaryContext =
		    Inspectable->MakeActionContext(Pick, NAME_None, FVector2D::ZeroVector, FHitResult(), NAME_None, true,
		                                   FVector(0.f, 0.f, 200.f), FRotator(-90.f, 0.f, 0.f));

		TestTrue(TEXT("Headless Rotary Begin"), Inspectable->ExecuteAction(Rotary, RotaryContext));
		TestTrue(TEXT("Headless continuous active after Begin"), Inspectable->HasActiveInteraction());
		if (Inspectable->HasActiveInteraction())
		{
			FDIVEInteractionUpdate Update;
			Update.DeltaTime = 0.016f;
			Update.ScreenDelta = FVector2D(4.f, 0.f);
			Update.ScreenPosition = FVector2D(100.f, 100.f);
			Update.ViewLocation = RotaryContext.ViewLocation;
			Update.ViewRotation = RotaryContext.ViewRotation;
			Update.PickRayDir = RotaryContext.PickRayDir;
			Inspectable->UpdateActiveInteraction(Update);
			Inspectable->EndActiveInteraction(true);
			TestFalse(TEXT("Headless continuous cleared after End"), Inspectable->HasActiveInteraction());
		}
	}

	// Presentation filter: Focus is Session-only.
	UDIVEFocusAction *Focus = NewObject<UDIVEFocusAction>(Inspectable, TEXT("HeadlessFocus"));
	TestNotNull(TEXT("Focus action"), Focus);
	if (Focus)
	{
		TestEqual(TEXT("Focus Presentation is Session"), Focus->Presentation, EDIVEActionPresentation::Session);
		TestTrue(TEXT("Focus matches Session filter"),
		         ActionMatchesPresentationFilter(Focus->Presentation, EDIVEActionPresentation::Session));
		TestFalse(TEXT("Focus hidden from World filter"),
		          ActionMatchesPresentationFilter(Focus->Presentation, EDIVEActionPresentation::World));
	}

	TArray<FDIVEContextMenuEntry> WorldEntries;
	Inspectable->AppendConfiguredContextMenuEntries(Pick, WorldEntries, EDIVEActionPresentation::World);
	bool bWorldHasFocus = false;
	bool bWorldHasNotify = false;
	for (const FDIVEContextMenuEntry &Entry : WorldEntries)
	{
		if (Entry.Action && Entry.Action->IsA<UDIVEFocusAction>())
		{
			bWorldHasFocus = true;
		}
		if (Entry.Action && Entry.Action->IsA<UDIVENotifyAction>())
		{
			bWorldHasNotify = true;
		}
	}
	TestFalse(TEXT("World menu omits Focus"), bWorldHasFocus);
	TestTrue(TEXT("World menu keeps Notify (Both)"), bWorldHasNotify);

	TArray<FDIVEContextMenuEntry> SessionEntries;
	Inspectable->AppendConfiguredContextMenuEntries(Pick, SessionEntries, EDIVEActionPresentation::Session);
	bool bSessionHasFocus = false;
	for (const FDIVEContextMenuEntry &Entry : SessionEntries)
	{
		if (Entry.Action && Entry.Action->IsA<UDIVEFocusAction>())
		{
			bSessionHasFocus = true;
			break;
		}
	}
	TestTrue(TEXT("Session menu includes seeded Focus"), bSessionHasFocus);

	// Focus Execute via headless must not start a camera session.
	if (Focus)
	{
		(void)Inspectable->ExecuteAction(Focus, Context);
		TestFalse(TEXT("Headless Focus Execute does not activate a camera session"), Inspectable->IsSessionActive());
	}

	Device->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEActionsMomentaryPressSmokeTest, "DIVE.Actions.MomentaryPress", SmokeUnitTestFlags)

bool FDIVEActionsMomentaryPressSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	const UClass *PressClass = UDIVEMomentaryPressAction::StaticClass();
	TestNotNull(TEXT("MomentaryPress class"), PressClass);
	if (PressClass)
	{
		TestFalse(TEXT("MomentaryPress is authorable in Catalog (not HideDropdown)"),
		          PressClass->HasAnyClassFlags(CLASS_HideDropDown));
		TestTrue(TEXT("MomentaryPress is a continuous action"),
		         PressClass->IsChildOf(UDIVEContinuousDeviceAction::StaticClass()));
	}

	UDIVEMomentaryPressAction *Press = NewObject<UDIVEMomentaryPressAction>();
	TestNotNull(TEXT("MomentaryPress instance"), Press);
	if (!Press)
	{
		return false;
	}

	const FDIVEActionContext EmptyContext;
	TestTrue(TEXT("MomentaryPress CanExecute without a pick"), Press->CanExecute(EmptyContext));
	TestFalse(TEXT("MomentaryPress Execute is not instant"), DIVEGeometryTests::Execute(Press, EmptyContext));

	UDIVETestActionValueSink *Sink = NewObject<UDIVETestActionValueSink>();
	TestNotNull(TEXT("Value sink"), Sink);
	if (!Sink)
	{
		return false;
	}

	Press->OnValueChanged.AddUniqueDynamic(Sink, &UDIVETestActionValueSink::HandleValue);
	Press->MarkInteractionActive(EmptyContext);
	TestTrue(TEXT("MomentaryPress Begin"), DIVEGeometryTests::Begin(Press, EmptyContext));
	TestTrue(TEXT("Pressed while the slot is live"), Press->IsInteractionActive());
	TestEqual(TEXT("Begin emits pressed (1)"), Sink->Normalized.Num(), 1);
	if (Sink->Normalized.Num() >= 1)
	{
		TestEqual(TEXT("Pressed normalized"), Sink->Normalized[0], 1.f);
	}

	FDIVEInteractionUpdate Drag;
	Drag.ScreenDelta = FVector2D(12.f, -8.f);
	Drag.DeltaTime = 0.016f;
	DIVEGeometryTests::Update(Press, Drag);
	TestEqual(TEXT("Update does not re-emit (edges only)"), Sink->Normalized.Num(), 1);

	DIVEGeometryTests::End(Press, true);
	TestFalse(TEXT("Released after End"), Press->IsInteractionActive());
	TestEqual(TEXT("End emits released (0)"), Sink->Normalized.Num(), 2);
	if (Sink->Normalized.Num() >= 2)
	{
		TestEqual(TEXT("Released normalized"), Sink->Normalized[1], 0.f);
	}

	DIVEGeometryTests::End(Press, false);
	TestEqual(TEXT("Second End does not emit another 0"), Sink->Normalized.Num(), 2);

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped headless MomentaryPress execute."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Device = SpawnSmokeHost(World);
	TestNotNull(TEXT("Headless host"), Device);
	if (!Device)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable =
	    NewObject<UDIVEInspectableComponent>(Device, UDIVEInspectableComponent::StaticClass(), TEXT("DIVEInspectable"));
	if (!Inspectable)
	{
		Device->Destroy();
		return false;
	}

	Device->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}

	USphereComponent *HitSphere = MakeSphereOnHost(Device, TEXT("PressPrim"), 12.f);
	UDIVEMomentaryPressAction *HeadlessPress = NewObject<UDIVEMomentaryPressAction>(Inspectable, TEXT("HeadlessPress"));
	if (!HitSphere || !HeadlessPress)
	{
		Device->Destroy();
		return false;
	}

	FDIVEActionBinding PressBinding;
	PressBinding.BindingId = TEXT("HeadlessPress");
	PressBinding.Targets.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
	PressBinding.Actions = {HeadlessPress};
	Inspectable->Bindings.Add(PressBinding);
	const FDIVEFocusTarget Pick = FDIVEFocusTarget::FromPrimitive(HitSphere, NAME_None);
	const FDIVEActionContext Context =
	    Inspectable->MakeActionContext(Pick, NAME_None, FVector2D(10.f, 10.f), FHitResult(), NAME_None, true,
	                                   FVector(0.f, 0.f, 100.f), FRotator(-90.f, 0.f, 0.f));

	UDIVETestActionValueSink *HeadlessSink = NewObject<UDIVETestActionValueSink>();
	if (!HeadlessSink)
	{
		Device->Destroy();
		return false;
	}

	Inspectable->OnActionValueChanged.AddUniqueDynamic(HeadlessSink, &UDIVETestActionValueSink::HandleValue);

	TestTrue(TEXT("Headless MomentaryPress Begin"), Inspectable->ExecuteAction(HeadlessPress, Context));
	TestTrue(TEXT("Headless press occupies the Inspectable slot"), Inspectable->HasActiveInteraction());
	Inspectable->EndActiveInteraction(false);
	TestFalse(TEXT("Headless press cleared after End"), Inspectable->HasActiveInteraction());
	TestEqual(TEXT("Headless executor emits 1 then 0"), HeadlessSink->Normalized.Num(), 2);
	if (HeadlessSink->Normalized.Num() >= 2)
	{
		TestEqual(TEXT("Headless pressed"), HeadlessSink->Normalized[0], 1.f);
		TestEqual(TEXT("Headless released (cancel still 0)"), HeadlessSink->Normalized[1], 0.f);
	}

	Device->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEInspectableValidationSmokeTest, "DIVE.Inspectable.IsDataValid",
                                 SmokeUnitTestFlags)

bool FDIVEInspectableValidationSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

#if !WITH_EDITOR
	AddInfo(TEXT("IsDataValid / ValidateSections are editor-only — skipped."));
	return true;
#else
	{
		TArray<FDIVEMenuSection> Sections;
		FDIVEMenuSection Standard;
		Standard.SectionId = DIVE::kSectionStandard;
		FDIVEMenuSection Admin;
		Admin.SectionId = DIVE::kSectionAdmin;
		Sections.Add(Standard);
		Sections.Add(Admin);

		FDataValidationContext Context;
		TSet<FName> Known;
		TestTrue(TEXT("Authored Standard+Admin sections are valid"),
		         DIVEActionBindingValidation::ValidateSections(Sections, Known, Context));
		TestTrue(TEXT("Known ids include Standard"), Known.Contains(DIVE::kSectionStandard));
		TestTrue(TEXT("Known ids include Admin"), Known.Contains(DIVE::kSectionAdmin));
	}

	{
		TArray<FDIVEMenuSection> DuplicateSections;
		FDIVEMenuSection First;
		First.SectionId = TEXT("Panel");
		FDIVEMenuSection Second;
		Second.SectionId = TEXT("Panel");
		DuplicateSections.Add(First);
		DuplicateSections.Add(Second);

		FDataValidationContext Context;
		TSet<FName> Known;
		TestFalse(TEXT("Duplicate SectionId fails ValidateSections"),
		          DIVEActionBindingValidation::ValidateSections(DuplicateSections, Known, Context));
	}

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped Inspectable IsDataValid on owned component."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Host = SpawnSmokeHost(World);
	TestNotNull(TEXT("Spawned inspectable-validation host"), Host);
	if (!Host)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable =
	    NewObject<UDIVEInspectableComponent>(Host, UDIVEInspectableComponent::StaticClass(), TEXT("DIVEInspectable"));
	TestNotNull(TEXT("Inspectable on validation host"), Inspectable);
	if (!Inspectable)
	{
		Host->Destroy();
		return false;
	}

	Host->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}

	FDataValidationContext OwnerContext;
	TestEqual(TEXT("Default Inspectable IsDataValid on live owner"), Inspectable->IsDataValid(OwnerContext),
	          EDataValidationResult::Valid);

	auto HasBuiltInAdmin = [](UDIVEInspectableComponent *Component) -> bool {
		TArray<const FDIVEActionBinding *> Gathered;
		Component->GatherAuthoredBindings(Gathered);
		for (const FDIVEActionBinding *Binding : Gathered)
		{
			if (Binding && Binding->BindingId == DIVE::kBindingBuiltInAdmin)
			{
				return true;
			}
		}
		return false;
	};

	TestFalse(TEXT("Production device never seeds BuiltIn.Admin"), HasBuiltInAdmin(Inspectable));

	Inspectable->Bindings.RemoveAll(
	    [](const FDIVEActionBinding &Binding) { return Binding.BindingId == DIVE::kBindingBuiltInAdmin; });
	TestFalse(TEXT("Removing BuiltIn.Admin leaves it gone"), HasBuiltInAdmin(Inspectable));

	UDIVEDevActionLibrary::AddDebugDefaults(Inspectable);
	TestTrue(TEXT("Explicit RuntimeDev tool adds BuiltIn.Admin"), HasBuiltInAdmin(Inspectable));

	for (FDIVEActionBinding &Binding : Inspectable->Bindings)
	{
		if (Binding.BindingId == DIVE::kBindingBuiltInAdmin)
		{
			Binding.Actions.Reset();
			break;
		}
	}
	UDIVEDevActionLibrary::AddDebugDefaults(Inspectable);

	bool bRestoredSimulate = false;
	bool bRestoredDelete = false;
	for (const FDIVEActionBinding &Binding : Inspectable->Bindings)
	{
		if (Binding.BindingId != DIVE::kBindingBuiltInAdmin)
		{
			continue;
		}

		for (UDIVEDeviceAction *Action : Binding.Actions)
		{
			bRestoredSimulate |= Action && Action->IsA<UDIVESimulatePhysicsDevAction>();
			bRestoredDelete |= Action && Action->IsA<UDIVEDeleteMeshDevAction>();
		}
	}
	TestTrue(TEXT("Add Admin Defaults restores Simulate Physics"), bRestoredSimulate);
	TestTrue(TEXT("Add Admin Defaults restores Delete Mesh"), bRestoredDelete);

	auto CountAdminBindings = [](const UDIVEInspectableComponent *Component) -> int32 {
		int32 Count = 0;
		for (const FDIVEActionBinding &Binding : Component->Bindings)
		{
			if (Binding.BindingId == DIVE::kBindingBuiltInAdmin)
			{
				++Count;
			}
		}
		return Count;
	};
	TestEqual(TEXT("Add Admin Defaults leaves a single Admin binding"), CountAdminBindings(Inspectable), 1);
	UDIVEDevActionLibrary::AddDebugDefaults(Inspectable);
	TestEqual(TEXT("Add Admin Defaults is idempotent"), CountAdminBindings(Inspectable), 1);

	FDataValidationContext AfterAdminRestore;
	TestEqual(TEXT("Inspectable still Valid after Add Admin Defaults"), Inspectable->IsDataValid(AfterAdminRestore),
	          EDataValidationResult::Valid);

	Host->Destroy();
	return true;
#endif
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEDriveMappingSmokeTest, "DIVE.Drive.Mapping", SmokeUnitTestFlags)

bool FDIVEDriveMappingSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	TestEqual(TEXT("Zero delta maps to zero angle"),
	          DIVE::MapScreenDeltaToAxisAngle(FVector2D::ZeroVector, FRotator::ZeroRotator, FVector::UpVector, 1.f),
	          0.f);

	TestEqual(TEXT("Face-on axis falls back to horizontal pixels"),
	          DIVE::MapScreenDeltaToAxisAngle(FVector2D(10.f, 0.f), FRotator::ZeroRotator, FVector::ForwardVector, 1.f),
	          10.f);

	TestEqual(TEXT("Z-up drag right is clockwise from identity view"),
	          DIVE::MapScreenDeltaToAxisAngle(FVector2D(10.f, 0.f), FRotator::ZeroRotator, FVector::UpVector, 1.f),
	          -10.f);

	TestEqual(TEXT("Vertical drag projects onto world up as travel"),
	          DIVE::MapScreenDeltaToAxisTravel(FVector2D(0.f, 10.f), FRotator::ZeroRotator, FVector::UpVector, 1.f),
	          -10.f);

	TestEqual(
	    TEXT("Looking along the rail falls back to horizontal pixels"),
	    DIVE::MapScreenDeltaToAxisTravel(FVector2D(10.f, 0.f), FRotator::ZeroRotator, FVector::ForwardVector, 1.f),
	    10.f);

	{
		const FVector AxisOrigin = FVector::ZeroVector;
		const FVector AxisWorld = FVector::UpVector;
		FVector BasisU = FVector::ZeroVector;
		FVector BasisV = FVector::ZeroVector;
		DIVE::BuildAxisPlaneBasis(AxisWorld, BasisU, BasisV);
		const float RimRadiusCm = 10.f;
		const float DeadRadiusCm = 1.f;

		const auto RayAtAngle = [&](const float AngleDegrees) -> TPair<FVector, FVector> {
			const FDIVEInteractionUpdate Frame = MakeZUpPolarUpdate(AngleDegrees, RimRadiusCm);
			return TPair<FVector, FVector>(Frame.ViewLocation, Frame.PickRayDir);
		};

		const FVector AngleZeroVector = BasisU * RimRadiusCm;

		{
			const TPair<FVector, FVector> Ray = RayAtAngle(0.f);
			const FDIVEPointerAxisAngleResult Seed = DIVE::MapPointerToAxisAngle(
			    AxisOrigin, AxisWorld, BasisU, BasisV, Ray.Key, Ray.Value, FVector::ZeroVector, DeadRadiusCm);
			TestFalse(TEXT("Polar seed with no previous vector does not apply"), Seed.bApplied);
			TestTrue(TEXT("Polar seed still exposes the rim vector"), Seed.PlaneVector.Size() >= DeadRadiusCm);
		}

		FVector PreviousPlaneVector = AngleZeroVector;
		{
			const TPair<FVector, FVector> Ray = RayAtAngle(0.f);
			const FDIVEPointerAxisAngleResult SameAngle = DIVE::MapPointerToAxisAngle(
			    AxisOrigin, AxisWorld, BasisU, BasisV, Ray.Key, Ray.Value, PreviousPlaneVector, DeadRadiusCm);
			TestTrue(TEXT("Polar repeat angle applies zero delta"), SameAngle.bApplied);
			TestTrue(TEXT("Polar repeat angle delta is zero"), FMath::IsNearlyZero(SameAngle.DeltaDegrees, 0.05f));
			PreviousPlaneVector = SameAngle.PlaneVector;
		}

		float WrappedTotal = 0.f;
		PreviousPlaneVector = AngleZeroVector;
		for (int32 Step = 1; Step <= 36; ++Step)
		{
			const TPair<FVector, FVector> Ray = RayAtAngle(Step * 10.f);
			const FDIVEPointerAxisAngleResult StepResult = DIVE::MapPointerToAxisAngle(
			    AxisOrigin, AxisWorld, BasisU, BasisV, Ray.Key, Ray.Value, PreviousPlaneVector, DeadRadiusCm);
			if (StepResult.bApplied)
			{
				WrappedTotal += StepResult.DeltaDegrees;
				PreviousPlaneVector = StepResult.PlaneVector;
			}
		}
		TestTrue(TEXT("Polar full revolution wraps to about 360 degrees"),
		         FMath::IsNearlyEqual(WrappedTotal, 360.f, 0.5f));

		{
			const FDIVEPointerAxisAngleResult DeadZone =
			    DIVE::MapPointerToAxisAngle(AxisOrigin, AxisWorld, BasisU, BasisV, FVector(0.5f, 0.f, 100.f),
			                                FVector(0.f, 0.f, -1.f), AngleZeroVector, DeadRadiusCm);
			TestFalse(TEXT("Polar dead zone rejects the hit"), DeadZone.bApplied);
			TestTrue(TEXT("Polar dead zone keeps zero delta"), FMath::IsNearlyZero(DeadZone.DeltaDegrees, 0.05f));
		}

		{
			const FDIVEPointerAxisAngleResult FromPoint = DIVE::MapWorldPointToAxisAngle(
			    AxisOrigin, AxisWorld, BasisU, BasisV, AngleZeroVector, AngleZeroVector, DeadRadiusCm);
			TestTrue(TEXT("World-point polar at the same rim point applies"), FromPoint.bApplied);
			TestTrue(TEXT("World-point polar same-point delta is zero"),
			         FMath::IsNearlyZero(FromPoint.DeltaDegrees, 0.05f));
		}

		{
			const FDIVEPointerAxisAngleResult Grazing =
			    DIVE::MapPointerToAxisAngle(AxisOrigin, AxisWorld, BasisU, BasisV, FVector::ZeroVector,
			                                FVector::ForwardVector, AngleZeroVector, DeadRadiusCm);
			TestFalse(TEXT("Polar grazing ray rejects the hit"), Grazing.bApplied);
		}
	}

	{
		const FVector AxisOrigin = FVector::ZeroVector;
		const FVector AxisWorld = FVector::ForwardVector;

		{
			const FDIVEPointerAxisTravelResult Seed =
			    DIVE::MapWorldPointToAxisTravel(AxisOrigin, AxisWorld, FVector(5.f, 0.f, 0.f), false, 0.f);
			TestFalse(TEXT("Travel seed with no previous does not apply"), Seed.bApplied);
			TestTrue(TEXT("Travel seed still exposes the parameter"), Seed.bHasParameter);
			TestTrue(TEXT("Travel seed parameter is 5 cm"), FMath::IsNearlyEqual(Seed.ParameterCm, 5.f, 0.05f));
		}

		{
			const FDIVEPointerAxisTravelResult SamePoint =
			    DIVE::MapWorldPointToAxisTravel(AxisOrigin, AxisWorld, FVector(5.f, 0.f, 0.f), true, 5.f);
			TestTrue(TEXT("Travel same point applies"), SamePoint.bApplied);
			TestTrue(TEXT("Travel same-point delta is zero"), FMath::IsNearlyZero(SamePoint.DeltaCm, 0.05f));
		}

		{
			const FDIVEPointerAxisTravelResult Shifted =
			    DIVE::MapWorldPointToAxisTravel(AxisOrigin, AxisWorld, FVector(5.f, 2.f, -1.f), true, 0.f);
			TestTrue(TEXT("Travel shift along axis applies"), Shifted.bApplied);
			TestTrue(TEXT("Travel shift delta is about 5 cm"), FMath::IsNearlyEqual(Shifted.DeltaCm, 5.f, 0.05f));
		}

		{
			const FDIVEInteractionUpdate Frame = MakeXAxisLinearUpdate(0.f);
			const FDIVEPointerAxisTravelResult SeedRay =
			    DIVE::MapPointerToAxisTravel(AxisOrigin, AxisWorld, Frame.ViewLocation, Frame.PickRayDir, false, 0.f);
			TestFalse(TEXT("Pointer travel seed does not apply"), SeedRay.bApplied);
			TestTrue(TEXT("Pointer travel seed has a parameter"), SeedRay.bHasParameter);
			TestTrue(TEXT("Pointer travel seed parameter is about 0"), FMath::IsNearlyZero(SeedRay.ParameterCm, 0.05f));
		}

		{
			const FDIVEInteractionUpdate AtFive = MakeXAxisLinearUpdate(5.f);
			const FDIVEPointerAxisTravelResult Moved =
			    DIVE::MapPointerToAxisTravel(AxisOrigin, AxisWorld, AtFive.ViewLocation, AtFive.PickRayDir, true, 0.f);
			TestTrue(TEXT("Pointer travel along X applies"), Moved.bApplied);
			TestTrue(TEXT("Pointer travel delta is about 5 cm"), FMath::IsNearlyEqual(Moved.DeltaCm, 5.f, 0.05f));
		}

		{
			const FDIVEPointerAxisTravelResult Parallel = DIVE::MapPointerToAxisTravel(
			    AxisOrigin, AxisWorld, FVector::ZeroVector, FVector::ForwardVector, true, 0.f);
			TestFalse(TEXT("Pointer travel rejects a ray parallel to the axis"), Parallel.bApplied);
			TestFalse(TEXT("Parallel travel ray has no parameter"), Parallel.bHasParameter);
		}
	}

	{
		FDIVEInteractionValue NoneValue;
		NoneValue.Normalized = 0.42f;
		const FString NoneText =
		    DIVE::FormatInteractionValueReadout(FText::FromString(TEXT("Sample")), NoneValue).ToString();
		TestTrue(TEXT("None unit readout includes the action label"), NoneText.Contains(TEXT("Sample")));

		FDIVEInteractionValue DegValue;
		DegValue.Unit = EDIVEInteractionValueUnit::Degrees;
		DegValue.Absolute = -10.f;
		const FString DegText =
		    DIVE::FormatInteractionValueReadout(FText::FromString(TEXT("Knob")), DegValue).ToString();
		TestTrue(TEXT("Degrees readout includes the action label"), DegText.Contains(TEXT("Knob")));
		TestTrue(TEXT("Degrees readout includes the degree glyph"), DegText.Contains(TEXT("°")));

		FDIVEInteractionValue TurnsValue;
		TurnsValue.Unit = EDIVEInteractionValueUnit::Turns;
		TurnsValue.Absolute = 2.5f;
		TurnsValue.AbsoluteMax = 4.f;
		const FString TurnsText =
		    DIVE::FormatInteractionValueReadout(FText::FromString(TEXT("Nut")), TurnsValue).ToString();
		TestTrue(TEXT("Turns readout includes the action label"), TurnsText.Contains(TEXT("Nut")));
		TestTrue(TEXT("Turns readout with max includes a span separator"), TurnsText.Contains(TEXT("/")));

		FDIVEInteractionValue CmValue;
		CmValue.Unit = EDIVEInteractionValueUnit::Centimeters;
		CmValue.Absolute = 1.25f;
		CmValue.AbsoluteMax = 5.f;
		const FString CmText =
		    DIVE::FormatInteractionValueReadout(FText::FromString(TEXT("Slide")), CmValue).ToString();
		TestTrue(TEXT("Centimeters readout includes the unit suffix"), CmText.Contains(TEXT("cm")));
		TestTrue(TEXT("Centimeters readout with max includes a span separator"), CmText.Contains(TEXT("/")));

		FDIVEInteractionValue DomainValue;
		DomainValue.Unit = EDIVEInteractionValueUnit::None;
		DomainValue.Absolute = 2.5f;
		DomainValue.AbsoluteMax = 5.f;
		DomainValue.DisplaySuffix = FText::FromString(TEXT("A"));
		const FString DomainText =
		    DIVE::FormatInteractionValueReadout(FText::FromString(TEXT("Current")), DomainValue).ToString();
		TestTrue(TEXT("Domain readout includes the action label"), DomainText.Contains(TEXT("Current")));
		TestTrue(TEXT("Domain readout includes the free suffix"), DomainText.Contains(TEXT("A")));
		TestTrue(TEXT("Domain readout with AbsoluteMax includes a span separator"), DomainText.Contains(TEXT("/")));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEDriveBuiltInActionsSmokeTest, "DIVE.Drive.BuiltInActions", SmokeUnitTestFlags)

bool FDIVEDriveBuiltInActionsSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped rotary/threaded transform asserts."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Host = SpawnSmokeHost(World);
	TestNotNull(TEXT("Spawned drive-action host"), Host);
	if (!Host)
	{
		return false;
	}

	USphereComponent *Sphere = MakeSphereOnHost(Host, TEXT("DriveSphere"), 8.f);
	TestNotNull(TEXT("Drive sphere"), Sphere);
	if (!Sphere)
	{
		Host->Destroy();
		return false;
	}

	UDIVEInspectableComponent *DriveDevice = NewObject<UDIVEInspectableComponent>(Host);
	Host->AddInstanceComponent(DriveDevice);
	DriveDevice->RegisterComponent();
	FDIVEActionContext Context;
	Context.SourceComponent = DriveDevice;
	Context.DeviceHost = Host;
	Context.Target = Sphere;
	Context.ViewRotation = FRotator::ZeroRotator;
	Context.PickHit.bBlockingHit = true;
	Context.PickHit.ImpactPoint = FVector(10.f, 0.f, 0.f);

	UDIVERotaryDriveAction *Rotary = NewObject<UDIVERotaryDriveAction>();
	TestNotNull(TEXT("Rotary action"), Rotary);
	if (Rotary)
	{
		Rotary->DegreesPerPixel = 1.f;
		Rotary->bLimitAngle = false;
		TestTrue(TEXT("Rotary CanExecute on kinematic primitive"), Rotary->CanExecute(Context));
		UDIVETestActionValueSink *CancelSink = NewObject<UDIVETestActionValueSink>();
		Rotary->OnValueChanged.AddUniqueDynamic(CancelSink, &UDIVETestActionValueSink::HandleValue);
		Rotary->MarkInteractionActive(Context);
		TestTrue(TEXT("Rotary Begin"), DIVEGeometryTests::Begin(Rotary, Context));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(0.f));
		{
			FDIVEInteractionUpdate HorizontalOnly = MakeZUpPolarUpdate(0.f);
			HorizontalOnly.ScreenDelta = FVector2D(10.f, 0.f);
			DIVEGeometryTests::Update(Rotary, HorizontalOnly);
			TestTrue(TEXT("Rotary ignores horizontal ScreenDelta while the polar ray stays on the rim"),
			         FMath::IsNearlyEqual(Sphere->GetRelativeRotation().Yaw, 0.f, 0.05f));
		}
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(-10.f));
		TestTrue(TEXT("Rotary accumulated yaw from Z-up mapping"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeRotation().Yaw, -10.f, 0.05f));
		{
			FDIVEInteractionUpdate Grazing;
			Grazing.ViewLocation = FVector::ZeroVector;
			Grazing.PickRayDir = FVector::ForwardVector;
			Grazing.DeltaTime = 0.016f;
			DIVEGeometryTests::Update(Rotary, Grazing);
			DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(20.f));
			TestTrue(TEXT("Rotary re-seeds after a lost rim hit instead of jumping"),
			         FMath::IsNearlyEqual(Sphere->GetRelativeRotation().Yaw, -10.f, 0.05f));
		}
		{
			const FDIVEInteractionValue RotaryValue = Rotary->MakeInteractionValue();
			TestEqual(TEXT("Rotary HUD unit is Degrees"), RotaryValue.Unit, EDIVEInteractionValueUnit::Degrees);
			TestTrue(TEXT("Rotary Absolute keeps signed accumulated degrees"),
			         FMath::IsNearlyEqual(RotaryValue.Absolute, -10.f, 0.05f));
			TestTrue(TEXT("Unlimited rotary Normalized stays in 0..1"),
			         RotaryValue.Normalized >= 0.f && RotaryValue.Normalized <= 1.f);
		}
		const int32 ValuesBeforeCancel = CancelSink->Normalized.Num();
		DIVEGeometryTests::End(Rotary, false);
		TestEqual(TEXT("Rotary cancel publishes one restored value"), CancelSink->Normalized.Num(), ValuesBeforeCancel + 1);
		TestTrue(TEXT("Rotary listener receives restored value"), FMath::IsNearlyEqual(CancelSink->Normalized.Last(), CancelSink->Normalized[0]));
		TestTrue(TEXT("Rotary cancel restores start rotation"), Sphere->GetRelativeRotation().IsNearlyZero(0.05f));

		Rotary->bLimitAngle = true;
		Rotary->MinAngleDegrees = 0.f;
		Rotary->MaxAngleDegrees = 90.f;
		Rotary->bUseDomainReadout = true;
		Rotary->DomainMin = 0.f;
		Rotary->DomainMax = 5.f;
		Rotary->ReadoutSuffix = FText::FromString(TEXT("A"));
		Rotary->MarkInteractionActive(Context);
		TestTrue(TEXT("Rotary Begin for domain readout"), DIVEGeometryTests::Begin(Rotary, Context));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(0.f));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(45.f));
		{
			const FDIVEInteractionValue DomainRotary = Rotary->MakeInteractionValue();
			TestEqual(TEXT("Domain rotary Unit is None"), DomainRotary.Unit, EDIVEInteractionValueUnit::None);
			TestTrue(TEXT("Domain rotary Absolute lerps Normalized onto DomainMin..Max"),
			         FMath::IsNearlyEqual(DomainRotary.Absolute, 2.5f, 0.1f));
			TestTrue(TEXT("Domain rotary has explicit endpoints"),
			         DomainRotary.bHasDomainRange &&
			             FMath::IsNearlyEqual(DomainRotary.AbsoluteMax - DomainRotary.AbsoluteMin, 5.f, 0.05f));
			TestTrue(TEXT("Domain rotary DisplaySuffix is authored"),
			         DomainRotary.DisplaySuffix.ToString() == TEXT("A"));
			const FString DomainRotaryHud =
			    DIVE::FormatInteractionValueReadout(FText::FromString(TEXT("Current")), DomainRotary).ToString();
			TestTrue(TEXT("Domain rotary HUD includes suffix"), DomainRotaryHud.Contains(TEXT("A")));
		}
		DIVEGeometryTests::End(Rotary, false);
		Rotary->bUseDomainReadout = false;
		Rotary->bLimitAngle = false;

		Rotary->DetentStepDegrees = 10.f;
		Rotary->MarkInteractionActive(Context);
		TestTrue(TEXT("Rotary Begin for detent"), DIVEGeometryTests::Begin(Rotary, Context));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(0.f));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(-4.f));
		TestTrue(TEXT("Rotary detent holds the start snap across a sub-step move"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeRotation().Yaw, 0.f, 0.05f));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(-7.f));
		TestTrue(TEXT("Rotary detent snaps once raw angle crosses half a step"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeRotation().Yaw, -10.f, 0.05f));
		DIVEGeometryTests::End(Rotary, false);
		Rotary->DetentStepDegrees = 0.f;

		Sphere->SetSimulatePhysics(true);
		TestTrue(TEXT("Rotary CanExecute stays true when Simulate Physics is on"), Rotary->CanExecute(Context));
		Rotary->MarkInteractionActive(Context);
		TestFalse(TEXT("Rotary Begin refuses simulating target without conversion"),
		          DIVEGeometryTests::Begin(Rotary, Context));
		TestTrue(TEXT("Rejected Begin preserves Simulate Physics"), Sphere->IsSimulatingPhysics());
		DIVEGeometryTests::End(Rotary, false);
		Sphere->SetSimulatePhysics(false);
		Sphere->AttachToComponent(Host->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);

		Sphere->SetRelativeTransform(FTransform::Identity);
		Rotary->bLimitAngle = true;
		Rotary->MinAngleDegrees = -180.f;
		Rotary->MaxAngleDegrees = 180.f;
		Rotary->bUseDomainReadout = false;
		Rotary->MarkInteractionActive(Context);
		TestTrue(TEXT("Rotary Begin for rest-pose limits"), DIVEGeometryTests::Begin(Rotary, Context));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(0.f));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(90.f));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(180.f));
		TestTrue(TEXT("Rotary first gesture reaches the rest-relative MaxAngle"),
		         FMath::Abs(FMath::FindDeltaAngleDegrees(Sphere->GetRelativeRotation().Yaw, 180.f)) < 0.05f);
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(270.f));
		TestTrue(TEXT("Rotary discards extra polar travel past MaxAngle"),
		         FMath::Abs(FMath::FindDeltaAngleDegrees(Sphere->GetRelativeRotation().Yaw, 180.f)) < 0.05f);
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(260.f));
		TestTrue(TEXT("Rotary reverse from the stop does not unwind discarded overshoot"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeRotation().Yaw, 170.f, 0.05f));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(270.f));
		TestTrue(TEXT("Rotary can return to MaxAngle after leaving the stop"),
		         FMath::Abs(FMath::FindDeltaAngleDegrees(Sphere->GetRelativeRotation().Yaw, 180.f)) < 0.05f);
		DIVEGeometryTests::End(Rotary, true);
		Rotary->MarkInteractionActive(Context);
		TestTrue(TEXT("Rotary re-Begin after committing the limit"), DIVEGeometryTests::Begin(Rotary, Context));
		TestTrue(TEXT("Rotary re-Begin does not snap the committed ±180 pose back to rest"),
		         FMath::Abs(FMath::FindDeltaAngleDegrees(Sphere->GetRelativeRotation().Yaw, 180.f)) < 0.05f);
		{
			const FDIVEInteractionValue PersistedRotary = Rotary->MakeInteractionValue();
			TestTrue(TEXT("Rotary HUD keeps the committed angle across mouse-up"),
			         FMath::IsNearlyEqual(PersistedRotary.Absolute, 180.f, 0.05f));
		}
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(0.f));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(90.f));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(180.f));
		TestTrue(TEXT("Rotary cannot walk past MaxAngle by releasing and grabbing again"),
		         FMath::Abs(FMath::FindDeltaAngleDegrees(Sphere->GetRelativeRotation().Yaw, 180.f)) < 0.05f);
		TestTrue(TEXT("Rotary Absolute stays at the rest-relative limit after a second 180 drag"),
		         FMath::IsNearlyEqual(Rotary->MakeInteractionValue().Absolute, 180.f, 0.05f));
		DIVEGeometryTests::End(Rotary, true);
		Rotary->MarkInteractionActive(Context);
		TestTrue(TEXT("Rotary Begin to leave the committed stop"), DIVEGeometryTests::Begin(Rotary, Context));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(180.f));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(90.f));
		TestTrue(TEXT("Rotary can leave the stop toward rest in a later gesture"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeRotation().Yaw, 90.f, 0.05f));
		DIVEGeometryTests::End(Rotary, false);
		TestTrue(TEXT("Rotary cancel restores the committed pose, not rest"),
		         FMath::Abs(FMath::FindDeltaAngleDegrees(Sphere->GetRelativeRotation().Yaw, 180.f)) < 0.05f);

		Sphere->SetRelativeTransform(FTransform::Identity);
		Rotary->MinAngleDegrees = 0.f;
		Rotary->MaxAngleDegrees = 90.f;
		Rotary->bUseDomainReadout = true;
		Rotary->DomainMin = 0.f;
		Rotary->DomainMax = 5.f;
		Rotary->ReadoutSuffix = FText::FromString(TEXT("A"));
		Rotary->MarkInteractionActive(Context);
		TestTrue(TEXT("Rotary Begin for persisted domain readout"), DIVEGeometryTests::Begin(Rotary, Context));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(0.f));
		DIVEGeometryTests::Update(Rotary, MakeZUpPolarUpdate(45.f));
		DIVEGeometryTests::End(Rotary, true);
		Rotary->MarkInteractionActive(Context);
		TestTrue(TEXT("Rotary re-Begin after committing a domain value"), DIVEGeometryTests::Begin(Rotary, Context));
		{
			const FDIVEInteractionValue PersistedDomain = Rotary->MakeInteractionValue();
			TestTrue(TEXT("Domain rotary Absolute persists across gestures"),
			         FMath::IsNearlyEqual(PersistedDomain.Absolute, 2.5f, 0.1f));
		}
		DIVEGeometryTests::End(Rotary, true);
		Rotary->bUseDomainReadout = false;
		Rotary->bLimitAngle = false;
		Sphere->SetRelativeTransform(FTransform::Identity);

		UDIVERotaryDriveAction *RestA = NewObject<UDIVERotaryDriveAction>();
		UDIVERotaryDriveAction *RestB = NewObject<UDIVERotaryDriveAction>();
		TestNotNull(TEXT("Independent rest rotary A"), RestA);
		TestNotNull(TEXT("Independent rest rotary B"), RestB);
		if (RestA && RestB)
		{
			RestA->DegreesPerPixel = 1.f;
			RestB->DegreesPerPixel = 1.f;
			RestA->bLimitAngle = false;
			RestB->bLimitAngle = false;
			Context.PickHit.ImpactPoint = FVector(10.f, 0.f, 0.f);
			RestA->MarkInteractionActive(Context);
			TestTrue(TEXT("Rest A Begin"), DIVEGeometryTests::Begin(RestA, Context));
			DIVEGeometryTests::Update(RestA, MakeZUpPolarUpdate(0.f));
			DIVEGeometryTests::Update(RestA, MakeZUpPolarUpdate(90.f));
			DIVEGeometryTests::End(RestA, true);
			TestTrue(TEXT("Rest A committed ~90 yaw"),
			         FMath::IsNearlyEqual(Sphere->GetRelativeRotation().Yaw, 90.f, 0.05f));

			RestB->MarkInteractionActive(Context);
			TestTrue(TEXT("Rest B Begin on the same primitive"), DIVEGeometryTests::Begin(RestB, Context));
			TestTrue(TEXT("New action keeps the device-owned rest and A's committed unwrap"),
			         FMath::IsNearlyEqual(RestB->MakeInteractionValue().Absolute, 90.f, 0.05f));
			DIVEGeometryTests::End(RestB, false);
			Sphere->SetRelativeTransform(FTransform::Identity);
		}
	}

	// The following section tests raw geometry hooks, not registered executor ownership.
	if (auto *GeometryDevice = Cast<UDIVEInspectableComponent>(Context.SourceComponent))
		GeometryDevice->UnregisterDevice();
	UDIVEThreadedDriveAction *Threaded = NewObject<UDIVEThreadedDriveAction>();
	TestNotNull(TEXT("Threaded action"), Threaded);
	if (Threaded)
	{
		Threaded->Axis = EDIVEDriveAxis::X;
		Threaded->DegreesPerPixel = 1.f;
		Threaded->TurnsToRelease = 1.f;
		Threaded->PitchCmPerTurn = 2.f;
		UDIVETestActionValueSink *ThreadedCancelSink = NewObject<UDIVETestActionValueSink>();
		Threaded->OnValueChanged.AddUniqueDynamic(ThreadedCancelSink, &UDIVETestActionValueSink::HandleValue);
		Context.PickHit.ImpactPoint = FVector(0.f, 10.f, 0.f);
		Threaded->MarkInteractionActive(Context);
		TestTrue(TEXT("Threaded Begin"), DIVEGeometryTests::Begin(Threaded, Context));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(0.f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(90.f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(180.f));
		TestTrue(TEXT("Threaded half-turn translates along local X"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 1.f, 0.05f));
		{
			const FDIVEInteractionValue ThreadedValue = Threaded->MakeInteractionValue();
			TestEqual(TEXT("Threaded HUD unit is Turns"), ThreadedValue.Unit, EDIVEInteractionValueUnit::Turns);
			TestTrue(TEXT("Threaded Absolute is accumulated turns"),
			         FMath::IsNearlyEqual(ThreadedValue.Absolute, 0.5f, 0.05f));
			TestTrue(TEXT("Threaded AbsoluteMax is TurnsToRelease"),
			         FMath::IsNearlyEqual(ThreadedValue.AbsoluteMax, 1.f, 0.05f));
		}
		DIVEGeometryTests::End(Threaded, false);
		TestTrue(TEXT("Threaded cancel restores start transform"),
		         Sphere->GetRelativeTransform().Equals(FTransform::Identity, 0.05f));
		TestTrue(TEXT("Threaded listener receives restored value"), FMath::IsNearlyEqual(ThreadedCancelSink->Normalized.Last(), ThreadedCancelSink->Normalized[0]));

		Threaded->bRestoreOnCancel = false;
		Threaded->MarkInteractionActive(Context);
		TestTrue(TEXT("Threaded Begin with restore-on-cancel off"), DIVEGeometryTests::Begin(Threaded, Context));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(0.f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(90.f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(180.f));
		DIVEGeometryTests::End(Threaded, false);
		TestTrue(TEXT("Threaded cancel keeps travel when bRestoreOnCancel is false"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 1.f, 0.05f));
		Threaded->bRestoreOnCancel = true;
		Sphere->SetRelativeTransform(FTransform::Identity);

		Sphere->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
		const FVector ScrewAxisWorld = Sphere->GetComponentTransform().TransformVectorNoScale(FVector::ForwardVector);
		Context.PickHit.ImpactPoint = FVector(10.f, 0.f, 0.f);
		Threaded->MarkInteractionActive(Context);
		TestTrue(TEXT("Threaded Begin with pre-rotated part"), DIVEGeometryTests::Begin(Threaded, Context));
		DIVEGeometryTests::Update(Threaded, MakePolarUpdateAroundAxis(ScrewAxisWorld, 180.f));
		DIVEGeometryTests::Update(Threaded, MakePolarUpdateAroundAxis(ScrewAxisWorld, 270.f));
		DIVEGeometryTests::Update(Threaded, MakePolarUpdateAroundAxis(ScrewAxisWorld, 360.f));
		TestTrue(TEXT("Threaded translation follows screw axis in parent space"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().Y, 1.f, 0.05f));
		TestTrue(TEXT("Threaded translation does not slide along parent X for a yaw-90 part"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 0.f, 0.05f));
		DIVEGeometryTests::End(Threaded, false);
		TestTrue(TEXT("Threaded cancel restores pre-rotated start transform"),
		         Sphere->GetRelativeTransform().Equals(FTransform(FRotator(0.f, 90.f, 0.f)), 0.05f));

		Sphere->SetRelativeTransform(FTransform::Identity);
		Threaded->TurnsToRelease = 4.f;
		Threaded->PitchCmPerTurn = 2.f;
		Context.PickHit.ImpactPoint = FVector(0.f, 10.f, 0.f);
		Threaded->MarkInteractionActive(Context);
		TestTrue(TEXT("Threaded Begin for rest-pose turns"), DIVEGeometryTests::Begin(Threaded, Context));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(0.f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(90.f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(180.f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(270.f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(360.f));
		TestTrue(TEXT("Threaded first gesture commits one turn from rest"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 2.f, 0.05f));
		DIVEGeometryTests::End(Threaded, true);
		Threaded->MarkInteractionActive(Context);
		TestTrue(TEXT("Threaded re-Begin after committing a turn"), DIVEGeometryTests::Begin(Threaded, Context));
		TestTrue(TEXT("Threaded HUD keeps committed turns across mouse-up"),
		         FMath::IsNearlyEqual(Threaded->MakeInteractionValue().Absolute, 1.f, 0.05f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(0.f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(90.f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(180.f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(270.f));
		DIVEGeometryTests::Update(Threaded, MakeXAxisPolarUpdate(360.f));
		TestTrue(TEXT("Threaded continues from rest instead of resetting on re-grab"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 4.f, 0.05f));
		TestTrue(TEXT("Threaded Absolute is two turns after the second gesture"),
		         FMath::IsNearlyEqual(Threaded->MakeInteractionValue().Absolute, 2.f, 0.05f));
		DIVEGeometryTests::End(Threaded, false);
		TestTrue(TEXT("Threaded cancel restores the committed turn pose, not rest"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 2.f, 0.05f));
		Sphere->SetRelativeTransform(FTransform::Identity);
	}

	UDIVELinearDriveAction *Linear = NewObject<UDIVELinearDriveAction>();
	TestNotNull(TEXT("Linear action"), Linear);
	if (Linear)
	{
		Sphere->SetRelativeTransform(FTransform::Identity);
		Linear->Axis = EDIVEDriveAxis::X;
		Linear->CmPerPixel = 1.f;
		UDIVETestActionValueSink *LinearCancelSink = NewObject<UDIVETestActionValueSink>();
		Linear->OnValueChanged.AddUniqueDynamic(LinearCancelSink, &UDIVETestActionValueSink::HandleValue);
		Linear->bLimitTravel = true;
		Linear->MinTravelCm = 0.f;
		Linear->MaxTravelCm = 10.f;
		Context.PickHit.ImpactPoint = FVector::ZeroVector;
		Linear->MarkInteractionActive(Context);
		TestTrue(TEXT("Linear Begin"), DIVEGeometryTests::Begin(Linear, Context));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(0.f));
		{
			FDIVEInteractionUpdate HorizontalOnly = MakeXAxisLinearUpdate(0.f);
			HorizontalOnly.ScreenDelta = FVector2D(10.f, 0.f);
			DIVEGeometryTests::Update(Linear, HorizontalOnly);
			TestTrue(TEXT("Linear ignores horizontal ScreenDelta while the travel ray stays on the rail"),
			         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 0.f, 0.05f));
		}
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(5.f));
		TestTrue(TEXT("Linear accumulated travel along local X"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 5.f, 0.05f));
		{
			const FDIVEInteractionValue LinearValue = Linear->MakeInteractionValue();
			TestEqual(TEXT("Linear HUD unit is Centimeters"), LinearValue.Unit, EDIVEInteractionValueUnit::Centimeters);
			TestTrue(TEXT("Linear Absolute is accumulated centimetres"),
			         FMath::IsNearlyEqual(LinearValue.Absolute, 5.f, 0.05f));
			TestTrue(TEXT("Linear exposes explicit mechanical endpoints"),
			         LinearValue.bHasDomainRange &&
			             FMath::IsNearlyEqual(LinearValue.AbsoluteMax - LinearValue.AbsoluteMin, 10.f, 0.05f));
		}
		Linear->bUseDomainReadout = true;
		Linear->DomainMin = 0.f;
		Linear->DomainMax = 20.f;
		Linear->ReadoutSuffix = FText::FromString(TEXT("V"));
		{
			const FDIVEInteractionValue DomainLinear = Linear->MakeInteractionValue();
			TestEqual(TEXT("Domain linear Unit is None"), DomainLinear.Unit, EDIVEInteractionValueUnit::None);
			TestTrue(TEXT("Domain linear Absolute lerps mid-travel onto DomainMin..Max"),
			         FMath::IsNearlyEqual(DomainLinear.Absolute, 10.f, 0.1f));
			TestTrue(TEXT("Domain linear has explicit endpoints"),
			         DomainLinear.bHasDomainRange &&
			             FMath::IsNearlyEqual(DomainLinear.AbsoluteMax - DomainLinear.AbsoluteMin, 20.f, 0.05f));
			TestTrue(TEXT("Domain linear DisplaySuffix is authored"),
			         DomainLinear.DisplaySuffix.ToString() == TEXT("V"));
		}
		Linear->bUseDomainReadout = false;
		{
			FDIVEInteractionUpdate Parallel;
			Parallel.ViewLocation = FVector::ZeroVector;
			Parallel.PickRayDir = FVector::ForwardVector;
			Parallel.DeltaTime = 0.016f;
			DIVEGeometryTests::Update(Linear, Parallel);
			DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(0.f));
			TestTrue(TEXT("Linear re-seeds after a lost rail projection instead of jumping"),
			         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 5.f, 0.05f));
		}
		DIVEGeometryTests::End(Linear, false);
		TestTrue(TEXT("Linear cancel restores start transform"),
		         Sphere->GetRelativeTransform().Equals(FTransform::Identity, 0.05f));
		TestTrue(TEXT("Linear listener receives restored value"), FMath::IsNearlyEqual(LinearCancelSink->Normalized.Last(), LinearCancelSink->Normalized[0]));

		Linear->bLimitTravel = false;
		Linear->MarkInteractionActive(Context);
		TestTrue(TEXT("Unlimited Linear Begin"), DIVEGeometryTests::Begin(Linear, Context));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(0.f));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(5.f));
		{
			const FDIVEInteractionValue Unlimited = Linear->MakeInteractionValue();
			TestEqual(TEXT("Unlimited linear Unit is Centimeters"), Unlimited.Unit,
			          EDIVEInteractionValueUnit::Centimeters);
			TestTrue(TEXT("Unlimited linear Absolute is travel cm, not a 0% Normalized position"),
			         FMath::IsNearlyEqual(Unlimited.Absolute, 5.f, 0.05f));
			TestTrue(TEXT("Unlimited linear AbsoluteMax is 0 (unbounded)"),
			         FMath::IsNearlyEqual(Unlimited.AbsoluteMax, 0.f, 0.05f));
			const FString UnlimitedHud =
			    DIVE::FormatInteractionValueReadout(FText::FromString(TEXT("Slide")), Unlimited).ToString();
			TestTrue(TEXT("Unlimited linear HUD prints centimetres"), UnlimitedHud.Contains(TEXT("cm")));
			TestTrue(TEXT("Unlimited linear HUD prints Absolute travel"), UnlimitedHud.Contains(TEXT("5")));
		}
		DIVEGeometryTests::End(Linear, false);
		Linear->bLimitTravel = true;
		Sphere->SetRelativeTransform(FTransform::Identity);

		Linear->DetentStepCm = 1.f;
		Linear->MarkInteractionActive(Context);
		TestTrue(TEXT("Linear Begin for detent"), DIVEGeometryTests::Begin(Linear, Context));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(0.f));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(0.4f));
		TestTrue(TEXT("Linear detent holds the start snap across a sub-step move"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 0.f, 0.05f));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(0.7f));
		TestTrue(TEXT("Linear detent snaps once raw travel crosses half a step"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 1.f, 0.05f));
		DIVEGeometryTests::End(Linear, false);

		Linear->DetentStepCm = 0.f;
		Linear->MarkInteractionActive(Context);
		TestTrue(TEXT("Linear Begin for limit return"), DIVEGeometryTests::Begin(Linear, Context));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(0.f));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(15.f));
		TestTrue(TEXT("Linear clamps travel at MaxTravelCm"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 10.f, 0.05f));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(14.f));
		TestTrue(TEXT("Linear reverse from the stop does not unwind discarded overshoot"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 9.f, 0.05f));
		DIVEGeometryTests::End(Linear, false);

		Sphere->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
		Linear->MarkInteractionActive(Context);
		TestTrue(TEXT("Linear Begin with pre-rotated part"), DIVEGeometryTests::Begin(Linear, Context));
		DIVEGeometryTests::Update(
		    Linear, MakeLinearUpdateAlongAxis(
		                Sphere->GetComponentTransform().TransformVectorNoScale(FVector::ForwardVector), 0.f));
		DIVEGeometryTests::Update(
		    Linear, MakeLinearUpdateAlongAxis(
		                Sphere->GetComponentTransform().TransformVectorNoScale(FVector::ForwardVector), 5.f));
		TestTrue(TEXT("Linear travel follows local X in parent space"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().Y, 5.f, 0.05f));
		TestTrue(TEXT("Linear travel does not slide along parent X for a yaw-90 part"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 0.f, 0.05f));
		DIVEGeometryTests::End(Linear, false);
		TestTrue(TEXT("Linear cancel restores pre-rotated start transform"),
		         Sphere->GetRelativeTransform().Equals(FTransform(FRotator(0.f, 90.f, 0.f)), 0.05f));
		Sphere->SetRelativeTransform(FTransform::Identity);

		Linear->bLimitTravel = true;
		Linear->MinTravelCm = 0.f;
		Linear->MaxTravelCm = 10.f;
		Linear->bUseDomainReadout = false;
		Linear->MarkInteractionActive(Context);
		TestTrue(TEXT("Linear Begin for rest-pose travel"), DIVEGeometryTests::Begin(Linear, Context));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(0.f));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(10.f));
		TestTrue(TEXT("Linear first gesture reaches the rest-relative MaxTravel"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 10.f, 0.05f));
		DIVEGeometryTests::End(Linear, true);
		Linear->MarkInteractionActive(Context);
		TestTrue(TEXT("Linear re-Begin after committing the stop"), DIVEGeometryTests::Begin(Linear, Context));
		TestTrue(TEXT("Linear re-Begin does not snap the committed stop back to rest"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 10.f, 0.05f));
		TestTrue(TEXT("Linear HUD keeps committed travel across mouse-up"),
		         FMath::IsNearlyEqual(Linear->MakeInteractionValue().Absolute, 10.f, 0.05f));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(0.f));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(10.f));
		TestTrue(TEXT("Linear cannot walk past MaxTravel by releasing and grabbing again"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 10.f, 0.05f));
		DIVEGeometryTests::End(Linear, true);
		Linear->MarkInteractionActive(Context);
		TestTrue(TEXT("Linear Begin to leave the committed stop"), DIVEGeometryTests::Begin(Linear, Context));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(10.f));
		DIVEGeometryTests::Update(Linear, MakeXAxisLinearUpdate(4.f));
		TestTrue(TEXT("Linear can leave the stop toward rest in a later gesture"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 4.f, 0.05f));
		DIVEGeometryTests::End(Linear, false);
		TestTrue(TEXT("Linear cancel restores the committed pose, not rest"),
		         FMath::IsNearlyEqual(Sphere->GetRelativeLocation().X, 10.f, 0.05f));

		Linear->bUseDomainReadout = true;
		Linear->DomainMin = 0.f;
		Linear->DomainMax = 5.f;
		Linear->ReadoutSuffix = FText::FromString(TEXT("V"));
		Linear->MarkInteractionActive(Context);
		TestTrue(TEXT("Linear re-Begin after committing a domain stop"), DIVEGeometryTests::Begin(Linear, Context));
		{
			const FDIVEInteractionValue PersistedDomain = Linear->MakeInteractionValue();
			TestTrue(TEXT("Domain linear Absolute persists across gestures"),
			         FMath::IsNearlyEqual(PersistedDomain.Absolute, 5.f, 0.1f));
		}
		DIVEGeometryTests::End(Linear, true);
		Linear->bUseDomainReadout = false;
		Sphere->SetRelativeTransform(FTransform::Identity);
	}

	{
		// A loaded editor world does not guarantee a simulating physics scene.
		// Exercise the physical-parent guard with an explicitly welded game-world fixture.
		UWorld *PhysicsWorld = UWorld::CreateWorld(EWorldType::Game, false);
		if (!TestNotNull(TEXT("Physics fixture world"), PhysicsWorld))
		{
			Host->Destroy();
			return false;
		}
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(PhysicsWorld);
		ON_SCOPE_EXIT
		{
			GEngine->DestroyWorldContext(PhysicsWorld);
			PhysicsWorld->DestroyWorld(false);
		};
		PhysicsWorld->InitializeActorsForPlay(FURL());
		ADIVETestPhysicalDrivePawn *PhysicalHost = SpawnSmokeHost(PhysicsWorld);
		TestNotNull(TEXT("Physical-device host"), PhysicalHost);
		if (PhysicalHost)
		{
			USphereComponent *DeviceBody = NewObject<USphereComponent>(PhysicalHost, TEXT("DeviceBody"));
			DeviceBody->SetSphereRadius(24.f);
			DeviceBody->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			DeviceBody->SetSimulatePhysics(true);
			PhysicalHost->SetRootComponent(DeviceBody);
			PhysicalHost->AddInstanceComponent(DeviceBody);
			DeviceBody->RegisterComponent();

			USphereComponent *Knob = NewObject<USphereComponent>(PhysicalHost, TEXT("DeviceKnob"));
			Knob->SetSphereRadius(8.f);
			Knob->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Knob->SetupAttachment(DeviceBody);
			PhysicalHost->AddInstanceComponent(Knob);
			Knob->RegisterComponent();
			Knob->WeldTo(DeviceBody);
			TestTrue(TEXT("Physical fixture starts with a welded child"), Knob->IsWelded());

			FDIVEActionContext KnobContext;
			UDIVEInspectableComponent *PhysicalDevice = NewObject<UDIVEInspectableComponent>(PhysicalHost);
			PhysicalHost->AddInstanceComponent(PhysicalDevice);
			PhysicalDevice->RegisterComponent();
			KnobContext.SourceComponent = PhysicalDevice;
			KnobContext.DeviceHost = PhysicalHost;
			KnobContext.Target = Knob;
			KnobContext.ViewRotation = FRotator::ZeroRotator;
			KnobContext.PickHit.bBlockingHit = true;
			KnobContext.PickHit.ImpactPoint = FVector(8.f, 0.f, 0.f);

			UDIVERotaryDriveAction *IsolatedRotary = NewObject<UDIVERotaryDriveAction>();
			TestNotNull(TEXT("Rotary on a simulating parent"), IsolatedRotary);
			if (!IsolatedRotary)
			{
				PhysicalHost->Destroy();
				return false;
			}

			IsolatedRotary->DegreesPerPixel = 1.f;
			IsolatedRotary->bLimitAngle = false;
			IsolatedRotary->MarkInteractionActive(KnobContext);

			const FVector BodyBefore = DeviceBody->GetComponentLocation();
			TestFalse(TEXT("Rotary Begin refuses welded child"), DIVEGeometryTests::Begin(IsolatedRotary, KnobContext));
			TestTrue(TEXT("Begin leaves the parent simulating"), DeviceBody->BodyInstance.bSimulatePhysics);
			TestTrue(TEXT("Rejected Begin preserves welded child"), Knob->IsWelded());
			TestEqual(TEXT("Rejected Begin preserves child collision"), Knob->GetCollisionEnabled(),
			          ECollisionEnabled::QueryAndPhysics);

			// First Update only seeds the polar angle; isolation is the assert here.
			DIVEGeometryTests::Update(IsolatedRotary, MakeZUpPolarUpdate(-30.f));
			TestTrue(TEXT("Rotary on a welded child does not launch the simulating parent"),
			         DeviceBody->GetComponentLocation().Equals(BodyBefore, 2.f));

			DIVEGeometryTests::End(IsolatedRotary, true);
			PhysicalHost->Destroy();
		}
	}

	Host->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEPhysicalGrabOnlySmokeTest, "DIVE.PawnPhysicalDrive.PhysicalGrabOnly",
                                 SmokeUnitTestFlags)

bool FDIVEPhysicalGrabOnlySmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			UWorld *Candidate = Context.World();
			if (!Candidate)
			{
				continue;
			}
			if (Candidate->WorldType != EWorldType::Game && Candidate->WorldType != EWorldType::PIE)
			{
				continue;
			}
			if (UDIVEMonitorSession::ForUniqueLocalPlayer(Candidate))
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No Game/PIE world — skipped Physical routing asserts."));
		return true;
	}

	UDIVEMonitorSession *Subsystem = UDIVEMonitorSession::ForUniqueLocalPlayer(World);
	APlayerController *PC = Subsystem ? Subsystem->GetSessionController() : nullptr;
	if (!Subsystem || !PC)
	{
		AddInfo(TEXT("No session subsystem or local PC — skipped Physical routing asserts."));
		return true;
	}

	if (Subsystem->IsSessionActive())
	{
		AddInfo(TEXT("A DIVE session is already active — skipped to avoid clobbering PIE."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Device = SpawnSmokeHost(World);
	TestNotNull(TEXT("Device host"), Device);
	if (!Device)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable =
	    NewObject<UDIVEInspectableComponent>(Device, UDIVEInspectableComponent::StaticClass(), TEXT("DIVEInspectable"));
	if (!Inspectable)
	{
		Device->Destroy();
		return false;
	}

	Device->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}

	if (!Subsystem->TryBeginSession(Device, Inspectable, FDIVESessionParams()))
	{
		AddInfo(TEXT("TryBeginSession failed — skipped Physical routing."));
		Device->Destroy();
		return true;
	}

	Subsystem->SetInteractionMode(EDIVESessionInteractionMode::Physical);

	// Physical primary is pawn GRIP only — not a catalog continuous Begin.
	const bool bBegan = Subsystem->TryBeginPawnGrabAtScreenPosition(FVector2D(100.f, 100.f), PC);
	if (bBegan)
	{
		TestTrue(TEXT("Physical begin that succeeds is pawn GRIP"), Subsystem->IsPawnPhysicalDriveActive());
		TestTrue(TEXT("Pawn GRIP reports session gesture active"), Subsystem->IsSessionGestureActive());
		Subsystem->EndSessionGesture(true);
		TestFalse(TEXT("Drive cleared after End"), Subsystem->IsSessionGestureActive());
	}
	else
	{
		TestFalse(TEXT("No drive left active after failed Physical begin"), Subsystem->IsSessionGestureActive());
		AddInfo(TEXT("Physical begin failed (no pick and/or no pawn drive)."));
	}

	Subsystem->EndSession(EDIVESessionEndReason::Forced);
	Device->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVESessionLifecycleSmokeTest, "DIVE.Session.Lifecycle", SmokeUnitTestFlags)

bool FDIVESessionLifecycleSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			UWorld *Candidate = Context.World();
			if (!Candidate)
			{
				continue;
			}
			if (Candidate->WorldType != EWorldType::Game && Candidate->WorldType != EWorldType::PIE)
			{
				continue;
			}
			if (UDIVEMonitorSession::ForUniqueLocalPlayer(Candidate))
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No Game/PIE world with a DIVE session subsystem — skipped (Editor smoke without PIE)."));
		return true;
	}

	UDIVEMonitorSession *Subsystem = UDIVEMonitorSession::ForUniqueLocalPlayer(World);
	if (!Subsystem)
	{
		AddInfo(TEXT("No DIVE session subsystem on this world — skipped."));
		return true;
	}

	if (!Subsystem->GetSessionController())
	{
		AddInfo(TEXT("No local PlayerController — skipped (Editor smoke without PIE)."));
		return true;
	}

	if (Subsystem->IsSessionActive())
	{
		AddInfo(TEXT("A DIVE session is already active — skipped to avoid clobbering PIE."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Device = World->SpawnActor<ADIVETestPhysicalDrivePawn>(
	    ADIVETestPhysicalDrivePawn::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	TestNotNull(TEXT("Spawned session-host actor"), Device);
	if (!Device)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable =
	    NewObject<UDIVEInspectableComponent>(Device, UDIVEInspectableComponent::StaticClass(), TEXT("DIVEInspectable"));
	TestNotNull(TEXT("Inspectable on session host"), Inspectable);
	if (!Inspectable)
	{
		Device->Destroy();
		return false;
	}

	Device->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}

	const bool bStarted = Subsystem->TryBeginSession(Device, Inspectable, FDIVESessionParams());
	TestTrue(TEXT("TryBeginSession"), bStarted);
	TestTrue(TEXT("Session active after begin"), Subsystem->IsSessionActive());
	TestFalse(TEXT("CanNavigateBack is false at device root"), Subsystem->CanNavigateBack());

	if (bStarted)
	{
		Subsystem->EndSession(EDIVESessionEndReason::Forced);
	}

	TestFalse(TEXT("Session inactive after end"), Subsystem->IsSessionActive());

	Device->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEDisassemblyPhase1aSmokeTest, "DIVE.Disassembly.Phase1a", SmokeUnitTestFlags)

bool FDIVEDisassemblyPhase1aSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped disassembly phase 1a."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Device = SpawnSmokeHost(World);
	TestNotNull(TEXT("Disassembly host"), Device);
	if (!Device)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable = NewObject<UDIVEInspectableComponent>(
	    Device, UDIVEInspectableComponent::StaticClass(), TEXT("DIVEInspectableDisassembly"));
	TestNotNull(TEXT("Inspectable"), Inspectable);
	if (!Inspectable)
	{
		Device->Destroy();
		return false;
	}

	Device->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}

	USphereComponent *CoverA = MakeSphereOnHost(Device, TEXT("CoverA"), 10.f);
	USphereComponent *CoverB = MakeSphereOnHost(Device, TEXT("CoverB"), 10.f);
	USphereComponent *Bolt = MakeSphereOnHost(Device, TEXT("Bolt"), 4.f);
	USphereComponent *LeftoverBolt = MakeSphereOnHost(Device, TEXT("LeftoverBolt"), 4.f);
	TestTrue(TEXT("Cover/bolt primitives"), CoverA && CoverB && Bolt && LeftoverBolt);
	if (!CoverA || !CoverB || !Bolt || !LeftoverBolt)
	{
		Device->Destroy();
		return false;
	}

	CoverA->ComponentTags.Add(TEXT("DIVE.Cover"));
	CoverB->ComponentTags.Add(TEXT("DIVE.Cover"));
	Bolt->ComponentTags.Add(TEXT("DIVE.Bolt"));
	LeftoverBolt->ComponentTags.Add(TEXT("DIVE.Bolt"));
	Bolt->AttachToComponent(CoverA, FAttachmentTransformRules::KeepWorldTransform);
	LeftoverBolt->AttachToComponent(CoverA, FAttachmentTransformRules::KeepWorldTransform);

	UDIVEThreadedDriveAction *Threaded = NewObject<UDIVEThreadedDriveAction>(Inspectable, TEXT("BoltThreaded"));
	UDIVEDemountPartAction *Demount = NewObject<UDIVEDemountPartAction>(Inspectable, TEXT("CoverDemount"));
	UDIVEPartsUnblockedCondition *Unblocked = NewObject<UDIVEPartsUnblockedCondition>(Demount, TEXT("CoverUnblocked"));
	TestTrue(TEXT("Disassembly actions"), Threaded && Demount && Unblocked);
	if (!Threaded || !Demount || !Unblocked)
	{
		Device->Destroy();
		return false;
	}

	Unblocked->Holders.MatchMode = EDIVETargetMatchMode::ComponentTag;
	Unblocked->Holders.MatchValues.Add(TEXT("DIVE.Bolt"));
	Demount->Condition = Unblocked;
	Demount->Disposition = EDIVEPartDisposition::Stash;

	FDIVEActionBinding BoltBinding;
	BoltBinding.BindingId = TEXT("Bolts");
	BoltBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	BoltBinding.Targets.MatchValues.Add(TEXT("DIVE.Bolt"));
	BoltBinding.SectionId = DIVE::kSectionStandard;
	BoltBinding.Actions.Add(Threaded);
	Inspectable->Bindings.Add(BoltBinding);

	FDIVEActionBinding CoverBinding;
	CoverBinding.BindingId = TEXT("Cover");
	CoverBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	CoverBinding.Targets.MatchValues.Add(TEXT("DIVE.Cover"));
	CoverBinding.SectionId = DIVE::kSectionStandard;
	CoverBinding.Actions.Add(Demount);
	CoverBinding.Root.MatchMode = EDIVETargetMatchMode::ComponentName;
	CoverBinding.Root.MatchValues = {CoverA->GetFName()};
	Inspectable->Bindings.Add(CoverBinding);

	const FDIVEFocusTarget CoverPick = FDIVEFocusTarget::FromPrimitive(CoverA, NAME_None);
	FDIVEActionContext CoverContext = Inspectable->MakeActionContext(CoverPick, NAME_None, FVector2D::ZeroVector,
	                                                                 FHitResult(), CoverBinding.BindingId);
	CoverContext.SourceComponent = Inspectable;
	CoverContext.DeviceHost = Device;

	TestFalse(TEXT("Holders block Demount while bolts Seated"), Demount->CanExecute(CoverContext));
	{
		const FDIVEActionDisplayState Display = Demount->GetDisplayState(CoverContext);
		TestTrue(TEXT("Blocked Demount row stays visible"), Display.bVisible);
		TestFalse(TEXT("Blocked Demount row is disabled"), Display.bEnabled);
		const FString Label = Display.DisplayName.ToString();
		TestTrue(TEXT("Blocked Demount label lists seated Holder"),
		         Label.Contains(TEXT("Bolt")) || Label.Contains(TEXT("LeftoverBolt")));
	}

	// Default Threaded Disposition Release: unscrew a full turn past TurnsToRelease.
	Threaded->Axis = EDIVEDriveAxis::Z;
	Threaded->TurnsToRelease = 1.f;
	Threaded->PitchCmPerTurn = 0.f;
	Threaded->Disposition = EDIVEPartDisposition::Release;
	TestEqual(TEXT("Threaded CDO Disposition defaults to Release"), Threaded->Disposition,
	          EDIVEPartDisposition::Release);

	FDIVEActionContext BoltContext =
	    Inspectable->MakeActionContext(FDIVEFocusTarget::FromPrimitive(Bolt, NAME_None), NAME_None,
	                                   FVector2D::ZeroVector, FHitResult(), BoltBinding.BindingId);
	BoltContext.SourceComponent = Inspectable;
	BoltContext.DeviceHost = Device;
	BoltContext.ViewRotation = FRotator::ZeroRotator;
	BoltContext.PickHit.bBlockingHit = true;
	BoltContext.PickHit.ImpactPoint = Bolt->GetComponentLocation() + FVector(10.f, 0.f, 0.f);

	Threaded->MarkInteractionActive(BoltContext);
	TestTrue(TEXT("Threaded Begin on bolt"), DIVEGeometryTests::Begin(Threaded, BoltContext));
	DIVEGeometryTests::Update(Threaded, MakeZUpPolarUpdate(0.f));
	DIVEGeometryTests::Update(Threaded, MakeZUpPolarUpdate(90.f));
	DIVEGeometryTests::Update(Threaded, MakeZUpPolarUpdate(180.f));
	DIVEGeometryTests::Update(Threaded, MakeZUpPolarUpdate(270.f));
	DIVEGeometryTests::Update(Threaded, MakeZUpPolarUpdate(360.f));
	TestTrue(TEXT("Threaded Release detaches bolt"), Bolt->GetAttachParent() == nullptr);
	TestTrue(TEXT("Threaded default Release simulates"), Bolt->IsSimulatingPhysics());
	if (Threaded->IsInteractionActive())
	{
		DIVEGeometryTests::End(Threaded, true);
	}

	// Second bolt still seats Holders — Demount still blocked.
	TestFalse(TEXT("Leftover bolt still blocks Demount"), Demount->CanExecute(CoverContext));

	// Clear leftover Holders by Release disposition on the leftover bolt directly.
	{
		TArray<UPrimitiveComponent *> LeftoverAgg;
		LeftoverAgg.Add(LeftoverBolt);
		DIVEDisassembly::ApplyDisposition(LeftoverAgg, EDIVEPartDisposition::Release);
	}
	TestTrue(TEXT("Holders open after all bolts Demounted"), Demount->CanExecute(CoverContext));

	// Payload click: Demount via CoverB (sibling) stashes both cover meshes.
	const FDIVEFocusTarget PayloadPick = FDIVEFocusTarget::FromPrimitive(CoverB, NAME_None);
	FDIVEActionContext PayloadContext = Inspectable->MakeActionContext(PayloadPick, NAME_None, FVector2D::ZeroVector,
	                                                                   FHitResult(), CoverBinding.BindingId);
	PayloadContext.SourceComponent = Inspectable;
	PayloadContext.DeviceHost = Device;

	UPrimitiveComponent *Root = DIVEDisassembly::ResolveDemountRoot(Inspectable, Demount, CoverB);
	TestEqual(TEXT("Payload pick resolves to min-depth CoverA"), Root, static_cast<UPrimitiveComponent *>(CoverA));

	TestTrue(TEXT("Demount Stash execute"), DIVEGeometryTests::Execute(Demount, PayloadContext));
	TestTrue(TEXT("CoverA Hidden after Stash"), CoverA->bHiddenInGame);
	TestTrue(TEXT("CoverB Hidden after Stash"), CoverB->bHiddenInGame);
	TestEqual(TEXT("CoverA NoCollision after Stash"), CoverA->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestTrue(TEXT("CoverA has DIVE.Stash tag"), CoverA->ComponentHasTag(DIVE::kStashComponentTag));
	TestTrue(TEXT("CoverA still alive"), IsValid(CoverA));
	TestTrue(TEXT("CoverA Demounted (no parent)"), CoverA->GetAttachParent() == nullptr);

	// Leftover independent reparent: fresh cover + bolt child, Demount without Condition.
	USphereComponent *Cover2 = MakeSphereOnHost(Device, TEXT("Cover2"), 8.f);
	USphereComponent *StuckBolt = MakeSphereOnHost(Device, TEXT("StuckBolt"), 3.f);
	TestTrue(TEXT("Cover2/StuckBolt"), Cover2 && StuckBolt);
	if (Cover2 && StuckBolt)
	{
		Cover2->ComponentTags.Add(TEXT("DIVE.Cover2"));
		StuckBolt->ComponentTags.Add(TEXT("DIVE.Bolt2"));
		StuckBolt->AttachToComponent(Cover2, FAttachmentTransformRules::KeepWorldTransform);

		USphereComponent *Gasket = MakeSphereOnHost(Device, TEXT("Gasket"), 2.f);
		TestNotNull(TEXT("Gasket payload child"), Gasket);
		if (Gasket)
		{
			Gasket->AttachToComponent(Cover2, FAttachmentTransformRules::KeepWorldTransform);
		}

		UDIVEThreadedDriveAction *StuckThreaded =
		    NewObject<UDIVEThreadedDriveAction>(Inspectable, TEXT("StuckThreaded"));
		UDIVEDemountPartAction *Cover2Demount = NewObject<UDIVEDemountPartAction>(Inspectable, TEXT("Cover2Demount"));
		Cover2Demount->Disposition = EDIVEPartDisposition::Kinematic;
		Cover2Demount->KinematicOffset = FVector(0.f, 0.f, 25.f);

		FDIVEActionBinding StuckBoltBinding;
		StuckBoltBinding.BindingId = TEXT("StuckBolts");
		StuckBoltBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
		StuckBoltBinding.Targets.MatchValues.Add(TEXT("DIVE.Bolt2"));
		StuckBoltBinding.Actions.Add(StuckThreaded);
		Inspectable->Bindings.Add(StuckBoltBinding);

		FDIVEActionBinding Cover2Binding;
		Cover2Binding.BindingId = TEXT("Cover2");
		Cover2Binding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
		Cover2Binding.Targets.MatchValues.Add(TEXT("DIVE.Cover2"));
		Cover2Binding.Actions.Add(Cover2Demount);
		Inspectable->Bindings.Add(Cover2Binding);

		FDIVEActionContext Cover2Context =
		    Inspectable->MakeActionContext(FDIVEFocusTarget::FromPrimitive(Cover2, NAME_None), NAME_None,
		                                   FVector2D::ZeroVector, FHitResult(), Cover2Binding.BindingId);
		Cover2Context.SourceComponent = Inspectable;
		Cover2Context.DeviceHost = Device;

		USceneComponent *Cover2ParentBefore = Cover2->GetAttachParent();
		const FVector Cover2Before = Cover2->GetComponentLocation();
		const FVector BoltBefore = StuckBolt->GetComponentLocation();
		const FVector GasketBefore = Gasket ? Gasket->GetComponentLocation() : FVector::ZeroVector;
		TestTrue(TEXT("Cover2 Demount with leftover bolt"), DIVEGeometryTests::Execute(Cover2Demount, Cover2Context));
		TestTrue(TEXT("Cover2 took Kinematic offset"),
		         FVector::PointsAreNear(Cover2->GetComponentLocation(), Cover2Before + Cover2Demount->KinematicOffset,
		                                0.1f));
		if (Gasket)
		{
			TestTrue(TEXT("Payload gasket rode Kinematic offset"),
			         FVector::PointsAreNear(Gasket->GetComponentLocation(),
			                                GasketBefore + Cover2Demount->KinematicOffset, 0.1f));
		}
		TestTrue(TEXT("Leftover bolt did not take cover offset"),
		         FVector::PointsAreNear(StuckBolt->GetComponentLocation(), BoltBefore, 0.1f));
		TestTrue(TEXT("Leftover bolt did not leave with cover"),
		         StuckBolt->GetAttachParent() != nullptr && StuckBolt->GetAttachParent() != Cover2);
		TestTrue(TEXT("Leftover bolt reparented to former cover parent"),
		         StuckBolt->GetAttachParent() == Cover2ParentBefore);
		TestTrue(TEXT("Leftover bolt still Seated"), DIVE::IsPrimitiveSeatedOnDevice(StuckBolt, Device));
		TestFalse(TEXT("Cover2 Demounted"), DIVE::IsPrimitiveSeatedOnDevice(Cover2, Device));
	}

	// Isolate → Stash → Clear/EndSession must not restore the cover (needs a live session).
	UDIVEMonitorSession *Session = UDIVEMonitorSession::ForUniqueLocalPlayer(World);
	TestNotNull(TEXT("Session subsystem for Isolate→Stash"), Session);
	if (!Session)
	{
		Device->Destroy();
		return false;
	}

	if (!Session->IsSessionActive())
	{
		TestTrue(TEXT("TryBeginSession for Isolate→Stash"),
		         Session->TryBeginSession(Device, Inspectable, FDIVESessionParams()));
	}

	if (!Session->IsSessionActive())
	{
		Device->Destroy();
		return false;
	}

	USphereComponent *IsolateKeep = MakeSphereOnHost(Device, TEXT("IsolateKeep"), 5.f);
	USphereComponent *IsoCover = MakeSphereOnHost(Device, TEXT("IsoCover"), 8.f);
	TestTrue(TEXT("IsolateKeep and IsoCover"), IsolateKeep && IsoCover);
	if (!IsolateKeep || !IsoCover)
	{
		Session->EndSession(EDIVESessionEndReason::Forced);
		Device->Destroy();
		return false;
	}

	IsoCover->ComponentTags.Add(TEXT("DIVE.IsoCover"));
	UDIVEDemountPartAction *IsoDemount = NewObject<UDIVEDemountPartAction>(Inspectable, TEXT("IsoCoverDemount"));
	TestNotNull(TEXT("IsoDemount"), IsoDemount);
	if (!IsoDemount)
	{
		Session->EndSession(EDIVESessionEndReason::Forced);
		Device->Destroy();
		return false;
	}

	IsoDemount->Disposition = EDIVEPartDisposition::Stash;
	FDIVEActionBinding IsoCoverBinding;
	IsoCoverBinding.BindingId = TEXT("IsoCover");
	IsoCoverBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	IsoCoverBinding.Targets.MatchValues.Add(TEXT("DIVE.IsoCover"));
	IsoCoverBinding.Actions.Add(IsoDemount);
	Inspectable->Bindings.Add(IsoCoverBinding);

	TestTrue(TEXT("Isolate another mesh first"),
	         Session->ToggleIsolationForTarget(FDIVEFocusTarget::FromPrimitive(IsolateKeep, NAME_None)));
	TestTrue(TEXT("IsoCover hidden by Isolate before Stash"), IsoCover->bHiddenInGame);
	TestFalse(TEXT("IsoCover not yet Stash-tagged"), IsoCover->ComponentHasTag(DIVE::kStashComponentTag));

	FDIVEActionContext IsoContext =
	    Inspectable->MakeActionContext(FDIVEFocusTarget::FromPrimitive(IsoCover, NAME_None), NAME_None,
	                                   FVector2D::ZeroVector, FHitResult(), IsoCoverBinding.BindingId);
	IsoContext.SourceComponent = Inspectable;
	IsoContext.DeviceHost = Device;
	TestTrue(TEXT("Stash while Isolated"), DIVEGeometryTests::Execute(IsoDemount, IsoContext));
	TestTrue(TEXT("IsoCover Stash tag after Isolated Demount"), IsoCover->ComponentHasTag(DIVE::kStashComponentTag));

	Session->ClearIsolation();
	TestTrue(TEXT("ClearIsolation does not unhide Isolated-then-Stashed cover"), IsoCover->bHiddenInGame);
	TestTrue(TEXT("Stash tag survives ClearIsolation"), IsoCover->ComponentHasTag(DIVE::kStashComponentTag));

	Session->EndSession(EDIVESessionEndReason::Forced);
	TestTrue(TEXT("EndSession does not unhide Isolated-then-Stashed cover"), IsoCover->bHiddenInGame);

	Device->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEDriveTargetSmokeTest, "DIVE.Drive.DriveTarget", SmokeUnitTestFlags)

bool FDIVEDriveTargetSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped Drive Target."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Device = SpawnSmokeHost(World);
	TestNotNull(TEXT("Drive Target host"), Device);
	if (!Device)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable = NewObject<UDIVEInspectableComponent>(
	    Device, UDIVEInspectableComponent::StaticClass(), TEXT("DIVEInspectableDriveTarget"));
	TestNotNull(TEXT("Inspectable"), Inspectable);
	if (!Inspectable)
	{
		Device->Destroy();
		return false;
	}

	Device->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}

	USphereComponent *Socket = MakeSphereOnHost(Device, TEXT("Socket"), 6.f);
	USphereComponent *Lever = MakeSphereOnHost(Device, TEXT("Lever"), 6.f);
	TestTrue(TEXT("Socket and Lever"), Socket && Lever);
	if (!Socket || !Lever)
	{
		Device->Destroy();
		return false;
	}

	Socket->ComponentTags.Add(TEXT("DIVE.Toggle"));
	Lever->ComponentTags.Add(TEXT("DIVE.Toggle"));
	Lever->ComponentTags.Add(TEXT("DIVE.Lever"));
	Socket->AttachToComponent(Device->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
	Lever->AttachToComponent(Device->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);

	UDIVERotaryDriveAction *Rotary = NewObject<UDIVERotaryDriveAction>(Inspectable, TEXT("ToggleRotary"));
	TestNotNull(TEXT("Rotary"), Rotary);
	if (!Rotary)
	{
		Device->Destroy();
		return false;
	}

	Rotary->bLimitAngle = false;
	Rotary->DegreesPerPixel = 1.f;
	Rotary->DriveTarget.MatchMode = EDIVETargetMatchMode::ComponentTag;
	Rotary->DriveTarget.MatchValues.Add(TEXT("DIVE.Lever"));

	FDIVEActionBinding Binding;
	Binding.BindingId = TEXT("Toggle");
	Binding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	Binding.Targets.MatchValues.Add(TEXT("DIVE.Toggle"));
	Binding.PrimaryActionIndex = 0;
	Binding.Actions.Add(Rotary);
	Inspectable->Bindings.Add(Binding);

	UPrimitiveComponent *Resolved = DIVEDisassembly::ResolveDriveTarget(Inspectable, Rotary->DriveTarget, Socket);
	TestEqual(TEXT("Socket hit resolves Drive Target to Lever"), Resolved, static_cast<UPrimitiveComponent *>(Lever));

	const FDIVEFocusTarget SocketPick = FDIVEFocusTarget::FromPrimitive(Socket, NAME_None);
	UDIVEDeviceAction *Primary = nullptr;
	FName TargetKey = NAME_None;
	FName BindingId = NAME_None;
	TestTrue(TEXT("TryResolvePrimaryAction with Drive Target"),
	         Inspectable->TryResolvePrimaryAction(SocketPick, Primary, TargetKey, BindingId));
	TestEqual(TEXT("Primary is Rotary"), Primary, static_cast<UDIVEDeviceAction *>(Rotary));
	TestEqual(TEXT("OutTargetKey is Lever"), TargetKey, Lever->GetFName());

	const FRotator LeverStart = Lever->GetRelativeRotation();
	const FRotator SocketStart = Socket->GetRelativeRotation();

	FDIVEActionContext Context =
	    Inspectable->MakeActionContext(SocketPick, TargetKey, FVector2D::ZeroVector, FHitResult(), BindingId);
	Context.PickHit.bBlockingHit = true;
	Context.PickHit.ImpactPoint = Socket->GetComponentLocation() + FVector(10.f, 0.f, 0.f);

	TestTrue(TEXT("ExecuteAction retargets Begin to Lever"), Inspectable->ExecuteAction(Rotary, Context));
	TestTrue(TEXT("Continuous active"), Inspectable->HasActiveInteraction());
	if (Inspectable->HasActiveInteraction())
	{
		Inspectable->UpdateActiveInteraction(MakeZUpPolarUpdate(0.f));
		Inspectable->UpdateActiveInteraction(MakeZUpPolarUpdate(-20.f));
		Inspectable->EndActiveInteraction(true);
	}

	TestTrue(TEXT("Lever rotated after socket pick"), !Lever->GetRelativeRotation().Equals(LeverStart, 0.05f));
	TestTrue(TEXT("Socket did not rotate"), Socket->GetRelativeRotation().Equals(SocketStart, 0.05f));

	// Focus still uses PickTarget (socket), not Drive Target.
	UDIVEFocusAction *Focus = NewObject<UDIVEFocusAction>(Inspectable, TEXT("FocusCheck"));
	FDIVEActionContext FocusContext =
	    Inspectable->MakeActionContext(SocketPick, NAME_None, FVector2D::ZeroVector, FHitResult(), NAME_None);
	TestEqual(TEXT("Focus PickTarget stays on socket"), FocusContext.PickTarget.Primitive.Get(),
	          static_cast<UPrimitiveComponent *>(Socket));
	TestTrue(TEXT("Focus CanExecute on socket pick"), Focus && Focus->CanExecute(FocusContext));
	(void)Focus;

	Device->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEOutlinerSmokeTest, "DIVE.Disassembly.Outliner", SmokeUnitTestFlags)

bool FDIVEOutlinerSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped outliner."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Device = SpawnSmokeHost(World);
	TestNotNull(TEXT("Outliner host"), Device);
	if (!Device)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable = NewObject<UDIVEInspectableComponent>(
	    Device, UDIVEInspectableComponent::StaticClass(), TEXT("DIVEInspectableOutliner"));
	if (!Inspectable)
	{
		Device->Destroy();
		return false;
	}

	Device->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}

	TArray<FDIVEOutlinerRow> EmptyRows;
	DIVEDisassembly::BuildOutlinerRows(Inspectable, Device, EmptyRows);
	TestEqual(TEXT("No independent nodes → empty outliner"), EmptyRows.Num(), 0);

	USphereComponent *CoverA = MakeSphereOnHost(Device, TEXT("CoverA"), 10.f);
	USphereComponent *CoverB = MakeSphereOnHost(Device, TEXT("CoverB"), 10.f);
	USphereComponent *Bolt = MakeSphereOnHost(Device, TEXT("Bolt"), 4.f);
	USphereComponent *SiblingBolt = MakeSphereOnHost(Device, TEXT("SiblingBolt"), 4.f);
	if (!CoverA || !CoverB || !Bolt || !SiblingBolt)
	{
		Device->Destroy();
		return false;
	}

	CoverA->ComponentTags.Add(TEXT("DIVE.Cover"));
	CoverB->ComponentTags.Add(TEXT("DIVE.Cover"));
	Bolt->ComponentTags.Add(TEXT("DIVE.Bolt"));
	SiblingBolt->ComponentTags.Add(TEXT("DIVE.Bolt"));
	Bolt->AttachToComponent(CoverA, FAttachmentTransformRules::KeepWorldTransform);

	TArray<FDIVEOutlinerRow> BeforeAuthRows;
	DIVEDisassembly::BuildOutlinerRows(Inspectable, Device, BeforeAuthRows);
	TestEqual(TEXT("Meshes without Threaded/Demount are not listed"), BeforeAuthRows.Num(), 0);

	UDIVEThreadedDriveAction *Threaded = NewObject<UDIVEThreadedDriveAction>(Inspectable, TEXT("BoltThreaded"));
	UDIVEDemountPartAction *Demount = NewObject<UDIVEDemountPartAction>(Inspectable, TEXT("CoverDemount"));
	UDIVEPartsUnblockedCondition *Unblocked = NewObject<UDIVEPartsUnblockedCondition>(Demount, TEXT("CoverUnblocked"));
	Unblocked->Holders.MatchMode = EDIVETargetMatchMode::ComponentTag;
	Unblocked->Holders.MatchValues.Add(TEXT("DIVE.Bolt"));
	Demount->Condition = Unblocked;
	Demount->Disposition = EDIVEPartDisposition::Stash;

	FDIVEActionBinding BoltBinding;
	BoltBinding.BindingId = TEXT("Bolts");
	BoltBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	BoltBinding.Targets.MatchValues.Add(TEXT("DIVE.Bolt"));
	BoltBinding.Actions.Add(Threaded);
	Inspectable->Bindings.Add(BoltBinding);

	FDIVEActionBinding CoverBinding;
	CoverBinding.BindingId = TEXT("Cover");
	CoverBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	CoverBinding.Targets.MatchValues.Add(TEXT("DIVE.Cover"));
	CoverBinding.Actions.Add(Demount);
	CoverBinding.Root.MatchMode = EDIVETargetMatchMode::ComponentName;
	CoverBinding.Root.MatchValues = {CoverA->GetFName()};
	Inspectable->Bindings.Add(CoverBinding);

	TestEqual(TEXT("Register completed outliner topology before mutations"), Inspectable->RegisterDevice(),
	          EDIVEActionReason::None);
	TArray<FDIVEOutlinerRow> Rows;
	DIVEDisassembly::BuildOutlinerRows(Inspectable, Device, Rows);

	int32 CoverAIndex = INDEX_NONE;
	int32 CoverBIndex = INDEX_NONE;
	int32 BoltIndex = INDEX_NONE;
	int32 SiblingBoltIndex = INDEX_NONE;
	int32 FreeHeaderIndex = INDEX_NONE;
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		if (Rows[Index].Kind == EDIVEOutlinerRowKind::SectionHeader)
		{
			FreeHeaderIndex = Index;
			continue;
		}
		if (Rows[Index].Primitive == CoverA)
		{
			CoverAIndex = Index;
		}
		else if (Rows[Index].Primitive == CoverB)
		{
			CoverBIndex = Index;
		}
		else if (Rows[Index].Primitive == Bolt)
		{
			BoltIndex = Index;
		}
		else if (Rows[Index].Primitive == SiblingBolt)
		{
			SiblingBoltIndex = Index;
		}
	}

	TestTrue(TEXT("CoverA listed"), CoverAIndex != INDEX_NONE);
	TestEqual(TEXT("Payload CoverB is not independent → not listed"), CoverBIndex, INDEX_NONE);
	TestTrue(TEXT("Bolt listed"), BoltIndex != INDEX_NONE);
	TestTrue(TEXT("Sibling bolt listed"), SiblingBoltIndex != INDEX_NONE);
	TestEqual(TEXT("No Free section while all linked and seated"), FreeHeaderIndex, INDEX_NONE);
	if (CoverAIndex != INDEX_NONE)
	{
		TestEqual(TEXT("CoverA is a Holders tree root"), Rows[CoverAIndex].Indent, 0);
		TestEqual(TEXT("CoverA Blocked while bolts Seated"), Rows[CoverAIndex].Status,
		          EDIVEOutlinerPartStatus::Blocked);
	}
	if (BoltIndex != INDEX_NONE && CoverAIndex != INDEX_NONE)
	{
		TestTrue(TEXT("Bolt nests under cover by Holders (not only attach)"),
		         Rows[BoltIndex].Indent > Rows[CoverAIndex].Indent);
	}
	if (SiblingBoltIndex != INDEX_NONE && CoverAIndex != INDEX_NONE)
	{
		TestTrue(TEXT("Sibling bolt nests under cover by Holders"),
		         Rows[SiblingBoltIndex].Indent > Rows[CoverAIndex].Indent);
	}

	TArray<UPrimitiveComponent *> BoltAgg;
	BoltAgg.Add(Bolt);
	Inspectable->GetRuntimeState()->FindInstallation(Bolt)->bDemounted = true;
	DIVEDisassembly::ApplyDisposition(BoltAgg, EDIVEPartDisposition::Release);
	TArray<UPrimitiveComponent *> SiblingAgg;
	SiblingAgg.Add(SiblingBolt);
	Inspectable->GetRuntimeState()->FindInstallation(SiblingBolt)->bDemounted = true;
	Inspectable->GetRuntimeState()->NotifyStateChanged();
	DIVEDisassembly::ApplyDisposition(SiblingAgg, EDIVEPartDisposition::Release);

	Rows.Reset();
	DIVEDisassembly::BuildOutlinerRows(Inspectable, Device, Rows);

	bool bFoundFreeAfterRelease = false;
	bool bBoltInFree = false;
	bool bSiblingInFree = false;
	bool bCoverStillTree = false;
	for (const FDIVEOutlinerRow &Row : Rows)
	{
		if (Row.Kind == EDIVEOutlinerRowKind::SectionHeader)
		{
			bFoundFreeAfterRelease = Row.DisplayName.EqualTo(NSLOCTEXT("DIVE", "OutlinerFreeSection", "Свободные"));
			continue;
		}
		if (Row.Primitive == Bolt && Row.Status == EDIVEOutlinerPartStatus::Demounted)
		{
			bBoltInFree = true;
		}
		if (Row.Primitive == SiblingBolt && Row.Status == EDIVEOutlinerPartStatus::Demounted)
		{
			bSiblingInFree = true;
		}
		if (Row.Primitive == CoverA && Row.Indent == 0 && Row.Status == EDIVEOutlinerPartStatus::Seated)
		{
			bCoverStillTree = true;
		}
	}
	TestTrue(TEXT("Free section after bolt Release"), bFoundFreeAfterRelease);
	TestTrue(TEXT("Released bolt in Free"), bBoltInFree);
	TestTrue(TEXT("Released sibling bolt in Free"), bSiblingInFree);
	TestTrue(TEXT("Seated cover remains tree root after bolts Free"), bCoverStillTree);

	FDIVEActionContext CoverContext =
	    Inspectable->MakeActionContext(FDIVEFocusTarget::FromPrimitive(CoverB, NAME_None), NAME_None,
	                                   FVector2D::ZeroVector, FHitResult(), CoverBinding.BindingId);
	CoverContext.SourceComponent = Inspectable;
	CoverContext.DeviceHost = Device;
	TestTrue(TEXT("Demount Stash after bolts"), DIVEGeometryTests::Execute(Demount, CoverContext));

	Rows.Reset();
	DIVEDisassembly::BuildOutlinerRows(Inspectable, Device, Rows);

	bool bFoundFree = false;
	bool bFoundStashedCover = false;
	bool bStashSkippedFocus = false;
	for (const FDIVEOutlinerRow &Row : Rows)
	{
		if (Row.Kind == EDIVEOutlinerRowKind::SectionHeader)
		{
			bFoundFree = true;
		}
		if (Row.Primitive == CoverA)
		{
			bFoundStashedCover = Row.bStashed && Row.Status == EDIVEOutlinerPartStatus::Demounted;
			bStashSkippedFocus = Row.bStashed;
		}
	}

	TestTrue(TEXT("Free section after Stash"), bFoundFree);
	TestTrue(TEXT("Stashed cover listed in Free without pick filter"), bFoundStashedCover);
	TestTrue(TEXT("Stash row marks bStashed (no Focus)"), bStashSkippedFocus);

	TArray<FDIVEContextMenuEntry> MenuEntries;
	Inspectable->AppendConfiguredContextMenuEntries(FDIVEFocusTarget::FromPrimitive(CoverA, NAME_None), MenuEntries);
	TestTrue(TEXT("RMB menu on Stash has entries"), MenuEntries.Num() > 0);

	Device->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEInstallPartSmokeTest, "DIVE.Disassembly.Install", SmokeUnitTestFlags)

bool FDIVEInstallPartSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			if (UWorld *Candidate = Context.World())
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No live Engine world — skipped Install."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Device = SpawnSmokeHost(World);
	TestNotNull(TEXT("Install host"), Device);
	if (!Device)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable = NewObject<UDIVEInspectableComponent>(
	    Device, UDIVEInspectableComponent::StaticClass(), TEXT("DIVEInspectableInstall"));
	if (!Inspectable)
	{
		Device->Destroy();
		return false;
	}

	Device->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}

	USphereComponent *Cover = MakeSphereOnHost(Device, TEXT("InstallCover"), 10.f);
	USphereComponent *Bolt = MakeSphereOnHost(Device, TEXT("InstallBolt"), 4.f);
	TestTrue(TEXT("Install cover/bolt"), Cover && Bolt);
	if (!Cover || !Bolt)
	{
		Device->Destroy();
		return false;
	}

	Cover->ComponentTags.Add(TEXT("DIVE.Cover"));
	Bolt->ComponentTags.Add(TEXT("DIVE.Bolt"));
	Bolt->AttachToComponent(Device->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
	USceneComponent *CoverParent = Cover->GetAttachParent();
	const FTransform CoverRelBefore = Cover->GetRelativeTransform();
	const ECollisionEnabled::Type CoverCollisionBefore = Cover->GetCollisionEnabled();
	const bool CoverHiddenBefore = Cover->bHiddenInGame;

	UDIVEThreadedDriveAction *Threaded = NewObject<UDIVEThreadedDriveAction>(Inspectable, TEXT("InstallBoltThreaded"));
	UDIVEInstallPartAction *BoltInstall = NewObject<UDIVEInstallPartAction>(Inspectable, TEXT("InstallBoltAction"));
	UDIVEDemountPartAction *Demount = NewObject<UDIVEDemountPartAction>(Inspectable, TEXT("InstallCoverDemount"));
	UDIVEInstallPartAction *CoverInstall = NewObject<UDIVEInstallPartAction>(Inspectable, TEXT("InstallCoverAction"));
	UDIVEPartsUnblockedCondition *Unblocked =
	    NewObject<UDIVEPartsUnblockedCondition>(Demount, TEXT("InstallCoverUnblocked"));
	TestTrue(TEXT("Install actions"), Threaded && BoltInstall && Demount && CoverInstall && Unblocked);
	if (!Threaded || !BoltInstall || !Demount || !CoverInstall || !Unblocked)
	{
		Device->Destroy();
		return false;
	}

	Unblocked->Holders.MatchMode = EDIVETargetMatchMode::ComponentTag;
	Unblocked->Holders.MatchValues.Add(TEXT("DIVE.Bolt"));
	Demount->Condition = Unblocked;
	Demount->Disposition = EDIVEPartDisposition::Stash;

	FDIVEActionBinding BoltBinding;
	BoltBinding.BindingId = TEXT("InstallBolts");
	BoltBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	BoltBinding.Targets.MatchValues.Add(TEXT("DIVE.Bolt"));
	BoltBinding.Actions.Add(Threaded);
	BoltBinding.Actions.Add(BoltInstall);
	Inspectable->Bindings.Add(BoltBinding);

	FDIVEActionBinding CoverBinding;
	CoverBinding.BindingId = TEXT("InstallCover");
	CoverBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	CoverBinding.Targets.MatchValues.Add(TEXT("DIVE.Cover"));
	CoverBinding.Actions.Add(Demount);
	CoverBinding.Actions.Add(CoverInstall);
	CoverBinding.Root.MatchMode = EDIVETargetMatchMode::ComponentName;
	CoverBinding.Root.MatchValues = {Cover->GetFName()};
	Inspectable->Bindings.Add(CoverBinding);

	FDIVEActionContext CoverContext =
	    Inspectable->MakeActionContext(FDIVEFocusTarget::FromPrimitive(Cover, NAME_None), NAME_None,
	                                   FVector2D::ZeroVector, FHitResult(), CoverBinding.BindingId);
	CoverContext.SourceComponent = Inspectable;
	CoverContext.DeviceHost = Device;

	FDIVEActionContext BoltContext =
	    Inspectable->MakeActionContext(FDIVEFocusTarget::FromPrimitive(Bolt, NAME_None), NAME_None,
	                                   FVector2D::ZeroVector, FHitResult(), BoltBinding.BindingId);
	BoltContext.SourceComponent = Inspectable;
	BoltContext.DeviceHost = Device;
	BoltContext.ViewRotation = FRotator::ZeroRotator;
	BoltContext.PickHit.bBlockingHit = true;
	BoltContext.PickHit.ImpactPoint = Bolt->GetComponentLocation() + FVector(10.f, 0.f, 0.f);

	TestFalse(TEXT("Install hidden while cover Seated"), CoverInstall->GetDisplayState(CoverContext).bVisible);
	TestTrue(TEXT("Demount visible while cover Seated"), Demount->GetDisplayState(CoverContext).bVisible);

	// Threaded Release → Install seats the bolt without Simulate.
	Threaded->Axis = EDIVEDriveAxis::Z;
	Threaded->TurnsToRelease = 1.f;
	Threaded->PitchCmPerTurn = 0.f;
	Threaded->Disposition = EDIVEPartDisposition::Release;
	USceneComponent *BoltParentBefore = Bolt->GetAttachParent();
	const FTransform BoltRelBefore = Bolt->GetRelativeTransform();

	Threaded->MarkInteractionActive(BoltContext);
	TestTrue(TEXT("Threaded Begin for Install smoke"), DIVEGeometryTests::Begin(Threaded, BoltContext));
	DIVEGeometryTests::Update(Threaded, MakeZUpPolarUpdate(0.f));
	DIVEGeometryTests::Update(Threaded, MakeZUpPolarUpdate(90.f));
	DIVEGeometryTests::Update(Threaded, MakeZUpPolarUpdate(180.f));
	DIVEGeometryTests::Update(Threaded, MakeZUpPolarUpdate(270.f));
	DIVEGeometryTests::Update(Threaded, MakeZUpPolarUpdate(360.f));
	TestTrue(TEXT("Bolt Demounted after Threaded"), Bolt->GetAttachParent() == nullptr);
	TestTrue(TEXT("Bolt simulating after Release"), Bolt->IsSimulatingPhysics());
	if (Threaded->IsInteractionActive())
	{
		DIVEGeometryTests::End(Threaded, true);
	}

	TestTrue(TEXT("Bolt Install visible while Demounted"), BoltInstall->GetDisplayState(BoltContext).bVisible);
	TestTrue(TEXT("Bolt Install CanExecute"), BoltInstall->CanExecute(BoltContext));
	TestTrue(TEXT("Bolt Install execute"), DIVEGeometryTests::Execute(BoltInstall, BoltContext));
	TestEqual(TEXT("Bolt reattached to former parent"), Bolt->GetAttachParent(), BoltParentBefore);
	TestTrue(TEXT("Bolt relative transform restored"), Bolt->GetRelativeTransform().Equals(BoltRelBefore, 0.01f));
	TestFalse(TEXT("Bolt not simulating after Install"), Bolt->IsSimulatingPhysics());
	TestTrue(TEXT("Bolt Seated after Install"), DIVE::IsPrimitiveSeatedOnDevice(Bolt, Device));

	// Release bolt again so cover can Stash, then Install cover.
	{
		TArray<UPrimitiveComponent *> BoltAgg;
		BoltAgg.Add(Bolt);
		FDIVEPartInstallation *BoltRecord = Inspectable->GetRuntimeState()->FindInstallation(Bolt);
		if (!TestNotNull(TEXT("Device retains installed bolt record"), BoltRecord))
			return false;
		BoltRecord->bDemounted = true;
		DIVEDisassembly::ApplyDisposition(BoltAgg, EDIVEPartDisposition::Release);
	}
	TestTrue(TEXT("Cover Demount after bolts gone"), DIVEGeometryTests::Execute(Demount, CoverContext));
	TestTrue(TEXT("Cover Hidden after Stash"), Cover->bHiddenInGame);
	TestTrue(TEXT("Cover Stash tag"), Cover->ComponentHasTag(DIVE::kStashComponentTag));
	TestFalse(TEXT("Demount hidden while Demounted"), Demount->GetDisplayState(CoverContext).bVisible);
	TestTrue(TEXT("Install visible while Demounted"), CoverInstall->GetDisplayState(CoverContext).bVisible);

	TestTrue(TEXT("Cover Install execute"), DIVEGeometryTests::Execute(CoverInstall, CoverContext));
	TestEqual(TEXT("Cover reattached to former parent"), Cover->GetAttachParent(), CoverParent);
	TestTrue(TEXT("Cover relative transform restored"), Cover->GetRelativeTransform().Equals(CoverRelBefore, 0.01f));
	TestEqual(TEXT("Install preserves authored cover visibility"), bool(Cover->bHiddenInGame), CoverHiddenBefore);
	TestFalse(TEXT("Cover Stash tag cleared"), Cover->ComponentHasTag(DIVE::kStashComponentTag));
	TestEqual(TEXT("Cover collision restored"), Cover->GetCollisionEnabled(), CoverCollisionBefore);
	TestTrue(TEXT("Cover Seated after Install"), DIVE::IsPrimitiveSeatedOnDevice(Cover, Device));

	// Re-seat bolt so Holders block Demount again.
	TestTrue(TEXT("Reinstall bolt for Holders"), DIVEGeometryTests::Execute(BoltInstall, BoltContext));
	TestFalse(TEXT("Demount blocked again after bolt Install"), Demount->CanExecute(CoverContext));
	TestTrue(TEXT("Blocked Demount still visible"), Demount->GetDisplayState(CoverContext).bVisible);
	TestFalse(TEXT("Install hidden after cover Seated"), CoverInstall->GetDisplayState(CoverContext).bVisible);

	Device->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEQoLOutlinerRevisionSmokeTest, "DIVE.QoL.OutlinerRevisionAndStashInstall",
                                 SmokeUnitTestFlags)

bool FDIVEQoLOutlinerRevisionSmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			UWorld *Candidate = Context.World();
			if (Candidate &&
			    (Candidate->WorldType == EWorldType::Editor || Candidate->WorldType == EWorldType::EditorPreview ||
			     Candidate->WorldType == EWorldType::PIE || Candidate->WorldType == EWorldType::Game))
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No world — skipped."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Device = SpawnSmokeHost(World);
	TestNotNull(TEXT("QoL host"), Device);
	if (!Device)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable =
	    NewObject<UDIVEInspectableComponent>(Device, UDIVEInspectableComponent::StaticClass(), TEXT("QoLInspectable"));
	Device->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}

	USphereComponent *Cover = MakeSphereOnHost(Device, TEXT("QoLCover"), 10.f);
	USphereComponent *Bolt = MakeSphereOnHost(Device, TEXT("QoLBolt"), 4.f);
	TestTrue(TEXT("QoL primitives"), Cover && Bolt);
	if (!Cover || !Bolt)
	{
		Device->Destroy();
		return false;
	}

	Cover->ComponentTags.Add(TEXT("DIVE.Cover"));
	Bolt->ComponentTags.Add(TEXT("DIVE.Bolt"));
	Bolt->AttachToComponent(Cover, FAttachmentTransformRules::KeepWorldTransform);

	UDIVEDemountPartAction *Demount = NewObject<UDIVEDemountPartAction>(Inspectable, TEXT("QoLDemount"));
	UDIVEInstallPartAction *Install = NewObject<UDIVEInstallPartAction>(Inspectable, TEXT("QoLInstall"));
	UDIVEInstallPartAction *ForeignInstall = NewObject<UDIVEInstallPartAction>(Inspectable, TEXT("QoLForeignInstall"));
	TestTrue(TEXT("QoL actions"), Demount && Install && ForeignInstall);
	if (!Demount || !Install || !ForeignInstall)
	{
		Device->Destroy();
		return false;
	}

	Demount->Disposition = EDIVEPartDisposition::Stash;

	FDIVEActionBinding CoverBinding;
	CoverBinding.BindingId = TEXT("QoLCover");
	CoverBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	CoverBinding.Targets.MatchValues.Add(TEXT("DIVE.Cover"));
	CoverBinding.Actions.Add(Demount);
	CoverBinding.Actions.Add(Install);
	CoverBinding.Root.MatchMode = EDIVETargetMatchMode::ComponentName;
	CoverBinding.Root.MatchValues = {Cover->GetFName()};
	Inspectable->Bindings.Add(CoverBinding);

	FDIVEActionBinding ForeignBinding;
	ForeignBinding.BindingId = TEXT("QoLForeign");
	ForeignBinding.Targets.MatchMode = EDIVETargetMatchMode::ComponentTag;
	ForeignBinding.Targets.MatchValues.Add(TEXT("DIVE.Bolt"));
	ForeignBinding.Actions.Add(ForeignInstall);
	Inspectable->Bindings.Add(ForeignBinding);

	const uint64 RevisionBefore = Inspectable->GetRuntimeState()->GetPresentationRevision();
	TArray<UPrimitiveComponent *> Aggregate;
	Aggregate.Add(Cover);
	FDIVEPartInstallation *CoverRecord =
	    Inspectable->GetRuntimeState()->CaptureInstallation(Cover, TEXT("QoLCover"), Aggregate);
	if (!TestNotNull(TEXT("Device owns cover installation"), CoverRecord))
		return false;
	CoverRecord->bDemounted = true;
	DIVEDisassembly::ApplyDisposition(Aggregate, EDIVEPartDisposition::Stash, FVector::ZeroVector);
	TestTrue(TEXT("Outliner revision bumps on Disposition"),
	         Inspectable->GetRuntimeState()->GetPresentationRevision() > RevisionBefore);

	const FDIVEFocusTarget CoverPick = FDIVEFocusTarget::FromPrimitive(Cover, NAME_None);
	TArray<const FDIVEActionBinding *> Matched;
	Inspectable->GatherMatchingBindings(CoverPick, Matched);

	UDIVEInstallPartAction *FoundInstall = nullptr;
	FName FoundBindingId = NAME_None;
	for (const FDIVEActionBinding *Binding : Matched)
	{
		if (!Binding)
		{
			continue;
		}
		for (UDIVEDeviceAction *Action : Binding->Actions)
		{
			if (UDIVEInstallPartAction *Candidate = Cast<UDIVEInstallPartAction>(Action))
			{
				FoundInstall = Candidate;
				FoundBindingId = Binding->BindingId;
				break;
			}
		}
		if (FoundInstall)
		{
			break;
		}
	}

	TestEqual(TEXT("Stash Install resolves on same Cover binding"), FoundInstall, Install);
	TestEqual(TEXT("Stash Install BindingId is Cover"), FoundBindingId, FName(TEXT("QoLCover")));
	TestNotEqual(TEXT("Stash Install is not the foreign Bolt binding action"), FoundInstall, ForeignInstall);

	FDIVEActionContext CoverContext = Inspectable->MakeActionContext(
	    CoverPick, Cover->GetFName(), FVector2D::ZeroVector, FHitResult(), CoverBinding.BindingId);
	CoverContext.SourceComponent = Inspectable;
	CoverContext.DeviceHost = Device;
	TestTrue(TEXT("Same-binding Install CanExecute while Stashed"), Install->CanExecute(CoverContext));

	const uint64 RevisionAfterStash = Inspectable->GetRuntimeState()->GetPresentationRevision();
	TestTrue(TEXT("Install execute"), DIVEGeometryTests::Execute(Install, CoverContext));
	TestTrue(TEXT("Outliner revision bumps on Install"),
	         Inspectable->GetRuntimeState()->GetPresentationRevision() > RevisionAfterStash);

	TestTrue(TEXT("Cover Seated after Install"), DIVE::IsPrimitiveSeatedOnDevice(Cover, Device));
	TestFalse(TEXT("Install hidden while Seated"), Install->GetDisplayState(CoverContext).bVisible);

	Device->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVESessionWidgetPointerNoPrimarySmokeTest, "DIVE.Session.WidgetPointerNoPrimary",
                                 SmokeUnitTestFlags)

bool FDIVESessionWidgetPointerNoPrimarySmokeTest::RunTest(const FString &Parameters)
{
	(void)Parameters;

	UWorld *World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
		{
			UWorld *Candidate = Context.World();
			if (!Candidate)
			{
				continue;
			}
			if (Candidate->WorldType != EWorldType::Game && Candidate->WorldType != EWorldType::PIE)
			{
				continue;
			}
			if (UDIVEMonitorSession::ForUniqueLocalPlayer(Candidate))
			{
				World = Candidate;
				break;
			}
		}
	}

	if (!World)
	{
		AddInfo(TEXT("No Game/PIE world with a DIVE session subsystem — skipped (Editor smoke without PIE)."));
		return true;
	}

	UDIVEMonitorSession *Subsystem = UDIVEMonitorSession::ForUniqueLocalPlayer(World);
	if (!Subsystem)
	{
		AddInfo(TEXT("No DIVE session subsystem — skipped."));
		return true;
	}

	APlayerController *PlayerController = Subsystem->GetSessionController();
	if (!PlayerController)
	{
		AddInfo(TEXT("No local PlayerController — skipped (Editor smoke without PIE)."));
		return true;
	}

	if (Subsystem->IsSessionActive())
	{
		AddInfo(TEXT("A DIVE session is already active — skipped to avoid clobbering PIE."));
		return true;
	}

	ADIVETestPhysicalDrivePawn *Device = SpawnSmokeHost(World);
	TestNotNull(TEXT("Widget panel host"), Device);
	if (!Device)
	{
		return false;
	}

	UDIVEInspectableComponent *Inspectable = NewObject<UDIVEInspectableComponent>(
	    Device, UDIVEInspectableComponent::StaticClass(), TEXT("WidgetInspectable"));
	Device->AddInstanceComponent(Inspectable);
	if (!Inspectable->IsRegistered())
	{
		Inspectable->RegisterComponent();
		Inspectable->UnregisterDevice(); // Procedural fixture authors topology before its runtime registration.
	}

	UDIVETestWidgetPanel *Panel = NewObject<UDIVETestWidgetPanel>(Device, TEXT("DevicePanel"));
	TestNotNull(TEXT("WidgetComponent panel"), Panel);
	if (!Panel)
	{
		Device->Destroy();
		return false;
	}

	if (USceneComponent *Root = Device->GetRootComponent())
	{
		Panel->SetupAttachment(Root);
	}
	else
	{
		Device->SetRootComponent(Panel);
	}
	Panel->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Panel->SetCollisionResponseToAllChannels(ECR_Ignore);
	Panel->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Panel->SetDrawSize(FVector2D(200.f, 100.f));
	Device->AddInstanceComponent(Panel);
	if (!Panel->IsRegistered())
	{
		Panel->RegisterComponent();
	}

	auto *Buttons = CreateWidget<UDIVETestTwoButtonWidget>(PlayerController);
	Panel->SetWidget(Buttons);
	Panel->SetTickWhenOffscreen(true);
	Panel->RenderForTest();

	UDIVENotifyAction *Notify = NewObject<UDIVENotifyAction>(Inspectable, TEXT("PanelNotifyPrimary"));
	TestNotNull(TEXT("Notify primary"), Notify);
	if (!Notify)
	{
		Device->Destroy();
		return false;
	}

	FDIVEActionBinding PanelBinding;
	PanelBinding.BindingId = TEXT("PanelPrimary");
	PanelBinding.Targets.MatchMode = EDIVETargetMatchMode::AnyPrimitive;
	PanelBinding.PrimaryActionIndex = 0;
	PanelBinding.Actions.Add(Notify);
	Inspectable->Bindings.Add(PanelBinding);

	UDIVETestActionValueSink *ExecSink = NewObject<UDIVETestActionValueSink>(GetTransientPackage());
	TestNotNull(TEXT("Exec sink"), ExecSink);
	if (ExecSink)
	{
		Inspectable->OnActionExecuted.AddDynamic(ExecSink, &UDIVETestActionValueSink::HandleExecuted);
	}

	const bool bStarted = Subsystem->TryBeginSession(Device, Inspectable, FDIVESessionParams());
	TestTrue(TEXT("TryBeginSession for widget panel"), bStarted);
	if (!bStarted)
	{
		Device->Destroy();
		return false;
	}

	ADIVECameraRig *CameraRig = Subsystem->GetActiveCameraRig();
	TestNotNull(TEXT("Camera rig for widget pointer"), CameraRig);
	if (CameraRig)
	{
		CameraRig->SetActorLocation(FVector(-200.f, 0.f, 0.f));
		CameraRig->SetActorRotation(FRotator::ZeroRotator);
		Panel->SetWorldLocation(FVector::ZeroVector);
	}
	// This synchronous test changes the view target and rig pose within one frame.
	// Refresh the camera cache before projection/deprojection instead of using the prior view.
	if (PlayerController && PlayerController->PlayerCameraManager)
	{
		PlayerController->PlayerCameraManager->UpdateCamera(0.f);
	}

	FVector2D ScreenPosition = FVector2D::ZeroVector;
	bool bProjected = false;
	if (PlayerController)
	{
		bProjected = PlayerController->ProjectWorldLocationToScreen(Panel->GetComponentLocation(), ScreenPosition);
	}
	TestTrue(TEXT("Panel projects to screen"), bProjected);

	FDIVEFocusTarget PickTarget;
	const bool bPicked = Subsystem->ResolvePickAtScreenPosition(ScreenPosition, PlayerController, PickTarget);
	const bool bHitWidget = bPicked && PickTarget.Kind == EDIVEFocusKind::Primitive && PickTarget.Primitive &&
	                        PickTarget.Primitive->IsA(UWidgetComponent::StaticClass());
	TestTrue(TEXT("Pick must hit the authored WidgetComponent; no skipped assertion"), bHitWidget);
	if (bHitWidget)
	{
		Subsystem->ExecutePrimaryActionAtScreenPosition(ScreenPosition, PlayerController);
		TestEqual(TEXT("Catalog Notify OnExecuted must not fire for WidgetComponent pick"),
		          ExecSink ? ExecSink->ExecutedCount : -1, 0);
	}

	Subsystem->ReleaseWidgetPointer();
	Buttons->LeftPresses = Buttons->RightPresses = Buttons->Releases = 0;
	// Same world point/cursor: moving the panel changes which real Slate button is under it.
	Panel->RenderForTest();
	const FVector ButtonPoint(0.f, 50.f, 0.f);
	PlayerController->ProjectWorldLocationToScreen(ButtonPoint, ScreenPosition);
	TestTrue(TEXT("Left button press routed"),
	         Subsystem->ExecutePrimaryActionAtScreenPosition(ScreenPosition, PlayerController));
	Subsystem->ReleaseWidgetPointer();
	TestEqual(TEXT("First real button pressed"), Buttons->LeftPresses, 1);
	TestEqual(TEXT("Other button untouched"), Buttons->RightPresses, 0);
	Panel->SetWorldLocation(FVector(0.f, 100.f, 0.f));
	TestTrue(TEXT("Moved panel press routed in same frame"),
	         Subsystem->ExecutePrimaryActionAtScreenPosition(ScreenPosition, PlayerController));
	Subsystem->SetInteractionMode(EDIVESessionInteractionMode::Physical);
	TestEqual(TEXT("Fresh Slate path reaches second real button"), Buttons->RightPresses, 1);
	TestEqual(TEXT("Mode switch releases second press"), Buttons->Releases, 2);

	if (ExecSink)
	{
		const FDIVEActionContext Control =
		    Inspectable->MakeActionContext(FDIVEFocusTarget::FromPrimitive(Panel, NAME_None), Panel->GetFName(),
		                                   ScreenPosition, FHitResult(), PanelBinding.BindingId);
		TestTrue(TEXT("Control Notify execution is observable"), Inspectable->ExecuteAction(Notify, Control));
		TestEqual(TEXT("Observer sees real execution; the previous zero was not a dead template delegate"),
		          ExecSink->ExecutedCount, 1);
		Inspectable->OnActionExecuted.RemoveDynamic(ExecSink, &UDIVETestActionValueSink::HandleExecuted);
	}

	Subsystem->SetInteractionMode(EDIVESessionInteractionMode::Interact);
	Buttons->DuringPress = [&] {
		Subsystem->SetInteractionMode(EDIVESessionInteractionMode::Physical);
		TestEqual(TEXT("Mode change waits for Slate reply"), Subsystem->GetInteractionMode(),
		          EDIVESessionInteractionMode::Interact);
	};
	TestTrue(TEXT("Button may request mode change"),
	         Subsystem->ExecutePrimaryActionAtScreenPosition(ScreenPosition, PlayerController));
	TestFalse(TEXT("Mode callback releases capture after Slate reply"), Subsystem->HasWidgetPointerCapture());
	Subsystem->SetInteractionMode(EDIVESessionInteractionMode::Interact);
	Buttons->DuringPress = [&] {
		Subsystem->EndSession();
		TestTrue(TEXT("Close waits for Slate reply"), Subsystem->IsSessionActive());
	};
	TestTrue(TEXT("Button may request EndSession"),
	         Subsystem->ExecutePrimaryActionAtScreenPosition(ScreenPosition, PlayerController));
	TestFalse(TEXT("Close callback completes after dispatch"), Subsystem->IsSessionActive());
	TestFalse(TEXT("Close callback leaves no widget capture"), Subsystem->HasWidgetPointerCapture());
	Buttons->DuringPress = nullptr;
	TestTrue(TEXT("Reopen after button callback"),
	         Subsystem->TryBeginSession(Device, Inspectable, FDIVESessionParams()));
	Subsystem->GetActiveCameraRig()->SetActorLocation(FVector(-200.f, 0.f, 0.f));
	Subsystem->GetActiveCameraRig()->SetActorRotation(FRotator::ZeroRotator);
	PlayerController->PlayerCameraManager->UpdateCamera(0.f);
	PlayerController->ProjectWorldLocationToScreen(ButtonPoint, ScreenPosition);
	// A fresh Slate button guarantees an enter event rather than an already-hovered path.
	Buttons = CreateWidget<UDIVETestTwoButtonWidget>(PlayerController);
	Panel->SetWidget(Buttons);
	Panel->RenderForTest();
	const int32 BeforeHoverPresses = Buttons->LeftPresses + Buttons->RightPresses;
	Buttons->DuringHover = [&] { Subsystem->EndSession(); };
	TestTrue(TEXT("Hover callback consumes input before press"),
	         Subsystem->ExecutePrimaryActionAtScreenPosition(ScreenPosition, PlayerController));
	TestFalse(TEXT("Hover callback closes session safely"), Subsystem->IsSessionActive());
	TestEqual(TEXT("Closed hover target receives no press"), Buttons->LeftPresses + Buttons->RightPresses,
	          BeforeHoverPresses);
	Buttons->DuringHover = nullptr;
	TestTrue(TEXT("Reopen after hover callback"),
	         Subsystem->TryBeginSession(Device, Inspectable, FDIVESessionParams()));
	Subsystem->GetActiveCameraRig()->SetActorLocation(FVector(-200.f, 0.f, 0.f));
	Subsystem->GetActiveCameraRig()->SetActorRotation(FRotator::ZeroRotator);
	PlayerController->PlayerCameraManager->UpdateCamera(0.f);
	PlayerController->ProjectWorldLocationToScreen(ButtonPoint, ScreenPosition);
	TestTrue(TEXT("Press before widget target destruction"),
	         Subsystem->ExecutePrimaryActionAtScreenPosition(ScreenPosition, PlayerController));
	TestTrue(TEXT("Presenter owns live widget capture"), Subsystem->HasWidgetPointerCapture());
	Panel->DestroyComponent();
	Subsystem->UpdatePickHover(ScreenPosition, PlayerController);
	TestFalse(TEXT("Widget target loss releases capture"), Subsystem->HasWidgetPointerCapture());
	Subsystem->EndSession(EDIVESessionEndReason::UserExit);
	Device->Destroy();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
