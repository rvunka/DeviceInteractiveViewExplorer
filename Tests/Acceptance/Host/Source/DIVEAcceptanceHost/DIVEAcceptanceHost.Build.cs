using UnrealBuildTool;
using System.Linq;
public class DIVEAcceptanceHost : ModuleRules
{
    public DIVEAcceptanceHost(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicIncludePaths.Add(ModuleDirectory);
        bool WithGrip = Target.ProjectFile != null && ProjectDescriptor.FromFile(Target.ProjectFile).Plugins.Any(P => P.Name == "GraspRigidbodyInertialPhysics" && P.bEnabled);
        PrivateDefinitions.Add("DIVE_ACCEPTANCE_WITH_GRIP=" + (WithGrip ? "1" : "0"));
        if (WithGrip) PrivateDependencyModuleNames.AddRange(new [] { "GRIPCore", "GRIPRuntime" });
        PublicDependencyModuleNames.AddRange(new [] { "Core", "CoreUObject", "Engine", "InputCore", "UMG", "SlateCore", "DIVECore", "DIVERuntime", "DIVEGRIPBridge", "Json" });
        if (Target.Platform == UnrealTargetPlatform.Win64 && Target.Configuration == UnrealTargetConfiguration.Development && !Target.bBuildDeveloperTools)
            AddEngineThirdPartyPrivateStaticDependencies(Target, "DirectShow");
    }
}
