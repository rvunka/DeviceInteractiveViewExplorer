// Copyright (c) 2026. All Rights Reserved.

using UnrealBuildTool;
using System;
using System.Linq;
using EpicGames.Core;
using UnrealBuildBase;

public class DIVEGRIPBridge : ModuleRules
{
	public DIVEGRIPBridge(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DIVECore",
			"DIVERuntime"
		});

		// Conditional GRIP link (§7 / §6.2.9).
		if (IsPluginEnabledForTarget(Target, "GraspRigidbodyInertialPhysics"))
		{
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"GRIPCore",
				"GRIPRuntime"
			});
			PrivateDependencyModuleNames.Add("SharedPluginUtils");
			PrivateDefinitions.Add("DIVE_GRIP_BRIDGE_WITH_GRIP=1");
		}
		else
		{
			PrivateDefinitions.Add("DIVE_GRIP_BRIDGE_WITH_GRIP=0");
		}
	}

	static bool IsPluginEnabledForTarget(ReadOnlyTargetRules Target, string PluginName)
	{
		if (Target.DisablePlugins != null
			&& Target.DisablePlugins.Any(Name =>
				string.Equals(Name, PluginName, StringComparison.OrdinalIgnoreCase)))
		{
			return false;
		}

		ProjectDescriptor Project = Target.ProjectFile != null
			? ProjectDescriptor.FromFile(Target.ProjectFile) : null;

		System.Collections.Generic.List<PluginInfo> Available = Plugins.ReadAvailablePlugins(
			Unreal.EngineDirectory,
			Target.ProjectFile?.Directory,
			Project?.AdditionalPluginDirectories);
		PluginInfo Found = Available.FirstOrDefault(Plugin =>
			string.Equals(Plugin.Name, PluginName, StringComparison.OrdinalIgnoreCase));
		if (Found == null || !Found.Descriptor.SupportsTargetPlatform(Target.Platform))
		{
			return false;
		}

		bool ExplicitTargetEnable = Target.EnablePlugins != null
			&& Target.EnablePlugins.Any(Name => string.Equals(Name, PluginName, StringComparison.OrdinalIgnoreCase));
		PluginReferenceDescriptor Reference = Project?.Plugins?.FirstOrDefault(Plugin =>
			string.Equals(Plugin.Name, PluginName, StringComparison.OrdinalIgnoreCase));
		if (!ExplicitTargetEnable)
		{
			if (Reference != null)
			{
				if (!Reference.IsEnabledForPlatform(Target.Platform)
					|| !Reference.IsEnabledForTarget(Target.Type)
					|| !Reference.IsEnabledForTargetConfiguration(Target.Configuration))
				{
					return false;
				}
			}
			else if (!Found.IsEnabledByDefault(!(Project?.DisableEnginePluginsByDefault ?? false)))
			{
				return false;
			}
		}

		// A plugin can be enabled while its gameplay modules are filtered out of this target.
		return new string[] { "GRIPCore", "GRIPRuntime" }.All(ModuleName =>
			Found.Descriptor.Modules != null && Found.Descriptor.Modules.Any(Module =>
				Module.Name == ModuleName && Module.IsCompiledInConfiguration(
					Target.Platform, Target.Configuration, Target.Name, Target.Type,
					Target.bBuildDeveloperTools, Target.bBuildRequiresCookedData, Target.Architectures)));
	}
}
