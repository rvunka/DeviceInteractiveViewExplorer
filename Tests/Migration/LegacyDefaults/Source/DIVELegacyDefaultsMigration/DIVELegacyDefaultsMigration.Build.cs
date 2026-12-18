using UnrealBuildTool;
public class DIVELegacyDefaultsMigration : ModuleRules
{
    public DIVELegacyDefaultsMigration(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","AssetRegistry","Json","UnrealEd","BlueprintGraph","KismetCompiler"});
    }
}
