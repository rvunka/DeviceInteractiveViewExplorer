#include "DIVELegacyDefaultsMigrationCommandlet.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectHash.h"
#include "UObject/UnrealType.h"

UDIVELegacyDefaultsMigrationCommandlet::UDIVELegacyDefaultsMigrationCommandlet()
{
    IsClient=false; IsServer=false; IsEditor=true; LogToConsole=true;
}
int32 UDIVELegacyDefaultsMigrationCommandlet::Main(const FString &Params)
{
    FString Output, BackupRoot;
    FParse::Value(*Params,TEXT("Output="),Output);
    FParse::Value(*Params,TEXT("BackupRoot="),BackupRoot);
    const bool Apply=FParse::Param(*Params,TEXT("Apply"));
    if (Output.IsEmpty() || (Apply && BackupRoot.IsEmpty())) return 2;
    if (Apply && !FPaths::IsUnderDirectory(FPaths::ConvertRelativePathToFull(BackupRoot), TEXT("F:/repositories/DIVE-validation"))) return 2;
    auto *InspectableClass=FindObject<UClass>(nullptr,TEXT("/Script/DIVERuntime.DIVEInspectableComponent"));
    auto *SimulateClass=FindObject<UClass>(nullptr,TEXT("/Script/DIVERuntime.DIVESimulatePhysicsAction"));
    auto *DeleteClass=FindObject<UClass>(nullptr,TEXT("/Script/DIVERuntime.DIVEDeleteMeshAction"));
    // Run with the pre-upgrade DIVE binaries. Never silently load/resave packages with missing classes.
    if (!InspectableClass || !SimulateClass || !DeleteClass) return 2;
    auto *BindingsProperty=FindFProperty<FArrayProperty>(InspectableClass,TEXT("Bindings"));
    auto *BindingStruct=BindingsProperty ? CastField<FStructProperty>(BindingsProperty->Inner) : nullptr;
    auto *BindingId=BindingStruct ? FindFProperty<FNameProperty>(BindingStruct->Struct,TEXT("BindingId")) : nullptr;
    auto *ActionsProperty=BindingStruct ? FindFProperty<FArrayProperty>(BindingStruct->Struct,TEXT("Actions")) : nullptr;
    auto *ActionProperty=ActionsProperty ? CastField<FObjectPropertyBase>(ActionsProperty->Inner) : nullptr;
    if (!BindingId || !ActionProperty) return 2;
    auto &Registry=FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    Registry.SearchAllAssets(true);
    TArray<FAssetData> Assets; Registry.GetAssetsByPath(TEXT("/Game"),Assets,true);
    struct FPackagePlan { UPackage *Package; FString Filename; TArray<UObject *> Candidates; };
    TArray<FPackagePlan> Plans;
    TSet<UObject *> Candidates;
    TArray<UObject *> LoadedObjects;
    int32 Errors=0;
    for (const auto &Asset : Assets)
    {
        TArray<FName> Dependencies;
        Registry.GetDependencies(Asset.PackageName,Dependencies,UE::AssetRegistry::EDependencyCategory::Package);
        if (!Dependencies.ContainsByPredicate([](FName Name) { return Name.ToString().StartsWith(TEXT("/Script/DIVE")); })) continue;
        UObject *Root=Asset.GetAsset();
        if (!Root) { ++Errors; continue; }
        UPackage *Package=Root->GetPackage();
        TArray<UObject *> Objects; GetObjectsWithPackage(Package,Objects);
        LoadedObjects.Append(Objects);
        FPackagePlan Plan; Plan.Package=Package;
        Plan.Filename=FPackageName::LongPackageNameToFilename(Asset.PackageName.ToString(),FPackageName::GetAssetPackageExtension());
        for (auto *Object : Objects)
        {
            const bool OldSimulate=Object->GetClass()==SimulateClass && Object->GetFName()==TEXT("DefaultSimulatePhysicsAction");
            const bool OldDelete=Object->GetClass()==DeleteClass && Object->GetFName()==TEXT("DefaultDeleteMeshAction");
            if ((OldSimulate || OldDelete) && Object->GetOuter()->IsA(InspectableClass))
            {
                Candidates.Add(Object); Plan.Candidates.Add(Object);
            }
        }
        if (!Plan.Candidates.IsEmpty()) Plans.Add(MoveTemp(Plan));
    }
    TArray<TSharedPtr<FJsonValue>> DetachedBindings;
    // The obsolete BuiltIn.Admin entries are disabled native defaults, not authored debug actions.
    // Dry-run changes only the loaded objects to validate the exact post-migration graph.
    for (auto *Object : LoadedObjects)
        if (Object->IsA(InspectableClass))
        {
            FScriptArrayHelper Bindings(BindingsProperty,BindingsProperty->ContainerPtrToValuePtr<void>(Object));
            for (int32 I=Bindings.Num()-1; I>=0; --I)
            {
                auto *Binding=Bindings.GetRawPtr(I);
                if (BindingId->GetPropertyValue_InContainer(Binding)!=FName(TEXT("BuiltIn.Admin"))) continue;
                FScriptArrayHelper Actions(ActionsProperty,ActionsProperty->ContainerPtrToValuePtr<void>(Binding));
                bool Removed=false;
                for (int32 J=Actions.Num()-1; J>=0; --J)
                {
                    UObject *Action=ActionProperty->GetObjectPropertyValue(Actions.GetRawPtr(J));
                    if (!Candidates.Contains(Action)) continue;
                    DetachedBindings.Add(MakeShared<FJsonValueString>(Object->GetPathName()+TEXT(":BuiltIn.Admin:")+Action->GetName()));
                    Actions.RemoveValues(J); Removed=true;
                }
                if (Removed && Actions.Num()==0) Bindings.RemoveValues(I);
            }
        }
    TArray<TSharedPtr<FJsonValue>> References;
    for (auto *Object : LoadedObjects)
    {
        if (Candidates.Contains(Object)) continue;
        TArray<UObject *> Refs;
        FReferenceFinder Finder(Refs,nullptr,false,true,false,true);
        Finder.FindReferences(Object);
        for (auto *Ref : Refs)
            if (Candidates.Contains(Ref))
            {
                auto Row=MakeShared<FJsonObject>();
                Row->SetStringField(TEXT("from"),Object->GetPathName());
                Row->SetStringField(TEXT("to"),Ref->GetPathName());
                References.Add(MakeShared<FJsonValueObject>(Row)); ++Errors;
            }
    }
    TArray<TSharedPtr<FJsonValue>> Packages;
    // Preflight every backup before changing any package on disk.
    for (const auto &Plan : Plans)
    {
        auto Row=MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("package"),Plan.Package->GetName());
        Row->SetStringField(TEXT("filename"),Plan.Filename);
        TArray<TSharedPtr<FJsonValue>> Objects;
        for (auto *Object : Plan.Candidates) Objects.Add(MakeShared<FJsonValueString>(Object->GetPathName()));
        Row->SetArrayField(TEXT("unused_exports"),Objects);
        Packages.Add(MakeShared<FJsonValueObject>(Row));
        if (!IFileManager::Get().FileExists(*Plan.Filename) || !FPaths::IsUnderDirectory(FPaths::ConvertRelativePathToFull(Plan.Filename),FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir()))) ++Errors;
    }
    if (Apply && Errors==0)
    {
        for (const auto &Plan : Plans)
        {
            FString Relative=FPaths::ConvertRelativePathToFull(Plan.Filename);
            FPaths::MakePathRelativeTo(Relative,*FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir()));
            const FString Backup=BackupRoot/TEXT("Content")/Relative;
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(Backup),true);
            if (IFileManager::Get().FileExists(*Backup) || IFileManager::Get().Copy(*Backup,*Plan.Filename)!=COPY_OK) { ++Errors; break; }
        }
        if (Errors==0)
        {
            for (auto *Object : Candidates)
            {
                Object->ClearFlags(RF_Public|RF_Standalone);
                Object->SetFlags(RF_Transient);
            }
            for (const auto &Plan : Plans)
            {
                Plan.Package->SetDirtyFlag(true);
                FSavePackageArgs Args; Args.TopLevelFlags=RF_Public|RF_Standalone; Args.SaveFlags=SAVE_NoError;
                if (!UPackage::SavePackage(Plan.Package,nullptr,*Plan.Filename,Args)) { ++Errors; break; }
            }
        }
    }
    auto Report=MakeShared<FJsonObject>();
    Report->SetBoolField(TEXT("apply_requested"),Apply);
    Report->SetNumberField(TEXT("errors"),Errors);
    Report->SetNumberField(TEXT("unused_exports"),Candidates.Num());
    Report->SetArrayField(TEXT("blocking_references"),References);
    Report->SetArrayField(TEXT("removed_disabled_binding_actions"),DetachedBindings);
    Report->SetArrayField(TEXT("packages"),Packages);
    FString Json; FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Output),true);
    if (!FFileHelper::SaveStringToFile(Json,*Output,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) return 2;
    return Errors ? 1 : 0;
}
