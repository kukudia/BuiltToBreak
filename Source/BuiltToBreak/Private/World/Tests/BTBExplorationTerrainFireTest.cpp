// Checks that a player's actual turret fire carves a loaded cell on the formal Exploration map.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBSimulationSubsystem.h"
#include "Sim/BTBVehicle.h"
#include "Tests/AutomationEditorCommon.h"
#include "World/BTBWorldColumnActor.h"
#include "World/BTBWorldStage.h"

namespace
{
struct FTerrainFireSample
{
    TArray<FVector> OriginalSurfaces;
    FVector Surface = FVector::ZeroVector;
    FVector Inside = FVector::ZeroVector;
    bool bPrepared = false;
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckExplorationTerrainFire, FAutomationTestBase*, Test,
    TSharedRef<FTerrainFireSample>, Sample);

bool FCheckExplorationTerrainFire::Update()
{
    const bool bTimedOut = FPlatformTime::Seconds() - StartTime > 15.0;
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Stage = Mode ? Mode->GetStage() : nullptr;
    auto* Player = Mode ? Mode->GetPlayerVehicle() : nullptr;
    if (!IsValid(Stage) || !IsValid(Player))
    {
        if (bTimedOut)
        {
            Test->AddError(TEXT("Formal Exploration did not load a stage and player ship"));
        }
        return bTimedOut;
    }

    const double Cell = Stage->GetSettings().CellSizeCm;
    if (!Sample->bPrepared)
    {
        // The fixture supplies the held-trigger request. The regular input tick would clear it each frame.
        World->GetFirstPlayerController()->SetActorTickEnabled(false);
        const FVector Spawn = Stage->GetSpawnPositionCm();
        const FIntPoint GroundCell(FMath::FloorToInt(Spawn.X / Cell) + 10, FMath::FloorToInt(Spawn.Y / Cell) + 1);
        const int32 GroundZ = Stage->GetSurfaceZAt(GroundCell.X, GroundCell.Y);
        if (!Test->TestTrue(TEXT("The focus ring contains the sample terrain"), GroundZ != INDEX_NONE))
        {
            return true;
        }
        Sample->Surface = FVector(GroundCell.X + 0.5, GroundCell.Y + 0.5, GroundZ + 1.0) * Cell;
        Sample->Inside = Sample->Surface - FVector::UpVector * Cell * 0.5;
        if (!Test->TestTrue(TEXT("The struck cell starts solid"), Stage->GetCellAt(Sample->Inside) != 0))
        {
            return true;
        }
        for (int32 Y = GroundCell.Y - 2; Y <= GroundCell.Y + 2; ++Y)
        {
            for (int32 X = GroundCell.X - 2; X <= GroundCell.X + 2; ++X)
            {
                const int32 Z = Stage->GetSurfaceZAt(X, Y);
                if (Z != INDEX_NONE)
                {
                    Sample->OriginalSurfaces.Add(FVector(X + 0.5, Y + 0.5, Z + 1.0) * Cell);
                }
            }
        }
        // Hold a consistent firing pose while fixed simulation steps confirm the power request.
        Player->GetHull()->SetSimulatePhysics(false);
        Player->SetHoverRequested(false);
        Sample->bPrepared = true;
    }

    const FVector FiringPosition = Sample->Surface + FVector(-3000, 0, 1150);
    Player->SetActorLocationAndRotation(FiringPosition, FRotator(-16, 0, 0), false, nullptr,
        ETeleportType::TeleportPhysics);
    const FVector View = Sample->Surface + FVector::UpVector * Cell;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBTerrainFireTest), false, Player);
    Stage->FireExplorationTurrets(*Player, View, -FVector::UpVector, true);
    // Separate mounts and ballistic travel can strike adjacent cells around the camera reticle.
    const FVector* Carved = Sample->OriginalSurfaces.FindByPredicate([Stage, Cell](const FVector& Point)
    {
        return Stage->GetCellAt(Point - FVector::UpVector * Cell * 0.5) == 0;
    });
    if (!Carved)
    {
        if (bTimedOut)
        {
            FHitResult Aim;
            World->LineTraceSingleByChannel(Aim, View, Sample->Inside, ECC_Visibility, Query);
            const auto* Sim = World->GetSubsystem<UBTBSimulationSubsystem>();
            const auto Nodes = Sim->GetPowerNodes(Player->GetUnit());
            const auto States = Sim->GetPowerStates(Player->GetUnit());
            int32 Requested = 0;
            int32 Powered = 0;
            for (int32 Index = 0; Index < Nodes.Num(); ++Index)
            {
                Requested += Nodes[Index].bWorkRequested;
                Powered += States.IsValidIndex(Index) && States[Index].bWorking;
            }
            FVector Mount;
            if (Player->TryGetTurretWorldLocation(0, Mount))
            {
                FHitResult Shot;
                World->LineTraceSingleByChannel(Shot, Mount, Sample->Inside, ECC_Visibility, Query);
                Test->AddInfo(FString::Printf(TEXT("Aim %s:%s, mount trace %s:%s from %s. Power %d requested %d working."),
                    *GetNameSafe(Aim.GetActor()), *Aim.ImpactPoint.ToString(), *GetNameSafe(Shot.GetActor()),
                    *Shot.ImpactPoint.ToString(), *Mount.ToString(), Requested, Powered));
            }
            Test->AddError(TEXT("Sustained turret fire did not remove any terrain near the reticle"));
        }
        return bTimedOut;
    }

    FHitResult Hit;
    const bool bHit = World->LineTraceSingleByChannel(Hit, *Carved + FVector::UpVector * Cell,
        *Carved - FVector::UpVector * Cell * 4,
        ECC_Visibility, Query);
    Test->TestTrue(TEXT("The removed cell exposes lower terrain collision"),
        bHit && Cast<ABTBWorldColumnActor>(Hit.GetActor()) &&
        Hit.ImpactPoint.Z < Carved->Z - Cell * 0.5);
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckExplorationShipFire, FAutomationTestBase*, Test,
    TSharedRef<TWeakObjectPtr<ABTBVehicle>>, Target);

bool FCheckExplorationShipFire::Update()
{
    if (FPlatformTime::Seconds() - StartTime > 18)
    {
        Test->AddError(TEXT("Exploration trigger did not damage the hostile ship"));
        return true;
    }
    const auto* Context = GEditor->GetPIEWorldContext();
    auto* World = Context ? Context->World() : nullptr;
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Player = Mode ? Mode->GetPlayerVehicle() : nullptr;
    auto* Stage = Mode ? Mode->GetStage() : nullptr;
    if (!Player || !Stage)
    {
        return false;
    }
    const FVector Origin(0, 0, 40000);
    if (!Target->IsValid())
    {
        World->GetFirstPlayerController()->SetActorTickEnabled(false);
        Player->GetHull()->SetSimulatePhysics(false);
        Player->SetActorLocationAndRotation(Origin, FRotator::ZeroRotator);
        FActorSpawnParameters Params;
        Params.Owner = Stage;
        auto* Ship = World->SpawnActor<ABTBVehicle>(Origin + FVector(3500, 0, 250), FRotator::ZeroRotator, Params);
        FString Error;
        if (!Ship || !Ship->InitializeFromDesign(Player->GetDesign(), Player->GetCatalog(), Error))
        {
            Test->AddError(TEXT("Cannot assemble target ") + Error);
            return true;
        }
        Ship->bIsPlayerVehicle = false;
        Ship->GetHull()->SetSimulatePhysics(false);
        *Target = Ship;
    }
    auto* Enemy = Target->Get();
    const FVector Eye = Origin + FVector(-3200, 0, 1200);
    Stage->FireExplorationTurrets(*Player, Eye, (Enemy->GetCockpitLocation() - Eye).GetSafeNormal(), true);
    const auto& Damage = Enemy->GetDamageModel();
    return Damage.GetTotalDurability() < Damage.GetTotalMaxDurability();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FExplorationShipFire, "BTB.Editor.ExplorationShipFire",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FExplorationShipFire::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckExplorationShipFire(this, MakeShared<TWeakObjectPtr<ABTBVehicle>>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBExplorationTerrainFireTest, "BTB.Editor.ExplorationTerrainFire",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBExplorationTerrainFireTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckExplorationTerrainFire(this, MakeShared<FTerrainFireSample>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
