using UnrealBuildTool;
public class DIVEAcceptanceHostEditorTarget : TargetRules
{
    public DIVEAcceptanceHostEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("DIVEAcceptanceHost");
    }
}
