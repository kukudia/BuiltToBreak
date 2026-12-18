// Copyright Epic Games, Inc. All Rights Reserved.

// Declares the game module and editor-only dependencies.
using UnrealBuildTool;

public class BuiltToBreak : ModuleRules
{
	public BuiltToBreak(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "UMG", "Slate", "SlateCore", "DeveloperSettings" });

		PrivateDependencyModuleNames.AddRange(new string[] { "BTBRuntime", "BTBAudio", "Json", "PhysicsCore", "RHI", "ProceduralMeshComponent", "Niagara" });
		RuntimeDependencies.Add("$(ProjectDir)/Docs/Migration/Fixtures/Finch.design.json", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Docs/Migration/Fixtures/SalvageFinch.design.json", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Docs/Migration/Fixtures/SiegeAttackers/*.json", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Content/Demo/Vehicles/*.json", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Content/Demo/Bases/*.json", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Content/Demo/Buildings/*.json", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Docs/Migration/Fixtures/MeridianAirworks.layout.json", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Docs/Migration/Fixtures/SiegeBases/StarterBastion.layout.json", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Docs/Migration/Fixtures/SiegeBases/SkylineLogistics.layout.json", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Docs/Migration/Fixtures/SiegeBases/TwinFoundry.layout.json", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Content/Slate/Fonts/OFL.txt", StagedFileType.NonUFS);
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicSystemLibraries.Add("dxgi.lib");
		}

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("PropertyEditor");
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "MeshDescription", "StaticMeshDescription", "AssetRegistry", "AssetTools" });
		}

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
