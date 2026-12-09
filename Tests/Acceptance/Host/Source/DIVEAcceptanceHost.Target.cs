using UnrealBuildTool;
public class DIVEAcceptanceHostTarget : TargetRules
{
    public DIVEAcceptanceHostTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        bBuildDeveloperTools = false;
        bOverrideBuildEnvironment = true;
        ExtraModuleNames.Add("DIVEAcceptanceHost");
    }
}
