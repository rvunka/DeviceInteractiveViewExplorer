// Copyright (c) 2026. All Rights Reserved.
#include "DIVEActionHookCompilerExtension.h"
#include "DIVEDeviceAction.h"
#include "Engine/Blueprint.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_BaseAsyncTask.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CallParentFunction.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "KismetCompiler.h"
namespace
{
bool IsMutationHook(FName Name)
{
	return Name == TEXT("Execute") || Name == TEXT("BeginInteraction") || Name == TEXT("UpdateInteraction") ||
	       Name == TEXT("EndInteraction");
}
bool IsMatchingParent(const UK2Node_CallFunction *Call, const UBlueprint *BP, FName Name)
{
	if (!Call->IsA<UK2Node_CallParentFunction>() || !BP->ParentClass ||
	    !BP->ParentClass->IsChildOf(UDIVEDeviceAction::StaticClass()))
		return false;
	const UEdGraph *Top = Call->GetGraph();
	while (const auto *Parent = Top->GetTypedOuter<UEdGraph>())
		Top = Parent;
	if (Top->GetFName() == Name)
		return true; // Function override, including collapsed subgraphs.
	TSet<const UEdGraphNode *> Seen;
	bool bFoundOverride = false, bForeignEntry = false;
	TFunction<void(const UEdGraphNode *)> Visit = [&](const UEdGraphNode *Node) {
		if (!Node || Seen.Contains(Node))
			return;
		Seen.Add(Node);
		if (const auto *Event = Cast<UK2Node_Event>(Node))
		{
			if (Event->bOverrideFunction && Event->EventReference.GetMemberName() == Name)
				bFoundOverride = true;
			else
				bForeignEntry = true;
			return;
		}
		if (Node->IsA<UK2Node_FunctionEntry>())
		{
			bForeignEntry = true;
			return;
		}
		bool bHadInput = false;
		for (const auto *Pin : Node->Pins)
			if (Pin->Direction == EGPD_Input && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
				for (const auto *Link : Pin->LinkedTo)
				{
					bHadInput = true;
					Visit(Link->GetOwningNode());
				}
		if (!bHadInput && Node->GetGraph() != Top)
			Visit(Cast<UEdGraphNode>(Node->GetGraph()->GetOuter()));
	};
	Visit(Call);
	return bFoundOverride && !bForeignEntry;
}
} // namespace
void UDIVEActionHookCompilerExtension::ProcessBlueprintCompiled(const FKismetCompilerContext &Context,
                                                                const FBlueprintCompiledData &)
{
	if (!Context.Blueprint)
		return;
	const bool bActionBP =
	    Context.Blueprint->ParentClass && Context.Blueprint->ParentClass->IsChildOf(UDIVEDeviceAction::StaticClass());
	TArray<UEdGraph *> Graphs;
	Context.Blueprint->GetAllGraphs(Graphs);
	for (auto *Graph : Graphs)
		for (UEdGraphNode *Node : Graph->Nodes)
		{
			const auto *Call = Cast<UK2Node_CallFunction>(Node);
			const auto *Function = Call ? Call->GetTargetFunction() : nullptr;
			if (bActionBP &&
			    (Node->IsA<UK2Node_BaseAsyncTask>() || (Function && Function->HasMetaData(TEXT("Latent")))))
				Context.MessageLog.Error(TEXT("DIVE action hooks are synchronous; latent/async @@ must be moved to the "
				                              "host, which submits commands using its handle."),
				                         Node);
			if (!Function || !Function->GetOwnerClass()->IsChildOf(UDIVEDeviceAction::StaticClass()))
				continue;
			const FName Name = Function->GetFName();
			if (IsMutationHook(Name) && !IsMatchingParent(Call, Context.Blueprint, Name))
				Context.MessageLog.Error(
				    TEXT("DIVE mutation hook @@ is executor-only. Use Inspectable.ExecuteAction or Prepare/Submit; "
				         "Call Parent is allowed only inside the matching override."),
				    Call);
		}
}
