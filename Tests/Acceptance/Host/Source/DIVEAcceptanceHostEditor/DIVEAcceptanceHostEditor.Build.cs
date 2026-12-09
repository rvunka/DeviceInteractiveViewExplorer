using UnrealBuildTool;
public class DIVEAcceptanceHostEditor : ModuleRules
{
    public DIVEAcceptanceHostEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new [] { "Core", "CoreUObject", "Engine", "UMG", "Slate", "SlateCore", "InputCore", "UnrealEd", "BlueprintGraph", "KismetCompiler", "DIVECore", "DIVERuntime", "DIVEUncooked", "DIVEAcceptanceHost" });
    }
}
