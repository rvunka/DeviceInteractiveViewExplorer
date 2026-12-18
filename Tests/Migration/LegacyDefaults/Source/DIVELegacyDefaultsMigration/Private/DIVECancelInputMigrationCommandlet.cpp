#include "DIVECancelInputMigrationCommandlet.h"
#include "Engine/Blueprint.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

UDIVECancelInputMigrationCommandlet::UDIVECancelInputMigrationCommandlet()
{
    IsClient=false; IsServer=false; IsEditor=true; LogToConsole=true;
}
int32 UDIVECancelInputMigrationCommandlet::Main(const FString &Params)
{
    FString BlueprintPath,Output,BackupRoot;
    FParse::Value(*Params,TEXT("Blueprint="),BlueprintPath);
    FParse::Value(*Params,TEXT("Output="),Output);
    FParse::Value(*Params,TEXT("BackupRoot="),BackupRoot);
    const bool Apply=FParse::Param(*Params,TEXT("Apply"));
    if (BlueprintPath.IsEmpty() || Output.IsEmpty() || (Apply && BackupRoot.IsEmpty())) return 2;
    if (Apply && !FPaths::IsUnderDirectory(FPaths::ConvertRelativePathToFull(BackupRoot),TEXT("F:/repositories/DIVE-validation"))) return 2;
    auto *PlayerClass=FindObject<UClass>(nullptr,TEXT("/Script/DIVERuntime.DIVEPlayerComponent"));
    UFunction *Cancel=PlayerClass ? PlayerClass->FindFunctionByName(TEXT("HandlePrimaryActionCanceled")) : nullptr;
    UBlueprint *BP=LoadObject<UBlueprint>(nullptr,*BlueprintPath);
    if (!Cancel || !BP) { UE_LOG(LogTemp,Error,TEXT("Current DIVE Player Cancel function and target Blueprint are required")); return 2; }
    struct FChange { UK2Node_CallFunction *Released; UEdGraphPin *Canceled; };
    TArray<FChange> Changes;
    TArray<UEdGraph *> Graphs; BP->GetAllGraphs(Graphs);
    for (auto *Graph : Graphs) for (UEdGraphNode *Node : Graph->Nodes)
        if (auto *Call=Cast<UK2Node_CallFunction>(Node))
            if (Call->FunctionReference.GetMemberName()==TEXT("HandlePrimaryActionReleased"))
            {
                auto *Owner=Call->FunctionReference.GetMemberParentClass();
                if (!Owner || !Owner->IsChildOf(PlayerClass)) continue;
                if (auto *Exec=Call->FindPin(UEdGraphSchema_K2::PN_Execute))
                    for (auto *Linked : Exec->LinkedTo)
                        if (Linked->PinName==TEXT("Canceled") && Linked->GetOwningNode()->GetClass()->GetName()==TEXT("K2Node_EnhancedInputAction"))
                            Changes.Add({Call,Linked});
            }
    const FString Filename=FPackageName::LongPackageNameToFilename(BP->GetPackage()->GetName(),FPackageName::GetAssetPackageExtension());
    if (!FPaths::IsUnderDirectory(FPaths::ConvertRelativePathToFull(Filename),FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir()))) return 2;
    TArray<TSharedPtr<FJsonValue>> Rows;
    int32 Errors=0;
    for (const auto &Change : Changes)
    {
        auto Row=MakeShared<FJsonObject>(); Row->SetStringField(TEXT("released"),Change.Released->GetPathName());
        Row->SetStringField(TEXT("source_pin"),Change.Canceled->GetOwningNode()->GetPathName()+TEXT(":Canceled"));
        Row->SetStringField(TEXT("replacement"),TEXT("HandlePrimaryActionCanceled"));
        Rows.Add(MakeShared<FJsonValueObject>(Row));
    }
    // Dry-run validates the exact graph in memory but never writes the package.
    for (const auto &Change : Changes)
    {
        auto *Graph=Change.Released->GetGraph();
        const auto *Schema=Graph->GetSchema();
        FGraphNodeCreator<UK2Node_CallFunction> Creator(*Graph);
        auto *Call=Creator.CreateNode(); Call->SetFromFunction(Cancel);
        Call->NodePosX=Change.Released->NodePosX; Call->NodePosY=Change.Released->NodePosY+120;
        Creator.Finalize();
        auto *OldExec=Change.Released->FindPin(UEdGraphSchema_K2::PN_Execute);
        auto *NewExec=Call->FindPin(UEdGraphSchema_K2::PN_Execute);
        auto *OldSelf=Change.Released->FindPin(UEdGraphSchema_K2::PN_Self);
        auto *NewSelf=Call->FindPin(UEdGraphSchema_K2::PN_Self);
        if (!OldExec || !NewExec || !OldSelf || !NewSelf) { ++Errors; break; }
        NewSelf->DefaultObject=OldSelf->DefaultObject; NewSelf->DefaultValue=OldSelf->DefaultValue;
        for (auto *Target : OldSelf->LinkedTo) if (!Schema->TryCreateConnection(Target,NewSelf)) ++Errors;
        Change.Canceled->BreakLinkTo(OldExec);
        if (!Schema->TryCreateConnection(Change.Canceled,NewExec)) ++Errors;
        if (auto *Then=Change.Released->FindPin(UEdGraphSchema_K2::PN_Then))
            for (auto *Next : Then->LinkedTo)
                if (!Schema->TryCreateConnection(Call->FindPin(UEdGraphSchema_K2::PN_Then),Next)) ++Errors;
    }
    FCompilerResultsLog Results; Results.bSilentMode=true;
    if (!Changes.IsEmpty())
    {
        FBlueprintEditorUtils::MarkBlueprintAsModified(BP);
        FKismetEditorUtilities::CompileBlueprint(BP,EBlueprintCompileOptions::SkipGarbageCollection,&Results);
        Errors+=Results.NumErrors;
    }
    if (Apply && Errors==0 && !Changes.IsEmpty())
    {
        FString Relative=FPaths::ConvertRelativePathToFull(Filename);
        FPaths::MakePathRelativeTo(Relative,*FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir()));
        const FString Backup=BackupRoot/TEXT("Content")/Relative;
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Backup),true);
        if (IFileManager::Get().FileExists(*Backup) || IFileManager::Get().Copy(*Backup,*Filename)!=COPY_OK) ++Errors;
        else
        {
            FSavePackageArgs Args; Args.TopLevelFlags=RF_Public|RF_Standalone; Args.SaveFlags=SAVE_NoError;
            if (!UPackage::SavePackage(BP->GetPackage(),BP,*Filename,Args)) ++Errors;
        }
    }
    auto Report=MakeShared<FJsonObject>(); Report->SetStringField(TEXT("blueprint"),BlueprintPath);
    Report->SetBoolField(TEXT("apply_requested"),Apply); Report->SetNumberField(TEXT("errors"),Errors);
    Report->SetNumberField(TEXT("changed_canceled_links"),Changes.Num());
    Report->SetNumberField(TEXT("compile_errors"),Results.NumErrors); Report->SetArrayField(TEXT("changes"),Rows);
    FString Json; FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Output),true);
    if (!FFileHelper::SaveStringToFile(Json,*Output,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) return 2;
    return Errors ? 1 : 0;
}
