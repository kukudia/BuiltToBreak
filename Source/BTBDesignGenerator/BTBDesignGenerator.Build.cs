using UnrealBuildTool;

public class BTBDesignGenerator : ModuleRules
{
    public BTBDesignGenerator(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "BTBRuntime" });
    }
}
