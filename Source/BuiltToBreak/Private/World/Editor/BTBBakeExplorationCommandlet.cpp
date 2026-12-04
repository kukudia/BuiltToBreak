// Bakes the exploration host and delegates the editable outpost environment to its scene authoring code.
#include "World/Editor/BTBBakeExplorationCommandlet.h"

#if WITH_EDITOR
#include "Engine/World.h"
#include "FileHelpers.h"
#include "GameFramework/WorldSettings.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Misc/PackageName.h"
#include "World/Editor/ExplorationOutpost.h"
#endif

UBTBBakeExplorationCommandlet::UBTBBakeExplorationCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBTBBakeExplorationCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    FString HostPath(TEXT("/Game/BTB/Maps/L_Exploration"));
    FString ScenePath(TEXT("/Game/BTB/Maps/L_ExplorationOutpost"));
    FParse::Value(*Params, TEXT("Host="), HostPath);
    FParse::Value(*Params, TEXT("Scene="), ScenePath);
    if (HostPath == ScenePath || !FPackageName::IsValidLongPackageName(HostPath) ||
        !FPackageName::IsValidLongPackageName(ScenePath))
    {
        UE_LOG(LogTemp, Error, TEXT("Choose two distinct map package paths."));
        return 1;
    }

    // Existing map packages are the hand-editable source of truth. To preview another bake, use new paths.
    if (FParse::Param(*Params, TEXT("UpgradeSignalHousings")))
    {
        UWorld* Scene = UEditorLoadingAndSavingUtils::LoadMap(ScenePath);
        bool bChanged = false;
        if (!Scene || !BTB::Editor::UpgradeOutpostSignalHousings(*Scene, bChanged) ||
            (bChanged && !UEditorLoadingAndSavingUtils::SaveMap(Scene, ScenePath)))
        {
            UE_LOG(LogTemp, Error, TEXT("Could not update signal housings in %s."), *ScenePath);
            return 1;
        }
        UE_LOG(LogTemp, Display, TEXT("Signal housings %s in %s."), bChanged ? TEXT("saved") : TEXT("unchanged"), *ScenePath);
        return 0;
    }
    if (FParse::Param(*Params, TEXT("AddApproachMarkers")))
    {
        UWorld* Scene = FPackageName::DoesPackageExist(ScenePath)
            ? UEditorLoadingAndSavingUtils::LoadMap(ScenePath)
            : nullptr;
        bool bAdded = false;
        if (!Scene || !BTB::Editor::AddMissingOutpostApproachMarkers(*Scene, bAdded) ||
            (bAdded && !UEditorLoadingAndSavingUtils::SaveMap(Scene, ScenePath)))
        {
            UE_LOG(LogTemp, Error, TEXT("Could not add approach markers to %s."), *ScenePath);
            return 1;
        }
        UE_LOG(LogTemp, Display, TEXT("Approach markers %s in %s."),
            bAdded ? TEXT("saved") : TEXT("already exist"), *ScenePath);
        return 0;
    }
    if (!FPackageName::DoesPackageExist(ScenePath))
    {
        UWorld* Scene = UEditorLoadingAndSavingUtils::NewBlankMap(false);
        if (!Scene || !BTB::Editor::AuthorExplorationOutpost(*Scene) ||
            !UEditorLoadingAndSavingUtils::SaveMap(Scene, ScenePath))
        {
            UE_LOG(LogTemp, Error, TEXT("Could not save the exploration outpost: %s"), *ScenePath);
            return 1;
        }
    }
    if (!FPackageName::DoesPackageExist(HostPath))
    {
        UWorld* Host = UEditorLoadingAndSavingUtils::NewBlankMap(false);
        if (!Host)
        {
            return 1;
        }
        Host->GetWorldSettings()->DefaultGameMode = ABTBWorldGameMode::StaticClass();
        if (!UEditorLoadingAndSavingUtils::SaveMap(Host, HostPath))
        {
            return 1;
        }
    }
    if (!BTB::Editor::RefreshExplorationOutpostMaterials())
    {
        UE_LOG(LogTemp, Error, TEXT("Could not refresh exploration outpost material usage flags."));
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("BTBBakeExploration: %s and %s are available."), *HostPath, *ScenePath);
    return 0;
#else
    return 1;
#endif
}
