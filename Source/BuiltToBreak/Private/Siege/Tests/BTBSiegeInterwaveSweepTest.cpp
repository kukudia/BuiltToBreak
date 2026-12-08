// Exercises the formal Meridian siege entry through one cleared wave: enemy debris left on the field is
// recycled by the inter-wave salvage sweep and the sweep retires itself afterwards.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Siege/BTBSiegeStage.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBMainMenuWidget.h"
#include "UnrealClient.h"

namespace
{
struct FSweepProbe
{
    int32 Step = 0;
    double WaitUntil = 0.0;
    bool bShotRequested = false;
    FString ShotPath;
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckSiegeInterwaveSweep, FAutomationTestBase*, Test,
    TSharedRef<FSweepProbe>, Probe);

bool FCheckSiegeInterwaveSweep::Update()
{
    const double Now = FPlatformTime::Seconds();
    if (Now - StartTime > 120.0)
    {
        Test->AddError(FString::Printf(TEXT("Siege inter-wave sweep check timed out at step %d"), Probe->Step));
        return true;
    }
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    if (!World)
    {
        return false;
    }
    auto* Mode = World->GetAuthGameMode<ABTBWorldGameMode>();

    if (Probe->Step == 5)
    {
        // The capture path writes asynchronously; the test ends only once the evidence exists.
        if (IFileManager::Get().FileExists(*Probe->ShotPath))
        {
            Test->AddInfo(FString::Printf(TEXT("Scan screenshot: %s"), *Probe->ShotPath));
            return true;
        }
        if (Now > Probe->WaitUntil)
        {
            Test->AddError(FString::Printf(TEXT("Scan screenshot was not written: %s"), *Probe->ShotPath));
            return true;
        }
        return false;
    }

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

    auto* Stage = Mode ? Mode->GetSiegeStage() : nullptr;
    if (!Stage || !Stage->IsStageReady())
    {
        return false;
    }

    if (Probe->Step == 1)
    {
        // The formal entry keeps the shared ten second display period; the test only shortens the wait.
        Stage->SweepMinimumFragmentLifetimeSeconds = 0.5f;
        // This fixture measures the salvage sweep, not the weather gate: keep the wave clearable.
        Stage->WaveWeatherChance = 0.0f;
        FString Status;
        if (!Test->TestTrue(TEXT("Deploy the Finch in bay 1"), Stage->DeployDefender(0, Status)) ||
            !Test->TestTrue(TEXT("Begin the production wave"), Stage->BeginWave(Status)))
        {
            Test->AddInfo(Status);
            return true;
        }
        Probe->WaitUntil = Now + 25.0;
        Probe->Step = 2;
        return false;
    }

    if (Probe->Step == 2)
    {
        if (Stage->GetAttackerCount() <= 0)
        {
            if (Now > Probe->WaitUntil)
            {
                Test->AddError(TEXT("No attacker spawned for the sweep check"));
                return true;
            }
            return false;
        }
        // Destroying through the weapon path leaves real enemy debris on the field.
        if (!Test->TestTrue(TEXT("Attackers are destroyed"), Stage->DestroyAttackers() > 0))
        {
            return true;
        }
        Probe->WaitUntil = Now + 60.0;
        Probe->Step = 3;
        return false;
    }

    if (Probe->Step == 3)
    {
        // The wave keeps spawning until its quota is met, so keep clearing it like the refit test does.
        if (Stage->GetMatch().GetPhase() == BTB::Siege::EPhase::Battle && Stage->GetAliveAttackerCount() > 0)
        {
            Stage->DestroyAttackers();
        }
        const BTB::Siege::EPhase Phase = Stage->GetMatch().GetPhase();
        const bool bRefit = Phase == BTB::Siege::EPhase::Returning || Phase == BTB::Siege::EPhase::Intermission;
        if (!bRefit)
        {
            if (Now > Probe->WaitUntil)
            {
                Test->AddError(TEXT("The wave never cleared"));
                return true;
            }
            return false;
        }

        if (Stage->IsSweepActive() || Stage->GetSweepRetiredGroups() > 0)
        {
            Probe->Step = 4;
            Probe->WaitUntil = Now + 30.0;
            return false;
        }
        if (Now > Probe->WaitUntil)
        {
            Test->AddError(FString::Printf(TEXT("The inter-wave sweep never started (wave %d)"),
                Stage->GetMatch().GetWave()));
            return true;
        }
        return false;
    }

    // The band has crossed and nothing is pending, so the sweep retires itself.
    if (Stage->IsSweepActive())
    {
        if (Stage->IsSweepActive() && Stage->GetSweepProgress() >= 0.5f && !Probe->bShotRequested)
        {
            // Keep one frame of the live scan as evidence; the file is checked before the test ends.
            Probe->bShotRequested = true;
            Probe->ShotPath = FPaths::ConvertRelativePathToFull(
                FPaths::ProjectSavedDir() / TEXT("Screenshots/SiegeInterwaveSweep.png"));
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(Probe->ShotPath), true);
            FScreenshotRequest::RequestScreenshot(Probe->ShotPath, true, false);
        }        if (Now > Probe->WaitUntil)
        {
            Test->AddError(TEXT("The inter-wave sweep did not finish"));
            return true;
        }
        return false;
    }
    Test->TestTrue(TEXT("The sweep recycled enemy modules"), Stage->GetSweepRetiredModules() > 0);
    Test->TestEqual(TEXT("Nothing remains pending"), Stage->GetSweepPendingGroups(), 0);
    if (Probe->bShotRequested && !IFileManager::Get().FileExists(*Probe->ShotPath))
    {
        Probe->Step = 5;
        Probe->WaitUntil = Now + 20.0;
        return false;
    }
    if (Probe->bShotRequested)
    {
        Test->AddInfo(FString::Printf(TEXT("Scan screenshot: %s"), *Probe->ShotPath));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegeInterwaveSweepTest, "BTB.Editor.SiegeInterwaveSweep",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSiegeInterwaveSweepTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckSiegeInterwaveSweep(this, MakeShared<FSweepProbe>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
