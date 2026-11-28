// Copyright (c) 2026. All Rights Reserved.

using UnrealBuildTool;

public class DIVERuntime : ModuleRules
{
	public DIVERuntime(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// UMG supplies the managed, pooled ListView entries; no dev/editor dependency.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"UMG",
			"DIVECore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore",
			"InputCore",
			"SharedPluginUtils"
		});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("DataValidation");
		}
	}
}
