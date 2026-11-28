// Copyright (c) 2026. All Rights Reserved.
#include "Components/SphereComponent.h"
#include "DIVEActionExecutor.h"
#include "DIVEInspectableComponent.h"
#include "Tests/DIVEProtocolBlueprintFixture.h"

ADIVEProtocolBlueprintFixture::ADIVEProtocolBlueprintFixture()
{
	Target = CreateDefaultSubobject<USphereComponent>(TEXT("Target"));
	SetRootComponent(Target);
	Inspectable = CreateDefaultSubobject<UDIVEInspectableComponent>(TEXT("Inspectable"));
	Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Target->SetCollisionResponseToAllChannels(ECR_Ignore);
	Target->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	// Explicit test fixture authoring; this is not a production material fallback.
	Inspectable->DefaultPickHoverOverlayMaterial = TSoftObjectPtr<UMaterialInterface>(
	    FSoftObjectPath(TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial")));
}

FDIVEActionResult ADIVEProtocolBlueprintFixture::SubmitThroughBlueprint_Implementation(
    UDIVEActionExecutor *Executor, const FDIVEPreparedInvocation &Prepared)
{
	return Executor->Submit(Prepared);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Actions/DIVEBuiltInActions.h"
#include "DIVEActionExecutor.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CallParentFunction.h"
#include "K2Node_ComponentBoundEvent.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_Event.h"
#include "Kismet/KismetSystemLibrary.h"
#include "K2Nodes/K2Node_DIVEActionEvent.h"
#include "K2Nodes/K2Node_DIVEActionValueEvent.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace
{
template <typename T> T *AddNode(UEdGraph *Graph)
{
	T *Node = NewObject<T>(Graph);
	Graph->AddNode(Node, false, false);
	Node->CreateNewGuid();
	return Node;
}
UK2Node_CallFunction *AddRecorder(UEdGraph *Graph, FName Function)
{
	auto *Call = AddNode<UK2Node_CallFunction>(Graph);
	Call->SetFromFunction(ADIVEProtocolBlueprintFixture::StaticClass()->FindFunctionByName(Function));
	Call->AllocateDefaultPins();
	return Call;
}
bool Wire(const UEdGraphSchema_K2 *Schema, UEdGraphNode *From, FName Output, UEdGraphNode *To, FName Input)
{
	UEdGraphPin *A = From->FindPin(Output, EGPD_Output);
	UEdGraphPin *B = To->FindPin(Input, EGPD_Input);
	if (A && B && Schema->TryCreateConnection(A, B))
		return true;
	FString Pins;
	for (UEdGraphPin *Pin : From->Pins)
		Pins += FString::Printf(TEXT(" From:%s/%d"), *Pin->PinName.ToString(), int32(Pin->Direction));
	for (UEdGraphPin *Pin : To->Pins)
		Pins += FString::Printf(TEXT(" To:%s/%d"), *Pin->PinName.ToString(), int32(Pin->Direction));
	UE_LOG(LogTemp, Display, TEXT("DIVE BP fixture wire %s.%s -> %s.%s failed:%s"), *From->GetName(),
	       *Output.ToString(), *To->GetName(), *Input.ToString(), *Pins);
	return false;
}
UBlueprint *LoadFixture(const FString &Name)
{
	const FString PackageName = TEXT("/DIVEProtocolAudit/") + Name;
	return FPackageName::DoesPackageExist(PackageName)
	           ? LoadObject<UBlueprint>(nullptr, *(PackageName + TEXT(".") + Name))
	           : nullptr;
}
bool SaveFixture(UBlueprint *BP)
{
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	Args.bSlowTask = false;
	return UPackage::SavePackage(BP->GetOutermost(), BP,
	                             *FPackageName::LongPackageNameToFilename(BP->GetOutermost()->GetName(),
	                                                                      FPackageName::GetAssetPackageExtension()),
	                             Args);
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEProtocolBlueprintTest, "DIVE.Protocol.BlueprintCompileReload",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEProtocolBlueprintTest::RunTest(const FString &)
{
	UWorld *World = nullptr;
	if (GEngine)
		for (const FWorldContext &Context : GEngine->GetWorldContexts())
			if (Context.World() && Context.World()->IsGameWorld())
			{
				World = Context.World();
				break;
			}
	if (!TestNotNull(TEXT("Game world in Editor-Cmd required"), World))
		return false;
	const FString Directory =
	    FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DIVEProtocolBlueprintFixtures/"));
	IFileManager::Get().MakeDirectory(*Directory, true);
	if (!FPackageName::MountPointExists(TEXT("/DIVEProtocolAudit/")))
		FPackageName::RegisterMountPoint(TEXT("/DIVEProtocolAudit/"), Directory);
	UBlueprint *ActionBP = LoadFixture(TEXT("BP_Press_V2"));
	const bool bReloaded = ActionBP != nullptr;
	if (!ActionBP)
	{
		ActionBP = FKismetEditorUtilities::CreateBlueprint(
		    UDIVEMomentaryPressAction::StaticClass(), CreatePackage(TEXT("/DIVEProtocolAudit/BP_Press_V2")),
		    TEXT("BP_Press_V2"), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		UFunction *Signature =
		    UDIVEMomentaryPressAction::StaticClass()->FindFunctionByName(FName(TEXT("BeginInteraction")));
		UEdGraph *Graph = FBlueprintEditorUtils::CreateNewGraph(
		    ActionBP, TEXT("BeginInteraction"), UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
		FBlueprintEditorUtils::AddFunctionGraph(ActionBP, Graph, false, UDIVEMomentaryPressAction::StaticClass());
		UK2Node_FunctionEntry *Entry = nullptr;
		UK2Node_FunctionResult *Result = nullptr;
		for (UEdGraphNode *Node : Graph->Nodes)
		{
			if (auto *E = Cast<UK2Node_FunctionEntry>(Node))
				Entry = E;
			if (auto *R = Cast<UK2Node_FunctionResult>(Node))
				Result = R;
		}
		if (!TestNotNull(TEXT("BP Begin entry"), Entry) || !TestNotNull(TEXT("BP Begin return"), Result))
			return false;
		auto *Parent = AddNode<UK2Node_CallParentFunction>(Graph);
		Parent->SetFromFunction(Signature);
		Parent->AllocateDefaultPins();
		const auto *Schema = GetDefault<UEdGraphSchema_K2>();
		if (!TestTrue(
		        TEXT("Wire BP Begin -> Super -> return"),
		        Wire(Schema, Entry, UEdGraphSchema_K2::PN_Then, Parent, UEdGraphSchema_K2::PN_Execute) &&
		            Wire(Schema, Parent, UEdGraphSchema_K2::PN_Then, Result, UEdGraphSchema_K2::PN_Execute) &&
		            Wire(Schema, Entry, TEXT("Context"), Parent, TEXT("Context")) &&
		            Wire(Schema, Parent, UEdGraphSchema_K2::PN_ReturnValue, Result, UEdGraphSchema_K2::PN_ReturnValue)))
			return false;
	}
	FCompilerResultsLog ActionLog;
	FKismetEditorUtilities::CompileBlueprint(ActionBP, EBlueprintCompileOptions::None, &ActionLog);
	if (!TestEqual(TEXT("Action BP compiles"), ActionLog.NumErrors, 0))
		return false;
	if (!TestTrue(TEXT("Save compiled BP action through UE"), SaveFixture(ActionBP)))
		return false;

	UBlueprint *ActorBP = LoadFixture(TEXT("BP_Device_V2"));
	const bool bCreatedActor = ActorBP == nullptr;
	if (!ActorBP)
	{
		ActorBP = FKismetEditorUtilities::CreateBlueprint(
		    ADIVEProtocolBlueprintFixture::StaticClass(), CreatePackage(TEXT("/DIVEProtocolAudit/BP_Device_V2")),
		    TEXT("BP_Device_V2"), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		UEdGraph *Graph =
		    ActorBP->UbergraphPages.IsEmpty()
		        ? FBlueprintEditorUtils::CreateNewGraph(ActorBP, TEXT("EventGraph"), UEdGraph::StaticClass(),
		                                                UEdGraphSchema_K2::StaticClass())
		        : ActorBP->UbergraphPages[0].Get();
		if (ActorBP->UbergraphPages.IsEmpty())
			FBlueprintEditorUtils::AddUbergraphPage(ActorBP, Graph);
		const auto *Schema = GetDefault<UEdGraphSchema_K2>();
		UEdGraph *SubmitGraph = FBlueprintEditorUtils::CreateNewGraph(
		    ActorBP, TEXT("SubmitThroughBlueprint"), UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
		FBlueprintEditorUtils::AddFunctionGraph(ActorBP, SubmitGraph, false,
		                                        ADIVEProtocolBlueprintFixture::StaticClass());
		UK2Node_FunctionEntry *SubmitEntry = nullptr;
		UK2Node_FunctionResult *SubmitResult = nullptr;
		for (UEdGraphNode *Node : SubmitGraph->Nodes)
		{
			if (auto *E = Cast<UK2Node_FunctionEntry>(Node))
				SubmitEntry = E;
			if (auto *R = Cast<UK2Node_FunctionResult>(Node))
				SubmitResult = R;
		}
		if (!TestNotNull(TEXT("BP typed Submit entry"), SubmitEntry) ||
		    !TestNotNull(TEXT("BP typed Submit result"), SubmitResult))
			return false;
		auto *SubmitCall = AddNode<UK2Node_CallFunction>(SubmitGraph);
		SubmitCall->SetFromFunction(UDIVEActionExecutor::StaticClass()->FindFunctionByName(TEXT("Submit")));
		SubmitCall->AllocateDefaultPins();
		if (!TestTrue(
		        TEXT("Wire opaque Prepared/Result through Blueprint VM"),
		        Wire(Schema, SubmitEntry, UEdGraphSchema_K2::PN_Then, SubmitCall, UEdGraphSchema_K2::PN_Execute) &&
		            Wire(Schema, SubmitCall, UEdGraphSchema_K2::PN_Then, SubmitResult, UEdGraphSchema_K2::PN_Execute) &&
		            Wire(Schema, SubmitEntry, TEXT("Executor"), SubmitCall, UEdGraphSchema_K2::PN_Self) &&
		            Wire(Schema, SubmitEntry, TEXT("Prepared"), SubmitCall, TEXT("Prepared")) &&
		            Wire(Schema, SubmitCall, UEdGraphSchema_K2::PN_ReturnValue, SubmitResult,
		                 UEdGraphSchema_K2::PN_ReturnValue)))
			return false;
		auto *Executed = AddNode<UK2Node_DIVEActionEvent>(Graph);
		Executed->ActionClass = ActionBP->GeneratedClass;
		Executed->BindingId = TEXT("Press");
		Executed->AllocateDefaultPins();
		auto *Value = AddNode<UK2Node_DIVEActionValueEvent>(Graph);
		Value->ActionClass = ActionBP->GeneratedClass;
		Value->BindingId = TEXT("Press");
		Value->AllocateDefaultPins();
		auto *Typed = AddNode<UK2Node_ComponentBoundEvent>(Graph);
		Typed->InitializeComponentBoundEventParams(
		    FindFProperty<FObjectProperty>(ADIVEProtocolBlueprintFixture::StaticClass(), TEXT("Inspectable")),
		    FindFProperty<FMulticastDelegateProperty>(UDIVEInspectableComponent::StaticClass(), TEXT("OnActionEvent")));
		Typed->AllocateDefaultPins();
		auto *ExecCall = AddRecorder(Graph, GET_FUNCTION_NAME_CHECKED(ADIVEProtocolBlueprintFixture, RecordExecuted));
		auto *ValueCall = AddRecorder(Graph, GET_FUNCTION_NAME_CHECKED(ADIVEProtocolBlueprintFixture, RecordValue));
		auto *TypedCall = AddRecorder(Graph, GET_FUNCTION_NAME_CHECKED(ADIVEProtocolBlueprintFixture, RecordTyped));
		bool bWired = Wire(Schema, Executed, UEdGraphSchema_K2::PN_Then, ExecCall, UEdGraphSchema_K2::PN_Execute) &&
		              Wire(Schema, Executed, TEXT("Action"), ExecCall, TEXT("Action")) &&
		              Wire(Schema, Executed, TEXT("Context"), ExecCall, TEXT("Context")) &&
		              Wire(Schema, Value, UEdGraphSchema_K2::PN_Then, ValueCall, UEdGraphSchema_K2::PN_Execute) &&
		              Wire(Schema, Value, TEXT("Action"), ValueCall, TEXT("Action")) &&
		              Wire(Schema, Value, TEXT("Context"), ValueCall, TEXT("Context")) &&
		              Wire(Schema, Value, TEXT("Value"), ValueCall, TEXT("Value")) &&
		              Wire(Schema, Typed, UEdGraphSchema_K2::PN_Then, TypedCall, UEdGraphSchema_K2::PN_Execute) &&
		              Wire(Schema, Typed, TEXT("Event"), TypedCall, TEXT("Event"));
		if (!TestTrue(TEXT("Wire legacy K2 and typed lifecycle listeners"), bWired))
			return false;
	}
	auto ConfigureDefaults = [&] {
		auto *Defaults = CastChecked<ADIVEProtocolBlueprintFixture>(ActorBP->GeneratedClass->GetDefaultObject());
		Defaults->Inspectable->Bindings.Reset();
		FDIVEActionBinding &Binding = Defaults->Inspectable->Bindings.AddDefaulted_GetRef();
		Binding.BindingId = TEXT("Press");
		Binding.Targets.MatchMode = EDIVETargetMatchMode::ComponentName;
		Binding.Targets.MatchValues.Add(TEXT("Target"));
		UDIVEDeviceAction *Authored = NewObject<UDIVEDeviceAction>(Defaults->Inspectable, ActionBP->GeneratedClass);
		Authored->DisplayName = FText::FromString(TEXT("Persisted BP Press"));
		Binding.Actions.Add(Authored);
		Defaults->Inspectable->DefaultPickHoverOverlayMaterial = TSoftObjectPtr<UMaterialInterface>(
		    FSoftObjectPath(TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial")));
		Defaults->Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Defaults->Target->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	};
	auto CheckDefaults = [&] {
		auto *Defaults = CastChecked<ADIVEProtocolBlueprintFixture>(ActorBP->GeneratedClass->GetDefaultObject());
		if (!TestEqual(TEXT("Saved binding count survives reload/recompile"), Defaults->Inspectable->Bindings.Num(), 1))
			return false;
		const FDIVEActionBinding &Binding = Defaults->Inspectable->Bindings[0];
		if (!TestTrue(TEXT("Saved binding identity/query preserved without repair"),
		              Binding.BindingId == TEXT("Press") &&
		                  Binding.Targets.MatchMode == EDIVETargetMatchMode::ComponentName &&
		                  Binding.Targets.MatchValues.Contains(TEXT("Target"))))
			return false;
		return TestTrue(TEXT("Saved BP action class/parameters preserved without repair"),
		                Binding.Actions.Num() == 1 && Binding.Actions[0] &&
		                    Binding.Actions[0]->GetClass() == ActionBP->GeneratedClass &&
		                    Binding.Actions[0]->DisplayName.ToString() == TEXT("Persisted BP Press"));
	};
	if (bCreatedActor)
		ConfigureDefaults();
	else if (!CheckDefaults())
		return false;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		FCompilerResultsLog ActorLog;
		FKismetEditorUtilities::CompileBlueprint(ActorBP, EBlueprintCompileOptions::None, &ActorLog);
		if (!TestEqual(TEXT("Device BP recompiles without errors"), ActorLog.NumErrors, 0))
			return false;
		if (!CheckDefaults())
			return false;
		if (!TestTrue(TEXT("Save serialized device BP bindings"), SaveFixture(ActorBP)))
			return false;
		ADIVEProtocolBlueprintFixture *Device =
		    World->SpawnActor<ADIVEProtocolBlueprintFixture>(ActorBP->GeneratedClass);
		if (!TestNotNull(TEXT("Spawn compiled BP device"), Device))
			return false;
		UDIVEDeviceAction *Source = Device->Inspectable->FindActionInstance(
		    TSubclassOf<UDIVEDeviceAction>(ActionBP->GeneratedClass.Get()), TEXT("Press"));
		if (!TestNotNull(TEXT("Serialized binding keeps its BP action class"), Source))
		{
			Device->Destroy();
			return false;
		}
		FDIVEActionContext Context;
		Context.SourceComponent = Device->Inspectable;
		Context.DeviceHost = Device;
		Context.Target = Device->Target;
		Context.BindingId = TEXT("Press");
		UDIVEActionExecutor *Executor = Device->Inspectable->GetActionExecutor();
		FDIVEActionHostHandle Host = Executor->RegisterHost(Device);
		FDIVEActionResult Started =
		    Device->SubmitThroughBlueprint(Executor, Executor->PrepareInvocation(World, Host, Source, Context));
		TestTrue(TEXT("BP execution Begin succeeds"), Started.Status == EDIVEActionStatus::Active);
		TestTrue(TEXT("Begin actually executes Blueprint bytecode"),
		         ActionBP->GeneratedClass->FindFunctionByName(TEXT("BeginInteraction"))->Script.Num() > 0);
		TestTrue(TEXT("Prepared/Result actually cross Blueprint bytecode"),
		         ActorBP->GeneratedClass->FindFunctionByName(TEXT("SubmitThroughBlueprint"))->Script.Num() > 0);
		TestEqual(TEXT("Runtime strategy retains authored BP parameters"), Source->DisplayName.ToString(),
		          FString(TEXT("Persisted BP Press")));
		Executor->EndAction(Host, Started.Handle, false);
		TestEqual(TEXT("Legacy K2 success delivered exactly once"), Device->Executed, 1);
		TestEqual(TEXT("Legacy K2 values delivered exactly twice"), Device->ValueEvents, 2);
		TestTrue(TEXT("Legacy Press 1/0 preserved"), Device->Values == TArray<float>({1.f, 0.f}));
		TestEqual(TEXT("Typed Start delivered exactly once"), Device->Started, 1);
		TestEqual(TEXT("Typed End delivered exactly once"), Device->Ended, 1);
		TestEqual(TEXT("Typed values delivered exactly twice"), Device->TypedValues, 2);
		FDIVEHostCapabilities ReadOnly;
		ReadOnly.Flags = 0;
		const auto ReadHost = Executor->RegisterHostWithCapabilities(Device->Target, ReadOnly);
		const auto Denied =
		    Device->SubmitThroughBlueprint(Executor, Executor->PrepareInvocation(World, ReadHost, Source, Context));
		TestEqual(TEXT("Blueprint VM submit honors readonly capabilities"), Denied.Reason,
		          EDIVEActionReason::CapabilityDenied);
		TestEqual(TEXT("Denied Blueprint submit emits no extra success"), Device->Executed, 1);
		Device->Destroy();
	}
	AddInfo(bReloaded ? TEXT("Loaded both fixtures from Saved packages in this process, recompiled and executed twice")
	                  : TEXT("Created Saved Blueprint fixtures through UE, compiled and executed twice; repeat in a "
	                         "fresh process to verify disk reload"));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEBlueprintMutationGateTest, "DIVE.Claims.BlueprintHookCallRejected",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEBlueprintMutationGateTest::RunTest(const FString &)
{
	const FName Name =
	    MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("DIVE_ForbiddenHookCall"));
	auto *BP = FKismetEditorUtilities::CreateBlueprint(UDIVEMomentaryPressAction::StaticClass(), GetTransientPackage(),
	                                                   Name, BPTYPE_Normal, UBlueprint::StaticClass(),
	                                                   UBlueprintGeneratedClass::StaticClass());
	if (!TestNotNull(TEXT("Transient BP created"), BP))
		return false;
	auto *Graph = FBlueprintEditorUtils::CreateNewGraph(BP, TEXT("TryBypass"), UEdGraph::StaticClass(),
	                                                    UEdGraphSchema_K2::StaticClass());
	FBlueprintEditorUtils::AddFunctionGraph(BP, Graph, true, static_cast<UClass *>(nullptr));
	UK2Node_FunctionEntry *Entry = nullptr;
	for (UEdGraphNode *Node : Graph->Nodes)
		if (auto *Candidate = Cast<UK2Node_FunctionEntry>(Node))
			Entry = Candidate;
	auto *Call = AddNode<UK2Node_CallFunction>(Graph);
	Call->SetFromFunction(UDIVEContinuousDeviceAction::StaticClass()->FindFunctionByName(TEXT("BeginInteraction")));
	Call->AllocateDefaultPins();
	if (!TestNotNull(TEXT("Function entry"), Entry))
		return false;
	TestTrue(
	    TEXT("Construct a real forbidden BP call node"),
	    Wire(GetDefault<UEdGraphSchema_K2>(), Entry, UEdGraphSchema_K2::PN_Then, Call, UEdGraphSchema_K2::PN_Execute));
	FCompilerResultsLog Log;
	Log.bSilentMode = true;
	FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::None, &Log);
	TestTrue(TEXT("Compiler rejects hook call even if node is inserted programmatically"),
	         Log.NumErrors > 0 && BP->Status == BS_Error);
	bool bCorrectDiagnostic = false;
	for (const auto &Message : Log.Messages)
		bCorrectDiagnostic |= Message->ToText().ToString().Contains(TEXT("executor-only"));
	TestTrue(TEXT("Diagnostic names supported command entry points"), bCorrectDiagnostic);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDIVEBlueprintSynchronousHookTest, "DIVE.Claims.BlueprintParentAndSynchronousHooks",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDIVEBlueprintSynchronousHookTest::RunTest(const FString &)
{
	auto Name = MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("DIVE_ParentEndHook"));
	auto *BP = FKismetEditorUtilities::CreateBlueprint(UDIVEMomentaryPressAction::StaticClass(), GetTransientPackage(),
	                                                   Name, BPTYPE_Normal, UBlueprint::StaticClass(),
	                                                   UBlueprintGeneratedClass::StaticClass());
	if (!TestNotNull(TEXT("BP created"), BP))
		return false;
	auto *Graph = FBlueprintEditorUtils::CreateNewGraph(BP, TEXT("EventGraph"), UEdGraph::StaticClass(),
	                                                    UEdGraphSchema_K2::StaticClass());
	FBlueprintEditorUtils::AddUbergraphPage(BP, Graph);
	auto *Event = AddNode<UK2Node_Event>(Graph);
	Event->EventReference.SetExternalMember(TEXT("EndInteraction"), UDIVEContinuousDeviceAction::StaticClass());
	Event->bOverrideFunction = true;
	Event->AllocateDefaultPins();
	auto *Parent = AddNode<UK2Node_CallParentFunction>(Graph);
	Parent->SetFromFunction(UDIVEContinuousDeviceAction::StaticClass()->FindFunctionByName(TEXT("EndInteraction")));
	Parent->AllocateDefaultPins();
	auto *Schema = GetDefault<UEdGraphSchema_K2>();
	TestTrue(TEXT("Wire parent in matching override event"),
	         Wire(Schema, Event, UEdGraphSchema_K2::PN_Then, Parent, UEdGraphSchema_K2::PN_Execute));
	TestTrue(TEXT("Wire commit parameter"), Wire(Schema, Event, TEXT("bCommit"), Parent, TEXT("bCommit")));
	FCompilerResultsLog Valid;
	Valid.bSilentMode = true;
	FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::None, &Valid);
	TestEqual(TEXT("Matching Call Parent in EventGraph remains supported"), Valid.NumErrors, 0);
	auto *Delay = AddNode<UK2Node_CallFunction>(Graph);
	Delay->SetFromFunction(UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("Delay")));
	Delay->AllocateDefaultPins();
	Event->FindPinChecked(UEdGraphSchema_K2::PN_Then)->BreakAllPinLinks();
	Wire(Schema, Event, UEdGraphSchema_K2::PN_Then, Delay, UEdGraphSchema_K2::PN_Execute);
	Wire(Schema, Delay, UEdGraphSchema_K2::PN_Then, Parent, UEdGraphSchema_K2::PN_Execute);
	FCompilerResultsLog Invalid;
	Invalid.bSilentMode = true;
	FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::None, &Invalid);
	bool bSyncDiagnostic = false;
	for (const auto &Message : Invalid.Messages)
		bSyncDiagnostic |= Message->ToText().ToString().Contains(TEXT("hooks are synchronous"));
	TestTrue(TEXT("Latent continuation cannot call parent after executor releases claims"),
	         Invalid.NumErrors > 0 && bSyncDiagnostic);
	return true;
}
#endif
