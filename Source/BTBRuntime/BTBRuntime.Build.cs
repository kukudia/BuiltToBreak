// Declares the runtime module and its private JSON dependency.
using UnrealBuildTool;

public class BTBRuntime : ModuleRules
{
    public BTBRuntime(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.Add("Core");
        PrivateDependencyModuleNames.Add("Json");
    }
}
