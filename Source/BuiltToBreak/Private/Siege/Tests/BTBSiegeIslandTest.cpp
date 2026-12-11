// Exercises the official Meridian siege entry: the finite island boundary retires attackers that leave
// the playable area without paying a kill reward or ending the battle.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/ComboBoxString.h"
#include "Components/Button.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Misc/AutomationTest.h"
#include "Siege/BTBSiegeIsland.h"
#include "Siege/BTBSiegeStage.h"
#include "Sim/BTBVehicle.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBMainMenuWidget.h"

namespace
{
struct FIslandProbe
{
    int32 Step = 0;
    bool bCheckPilotDeath = false;
    FVector PilotViewLocation;
    FRotator PilotViewRotation;
    double WaitUntil = 0.0;
    int32 NoticesBefore = 0;
    int32 DeployedBefore = 0;
    int64 CoinsBefore = 0;
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckSiegeIslandBoundary, FAutomationTestBase*, Test,
    TSharedRef<FIslandProbe>, Probe);

bool FCheckSiegeIslandBoundary::Update()
{
    const double Now = FPlatformTime::Seconds();
    if (Now - StartTime > 90.0)
    {
        const FWorldContext* TimeoutContext = GEditor->GetPIEWorldContext();
        UWorld* TimeoutWorld = TimeoutContext ? TimeoutContext->World() : nullptr;
        auto* TimeoutMode = TimeoutWorld ? TimeoutWorld->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
        auto* TimeoutController = TimeoutWorld
            ? Cast<ABTBPlayablePlayerController>(TimeoutWorld->GetFirstPlayerController()) : nullptr;
        auto* TimeoutMenu = TimeoutController ? TimeoutController->GetMenuWidget() : nullptr;
        const bool bHasBase = TimeoutMenu && TimeoutMenu->GetWidgetFromName(TEXT("BaseCombo")) != nullptr;
        const bool bHasSiege = TimeoutMenu && TimeoutMenu->GetWidgetFromName(TEXT("SiegeButton")) != nullptr;
        Test->AddInfo(FString::Printf(TEXT("World=%s Mode=%s Controller=%s Menu=%s BaseCombo=%d SiegeButton=%d"),
            TimeoutWorld ? TEXT("yes") : TEXT("no"), TimeoutMode ? TEXT("yes") : TEXT("no"),
            TimeoutController ? TEXT("yes") : TEXT("no"), TimeoutMenu ? TEXT("yes") : TEXT("no"),
            bHasBase ? 1 : 0, bHasSiege ? 1 : 0));
        Test->AddError(FString::Printf(TEXT("Siege island boundary check timed out at step %d"), Probe->Step));
        return true;
    }
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    if (!World)
    {
        return false;
    }

    auto* Mode = World->GetAuthGameMode<ABTBWorldGameMode>();

    if (Probe->Step == 0)
    {
        auto* Controller = Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController());
        auto* Menu = Controller ? Controller->GetMenuWidget() : nullptr;
        auto* Base = Menu ? Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("BaseCombo"))) : nullptr;
        auto* Entry = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("SiegeButton"))) : nullptr;
        if (!Base || !Entry)
        {
            return false;
        }
        Base->SetSelectedOption(TEXT("Meridian Airworks  [Example]"));
        if (!Test->TestTrue(TEXT("The formal Meridian siege entry is available"), Entry->GetIsEnabled()))
        {
            return true;
        }
        Entry->OnClicked.Broadcast();
        Probe->Step = 1;
        return false;
    }

    // The formal entry restarts the world into the world game mode before the stage exists.
    auto* Stage = Mode ? Mode->GetSiegeStage() : nullptr;
    if (!Stage || !Stage->IsStageReady())
    {
        return false;
    }
    const ABTBSiegeIsland* Island = Stage->GetIsland();
    if (!Island || !Island->IsGenerated())
    {
        return false;
    }
    const BTB::Siege::FIslandBounds& Bounds = Island->GetPlayableBounds();

    if (Probe->Step == 1)
    {
        Test->TestTrue(TEXT("Island bounds are usable"), Bounds.IsValid());
        // The 192 m minimum island keeps a 12 m rim margin, so the 130 m wave ring must clamp.
        const FVector Spawn = Bounds.SpawnPositionCm(0.0, 13000.0);
        Test->TestTrue(TEXT("Ring spawn stays inside the island"),
            FMath::Abs(Spawn.X - Bounds.CenterCm.X) < Bounds.HalfCm.X);
        Test->TestTrue(TEXT("Ring spawn floats above the surface"), Spawn.Z > Bounds.CenterCm.Z);
        Test->TestFalse(TEXT("The deployed core starts inside the island"), Island->BeyondRecovery(Bounds.CenterCm));
        Test->TestTrue(TEXT("The void below the island is out of recovery"),
            Island->BeyondRecovery(Bounds.CenterCm - FVector(0.0, 0.0, Bounds.VoidDistanceCm + 500.0f)));

        FString Status;
        if (!Test->TestTrue(TEXT("Deploy the Finch in bay 1"), Stage->DeployDefender(0, Status)))
        {
            Test->AddInfo(Status);
            return true;
        }
        if (!Test->TestTrue(TEXT("Begin the production wave"), Stage->BeginWave(Status)))
        {
            Test->AddInfo(Status);
            return true;
        }
        Probe->NoticesBefore = Stage->GetCombatNotices().Num();
        Probe->CoinsBefore = Stage->GetMatch().GetCoins();
        Probe->WaitUntil = Now + 25.0;
        Probe->Step = Probe->bCheckPilotDeath ? 5 : 2;
        return false;
    }

    if (Probe->Step == 5)
    {
        if (!Stage->HasPilotableDefender())
        {
            if (Now > Probe->WaitUntil)
            {
                Test->AddError(TEXT("No ally cleared its launch route for camera takeover."));
                return true;
            }
            return false;
        }
        auto* Controller = World->GetFirstPlayerController();
        for (TActorIterator<ABTBVehicle> Ship(World); Ship; ++Ship)
        {
            if (Stage->IsDefenderPilotable(*Ship))
            {
                Stage->RegisterHullClick(*Controller, *Ship, Now);
                Probe->Step = 6;
                break;
            }
        }
        return false;
    }
    if (Probe->Step == 6)
    {
        auto* Ship = Stage->GetPilotedShip();
        if (!Test->TestNotNull(TEXT("The camera follows a piloted ally before cockpit loss"), Ship))
        {
            return true;
        }
        World->GetFirstPlayerController()->GetPlayerViewPoint(Probe->PilotViewLocation, Probe->PilotViewRotation);
        Test->TestTrue(TEXT("Apply fatal cockpit damage to the piloted ally"),
            Ship->ApplyWeaponHit(Ship->GetCockpitLocation(), 1.0e6f, World->GetTimeSeconds()));
        // Resolve the loss before another camera update, as in a pre-physics Siege tick.
        Stage->Tick(0.0f);
        Probe->Step = 7;
        return false;
    }
    if (Probe->Step == 7)
    {
        auto* Controller = World->GetFirstPlayerController();
        FVector Location;
        FRotator Rotation;
        Controller->GetPlayerViewPoint(Location, Rotation);
        Test->TestTrue(TEXT("After a complete frame the destroyed pilot's view remains fixed in world space"),
            Stage->IsFreeSpectator() && !Stage->GetSpectatorShip() && !Stage->GetPilotedShip() &&
            Location.Equals(Probe->PilotViewLocation, 0.1) && Rotation.Equals(Probe->PilotViewRotation, 0.1));
        return true;
    }

    if (Probe->Step == 2)
    {
        if (Stage->GetAttackerCount() <= 0)
        {
            if (Now > Probe->WaitUntil)
            {
                Test->AddError(TEXT("No attacker spawned for the island check"));
                return true;
            }
            return false;
        }
        // Drop every live attacker past the void plane through the existing test teleport hook.
        Stage->TeleportAttackersForSalvageTest(Bounds.CenterCm - FVector(0.0, 0.0, Bounds.VoidDistanceCm + 500.0f),
            0.0f, 0.0f);
        Probe->WaitUntil = Now + 15.0;
        Probe->Step = 3;
        return false;
    }

    if (Probe->Step == 4)
    {
        // The stage checks the same island limits every tick for live, undocked defenders.
        if (Stage->GetDeployedCount() > 0)
        {
            if (Now > Probe->WaitUntil)
            {
                Test->AddError(TEXT("The defender below the island was not scrapped"));
                return true;
            }
            return false;
        }
        Test->TestTrue(TEXT("The defender below the island is scrapped"), Probe->DeployedBefore > 0);
        Test->TestTrue(TEXT("The battle continues after the defender is scrapped"),
            Stage->GetMatch().GetPhase() == BTB::Siege::EPhase::Battle);
        return true;
    }

    // The shared wave director retires the stranded hulls on its next tick.
    if (Stage->GetAttackerCount() > 0)
    {
        if (Now > Probe->WaitUntil)
        {
            Test->AddError(TEXT("Attackers below the island were not retired"));
            return true;
        }
        return false;
    }
    Test->TestTrue(TEXT("Stranded hulls pay no kill reward"), Stage->GetMatch().GetCoins() == Probe->CoinsBefore);
    Test->TestTrue(TEXT("Stranded hulls add no combat banner"),
        Stage->GetCombatNotices().Num() == Probe->NoticesBefore);
    Test->TestTrue(TEXT("The battle continues after the escape"),
        Stage->GetMatch().GetPhase() == BTB::Siege::EPhase::Battle);
    Test->TestFalse(TEXT("The base core remains inside the island"), Island->BeyondRecovery(Bounds.CenterCm));

    // Unity SiegeIsland also retires defenders whose cockpit leaves the finite island.
    Probe->DeployedBefore = Stage->GetDeployedCount();
    if (!Test->TestTrue(TEXT("A live defender remains for the boundary check"), Probe->DeployedBefore > 0))
    {
        return true;
    }
    Stage->TeleportDefendersForTest(Bounds.CenterCm - FVector(0.0, 0.0, Bounds.VoidDistanceCm + 500.0f));
    Probe->WaitUntil = Now + 10.0;
    Probe->Step = 4;
    return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegeIslandTest, "BTB.Editor.SiegeIslandBoundary",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSiegeIslandTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckSiegeIslandBoundary(this, MakeShared<FIslandProbe>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegePilotDeathCameraTest, "BTB.Editor.SiegePilotDeathCamera",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSiegePilotDeathCameraTest::RunTest(const FString& Parameters)
{
    auto Probe = MakeShared<FIslandProbe>();
    Probe->bCheckPilotDeath = true;
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckSiegeIslandBoundary(this, Probe));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
