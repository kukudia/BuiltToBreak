// Declares the BTBAudio runtime module: bus routing, voice limiting and synthesized one-shot SFX.
using UnrealBuildTool;

public class BTBAudio : ModuleRules
{
    public BTBAudio(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "BTBRuntime" });
        PrivateDependencyModuleNames.AddRange(new[] { "AudioMixer", "AudioExtensions" });
    }
}
