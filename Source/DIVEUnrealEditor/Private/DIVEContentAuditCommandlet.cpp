#include "DIVEContentAuditCommandlet.h"
#include "DIVEDeviceScan.h"
#include "DIVEInspectableComponent.h"
#include "DIVEPlayerComponent.h"
#include "Editor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/ActorComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "K2Node_CallFunction.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "UObject/UnrealType.h"
#include "UObject/UObjectHash.h"

UDIVEContentAuditCommandlet::UDIVEContentAuditCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}
int32 UDIVEContentAuditCommandlet::Main(const FString &Params)
{
	if (FParse::Param(*Params, TEXT("Migrate")))
	{
		UE_LOG(LogTemp, Error, TEXT("Content audit is read-only; it does not migrate or save project assets."));
		return 2;
	}
	FString Output;
	FParse::Value(*Params, TEXT("Output="), Output);
	if (Output.IsEmpty())
		Output = FPaths::ProjectSavedDir() / TEXT("DIVE/content-audit.json");
	auto &Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	Registry.SearchAllAssets(true);
	TArray<FAssetData> Assets;
	Registry.GetAssetsByPath(TEXT("/Game"), Assets, true);
    TArray<FAssetData> PluginAssets;
    Registry.GetAssetsByPath(TEXT("/DeviceInteractiveViewExplorer"), PluginAssets, true);
    Assets.Append(PluginAssets);
	TArray<TSharedPtr<FJsonValue>> Rows;
	int32 Failures = 0;
	for (const auto &Asset : Assets)
	{
		TArray<FName> Deps;
		Registry.GetDependencies(Asset.PackageName, Deps, UE::AssetRegistry::EDependencyCategory::Package);
		if (!Deps.ContainsByPredicate([](FName N) { return N.ToString().StartsWith(TEXT("/Script/DIVE")); }))
			continue;
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("package"), Asset.PackageName.ToString());
		UObject *Object = Asset.GetAsset();
		Row->SetBoolField(TEXT("loaded"), IsValid(Object));
		if (!Object)
		{
			++Failures;
			Rows.Add(MakeShared<FJsonValueObject>(Row));
			continue;
		}
        TArray<UObject *> PackageObjects;
        GetObjectsWithPackage(Object->GetOutermost(), PackageObjects);
        TArray<TSharedPtr<FJsonValue>> ObjectClasses;
        for (const auto *PackageObject : PackageObjects)
        {
            auto Entry = MakeShared<FJsonObject>();
            Entry->SetStringField(TEXT("object"), PackageObject->GetPathName());
            Entry->SetStringField(TEXT("class"), PackageObject->GetClass()->GetPathName());
            TArray<TSharedPtr<FJsonValue>> Ancestors;
            for (auto *Class = PackageObject->GetClass()->GetSuperClass(); Class; Class=Class->GetSuperClass())
                Ancestors.Add(MakeShared<FJsonValueString>(Class->GetPathName()));
            Entry->SetArrayField(TEXT("ancestors"), Ancestors);
            ObjectClasses.Add(MakeShared<FJsonValueObject>(Entry));
        }
        Row->SetArrayField(TEXT("object_classes"), ObjectClasses);
		if (auto *BP = Cast<UBlueprint>(Object))
		{
			FCompilerResultsLog Results;
			Results.bSilentMode = true;
			FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
			Row->SetNumberField(TEXT("compile_errors"), Results.NumErrors);
			TArray<TSharedPtr<FJsonValue>> CompilerMessages;
			for (const auto &Message : Results.Messages)
				CompilerMessages.Add(MakeShared<FJsonValueString>(Message->ToText().ToString()));
			Row->SetArrayField(TEXT("compiler_messages"), CompilerMessages);
			Row->SetNumberField(TEXT("compile_warnings"), Results.NumWarnings);
			Failures += Results.NumErrors;
			TArray<UEdGraph *> Graphs;
			BP->GetAllGraphs(Graphs);
			TArray<TSharedPtr<FJsonValue>> Calls;
			for (auto *Graph : Graphs)
				for (UEdGraphNode *Node : Graph->Nodes)
					if (auto *Call = Cast<UK2Node_CallFunction>(Node))
					{
						auto C = MakeShared<FJsonObject>();
						C->SetStringField(TEXT("node"), Call->GetPathName());
						C->SetStringField(TEXT("function"), Call->FunctionReference.GetMemberName().ToString());
						if (auto *Owner = Call->FunctionReference.GetMemberParentClass())
							C->SetStringField(TEXT("owner"), Owner->GetPathName());
						TArray<TSharedPtr<FJsonValue>> Pins;
						for (auto *Pin : Call->Pins)
						{
							auto P = MakeShared<FJsonObject>();
							P->SetStringField(TEXT("name"), Pin->PinName.ToString());
							P->SetStringField(TEXT("default"), Pin->DefaultValue);
							TArray<TSharedPtr<FJsonValue>> Links;
							for (auto *Link : Pin->LinkedTo)
								Links.Add(MakeShared<FJsonValueString>(Link->GetOwningNode()->GetPathName() +
								                                       TEXT(":") + Link->PinName.ToString()));
							P->SetArrayField(TEXT("links"), Links);
							Pins.Add(MakeShared<FJsonValueObject>(P));
						}
						C->SetArrayField(TEXT("pins"), Pins);
						Calls.Add(MakeShared<FJsonValueObject>(C));
					}
			Row->SetArrayField(TEXT("calls"), Calls);
			TArray<TSharedPtr<FJsonValue>> Components;
			if (BP->SimpleConstructionScript)
				for (auto *Node : BP->SimpleConstructionScript->GetAllNodes())
					if (auto *Component = Node->ComponentTemplate.Get())
					{
						auto C = MakeShared<FJsonObject>();
						C->SetStringField(TEXT("name"), Node->GetVariableName().ToString());
						C->SetStringField(TEXT("class"), Component->GetClass()->GetPathName());
						for (TFieldIterator<FProperty> It(Component->GetClass()); It; ++It)
							if (It->GetOwnerClass()->GetName().StartsWith(TEXT("DIVE")) ||
							    It->GetOwnerClass()->GetName().StartsWith(TEXT("GRIP")) ||
							    It->GetName().Contains(TEXT("Rig")))
							{
								FString Value;
								It->ExportText_InContainer(0, Value, Component, Component, Component, PPF_None);
								C->SetStringField(It->GetName(), Value);
							}
						Components.Add(MakeShared<FJsonValueObject>(C));
					}
			Row->SetArrayField(TEXT("components"), Components);
			if (BP->GeneratedClass && BP->GeneratedClass->IsChildOf<AActor>() && GEditor)
			{
				auto *World = GEditor->GetEditorWorldContext().World();
				FActorSpawnParameters Spawn;
				Spawn.ObjectFlags = RF_Transient;
				Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				auto *Actor =
				    World ? World->SpawnActor<AActor>(BP->GeneratedClass, FTransform::Identity, Spawn) : nullptr;
				if (Actor)
				{
					if (Actor->FindComponentByClass<UDIVEInspectableComponent>() ||
					    Actor->FindComponentByClass<UDIVEPlayerComponent>())
					{
						const auto Scan = DIVEDeviceScan::ScanActor(Actor);
						TArray<TSharedPtr<FJsonValue>> Messages;
						for (const auto &M : Scan.Messages)
						{
							Messages.Add(MakeShared<FJsonValueString>(M.Severity + TEXT(": ") + M.Text));
							if (M.Severity == TEXT("Error"))
								++Failures;
						}
						Row->SetArrayField(TEXT("validation"), Messages);
					}
					World->DestroyActor(Actor);
				}
			}
		}
		if (auto *SourceActor = Cast<AActor>(Object))
		{
			auto *World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
			FActorSpawnParameters Spawn;
			Spawn.ObjectFlags = RF_Transient;
			Spawn.Template = SourceActor;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto *Actor =
			    World ? World->SpawnActor<AActor>(SourceActor->GetClass(), FTransform::Identity, Spawn) : nullptr;
			if (Actor)
			{
				const auto Scan = DIVEDeviceScan::ScanActor(Actor);
				TArray<TSharedPtr<FJsonValue>> Messages;
				for (const auto &M : Scan.Messages)
				{
					Messages.Add(MakeShared<FJsonValueString>(M.Severity + TEXT(": ") + M.Text));
					if (M.Severity == TEXT("Error"))
						++Failures;
				}
				Row->SetArrayField(TEXT("instance_validation"), Messages);
				World->DestroyActor(Actor);
			}
			else
			{
				Row->SetStringField(TEXT("instance_error"), TEXT("Could not create external actor preview"));
				++Failures;
			}
		}
		Rows.Add(MakeShared<FJsonValueObject>(Row));
	}
	auto Root = MakeShared<FJsonObject>();
	Root->SetArrayField(TEXT("packages"), Rows);
	Root->SetNumberField(TEXT("errors"), Failures);
	FString Json;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Output), true);
	if (!FFileHelper::SaveStringToFile(Json, *Output, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		return 2;
	UE_LOG(LogTemp, Display, TEXT("DIVE content audit: %d packages, %d errors, %s"), Rows.Num(), Failures, *Output);
	return Failures ? 1 : 0;
}
