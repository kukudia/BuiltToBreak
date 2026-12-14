// Covers the production pause overlay and its restart path on the world controller.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Audio/AudioMix.h"
#include "BTBAudioSubsystem.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Gameplay/BTBGameSettings.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Gameplay/BTBWorldPlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBPauseWidget.h"
#include "UI/Settings/BTBSettingsWidget.h"

namespace
{
struct FPauseProbe
{
    int32 Step = 0;
    double StepStartedAt = 0.0;
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckPauseMenu, FAutomationTestBase*, Test,
    TSharedRef<FPauseProbe>, Probe);

bool FCheckPauseMenu::Update()
{
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    if (!World)
    {
        if (FPlatformTime::Seconds() - StartTime > 60.0)
        {
            Test->AddError(TEXT("Exploration PIE did not start"));
            return true;
        }
        return false;
    }

    if (Probe->Step == 0)
    {
        ABTBWorldPlayerController* Controller = Cast<ABTBWorldPlayerController>(World->GetFirstPlayerController());
        if (!Test->TestNotNull(TEXT("The world controller owns the pause overlay"), Controller))
        {
            return true;
        }
        Test->TestFalse(TEXT("Pause starts closed"), Controller->IsPauseMenuOpen());
        Controller->TogglePause();
        Test->TestTrue(TEXT("The pause overlay opens"), Controller->IsPauseMenuOpen());
        Test->TestTrue(TEXT("Opening the overlay pauses the world"), UGameplayStatics::IsGamePaused(World));
        Controller->TogglePause();
        Test->TestFalse(TEXT("The pause overlay closes"), Controller->IsPauseMenuOpen());
        Test->TestFalse(TEXT("Closing the overlay resumes the world"), UGameplayStatics::IsGamePaused(World));

        Controller->TogglePause();
        Test->TestTrue(TEXT("The overlay reopens"), Controller->IsPauseMenuOpen());

        // Settings persist through the save game; restore the original values afterwards.
        if (UBTBGameSettings* Original = UBTBGameSettings::LoadOrCreate())
        {
            const float OldVolume = Original->MasterVolume;
            const float OldSensitivity = Original->MouseSensitivity;
            Controller->OpenSettings();
            auto* Settings = Controller->SettingsPage.Get();
            if (!Test->TestNotNull(TEXT("Pause opens shared settings"), Settings))
            {
                return true;
            }
            Test->TestTrue(TEXT("Settings replace the overlay while paused"), Settings->IsInViewport() &&
                !Controller->PauseWidget->IsVisible() && UGameplayStatics::IsGamePaused(World));
            Settings->DraftVolume = OldVolume > 0.5f ? 0.25f : 0.75f;
            Settings->DraftSensitivity = OldSensitivity > 1.0f ? 0.5f : 2.0f;
            Settings->ApplyChanges();
            if (Settings->IsAwaitingConfirmation())
            {
                Settings->ConfirmChanges();
            }
            Controller->TogglePause();
            Test->TestTrue(TEXT("Back returns to pause, keeping the world paused"),
                !Controller->SettingsPage && Controller->PauseWidget->IsVisible() && UGameplayStatics::IsGamePaused(World));
            UBTBGameSettings* Updated = UBTBGameSettings::LoadOrCreate();
            Test->TestTrue(TEXT("The master volume persists"),
                Updated && FMath::IsNearlyEqual(Updated->MasterVolume, Settings->DraftVolume, 0.001f));
            Test->TestTrue(TEXT("The look sensitivity persists"),
                Updated && FMath::IsNearlyEqual(Updated->MouseSensitivity, Settings->DraftSensitivity, 0.001f));
            Test->TestTrue(TEXT("The controller applies the saved sensitivity"),
                Updated && FMath::IsNearlyEqual(Controller->GetMouseSensitivity(), Updated->MouseSensitivity, 0.001f));
            UBTBAudioSubsystem* Audio = World->GetGameInstance()
                ? World->GetGameInstance()->GetSubsystem<UBTBAudioSubsystem>() : nullptr;
            Test->TestTrue(TEXT("The master audio bus follows the saved volume"),
                Audio && Updated && FMath::IsNearlyEqual(Audio->GetMixer().GetBusGain(BTB::Audio::EAudioBus::Master),
                    Updated->MasterVolume, 0.001f));
            Original->Save();
            Original->Apply(World);
        }

        Controller->ResumeGame();
        Test->TestFalse(TEXT("Resume closes the overlay"), Controller->IsPauseMenuOpen());
        Test->TestFalse(TEXT("Resume unpauses the world"), UGameplayStatics::IsGamePaused(World));

        Controller->TogglePause();
        Test->TestTrue(TEXT("The overlay opens for restart"), Controller->IsPauseMenuOpen());
        Controller->RestartFromPause();
        Probe->Step = 1;
        Probe->StepStartedAt = FPlatformTime::Seconds();
        return false;
    }

    auto* Mode = World->GetAuthGameMode<ABTBWorldGameMode>();
    if (!Mode || !Mode->GetPlayerVehicle() || Mode->IsExplorationLost())
    {
        if (FPlatformTime::Seconds() - Probe->StepStartedAt > 60.0)
        {
            Test->AddError(TEXT("Restart did not return to a live exploration"));
            return true;
        }
        return false;
    }
    auto* Controller = Cast<ABTBWorldPlayerController>(World->GetFirstPlayerController());
    Test->TestTrue(TEXT("Restart reopens a live exploration"),
        Controller != nullptr && !Controller->IsPauseMenuOpen() && !UGameplayStatics::IsGamePaused(World) &&
        Mode->GetPlayerVehicle() != nullptr);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBPauseMenuTest, "BTB.Editor.PauseMenu",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBPauseMenuTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckPauseMenu(this, MakeShared<FPauseProbe>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
