// Copyright (c) 2026. All Rights Reserved.

#include "DIVEUncookedModule.h"
#include "DIVEActionHookCompilerExtension.h"
#include "BlueprintCompilationManager.h"
#include "Engine/Blueprint.h"

#include "K2Nodes/DIVEActionEventNodeShared.h"
#include "Modules/ModuleManager.h"

void FDIVEUncookedModule::StartupModule()
{
	FBlueprintCompilationManager::RegisterCompilerExtension(UBlueprint::StaticClass(),
	                                                        NewObject<UDIVEActionHookCompilerExtension>());
}

void FDIVEUncookedModule::ShutdownModule()
{
	DIVEUncooked_UninstallActionClassMenuRefreshHooks();
}

IMPLEMENT_MODULE(FDIVEUncookedModule, DIVEUncooked);
