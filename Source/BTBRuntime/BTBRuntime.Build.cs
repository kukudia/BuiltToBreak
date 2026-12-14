// Declares the runtime module with Engine support for world ownership.
using UnrealBuildTool;

public class BTBRuntime : ModuleRules
{
    public BTBRuntime(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.Add("Json");
        RuntimeDependencies.Add("$(ProjectDir)/Content/BTBText/*.json", StagedFileType.NonUFS);
    }
}
