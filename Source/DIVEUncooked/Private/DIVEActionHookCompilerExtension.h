// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "BlueprintCompilerExtension.h"
#include "DIVEActionHookCompilerExtension.generated.h"
/** Prevent legacy or manually constructed BP call nodes from treating hooks as commands. */
UCLASS(Transient)
class UDIVEActionHookCompilerExtension : public UBlueprintCompilerExtension
{
	GENERATED_BODY()
  protected:
	virtual void ProcessBlueprintCompiled(const FKismetCompilerContext &Context,
	                                      const FBlueprintCompiledData &Data) override;
};
