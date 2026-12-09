// Copyright (c) 2026. All Rights Reserved.

using UnrealBuildTool;

public class DIVERuntimeDev : ModuleRules
{
	public DIVERuntimeDev(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"UMG",
			"DIVECore",
			"DIVERuntime"
		});

		PrivateDependencyModuleNames.AddRange(new [] { "Json", "Slate", "SlateCore", "RenderCore", "RHI", "SharedPluginUtils" });

		// Dump console lives in DIVEUncooked (UnrealEd). Instantiating that module
		// from a game target constructor pulls UnrealEd and fails makefile generation.
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("DIVEUncooked");
			PrivateDependencyModuleNames.Add("UnrealEd");
			PrivateDependencyModuleNames.Add("DataValidation");
		}

		// Project wiring acceptance uses an explicit Pawn path; it contains no project asset defaults.
		// GRIP is DIVEGRIPBridge-only. Linking GRIPRuntime here would force Optional GRIP on this .uplugin.
	}
}
