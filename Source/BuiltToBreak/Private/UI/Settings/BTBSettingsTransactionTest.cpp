// Exercise the real video rollback and preference store only in an isolated Editor profile.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "UI/Settings/BTBSettingsWidget.h"

#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "Gameplay/BTBGameSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSettingsTransactionTest, "BTB.Editor.SettingsTransaction",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBTBSettingsTransactionTest::RunTest(const FString& Parameters)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen")) ||
        !FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()).Contains(TEXT("/Saved/Automation/")))
    {
        AddWarning(TEXT("Settings transaction requires the isolated Tools/CI/verify.ps1 profile."));
        return true;
    }

    auto* Page = NewObject<UBTBSettingsWidget>();
    Page->Open();
    auto* Video = GEngine->GetGameUserSettings();
    const auto OriginalSize = Video->GetScreenResolution();
    const auto OriginalMode = Video->GetFullscreenMode();
    auto* Original = UBTBGameSettings::LoadOrCreate();
    Page->DraftLanguage = Original->Language == TEXT("en") ? TEXT("zh-Hans") : TEXT("en");
    Page->DraftResolution = OriginalSize == FIntPoint(1280, 720) ? FIntPoint(1600, 900) : FIntPoint(1280, 720);
    Page->DraftMode = EWindowMode::Windowed;
    Page->ApplyChanges();
    TestTrue(TEXT("Display changes need confirmation"), Page->IsAwaitingConfirmation());
    Page->CancelChanges();
    TestTrue(TEXT("Cancel restores display mode and size"), Video->GetScreenResolution() == OriginalSize &&
        Video->GetFullscreenMode() == OriginalMode && !Page->IsAwaitingConfirmation());
    TestEqual(TEXT("No partial language save"), UBTBGameSettings::LoadOrCreate()->Language, Original->Language);

    Page->ApplyChanges();
    Page->ConfirmChanges();
    TestEqual(TEXT("Language persisted"), UBTBGameSettings::LoadOrCreate()->Language, Page->DraftLanguage);
    TestEqual(TEXT("Window size confirmed"), Video->GetLastConfirmedScreenResolution(), Page->DraftResolution);
    Page->DraftMode = EWindowMode::WindowedFullscreen;
    Page->ApplyChanges();
    Page->ConfirmDeadline = FPlatformTime::Seconds() - 1;
    Page->NativeTick(FGeometry(), 0.016f);
    TestTrue(TEXT("Expired preview restores confirmed window"), !Page->IsAwaitingConfirmation() &&
        Video->GetFullscreenMode() == EWindowMode::Windowed && Video->GetScreenResolution() == Page->DraftResolution);

    Original->Save();
    Video->SetFullscreenMode(OriginalMode);
    Video->SetScreenResolution(OriginalSize);
    Video->ConfirmVideoMode();
    Video->ApplyResolutionSettings(false);
    Video->SaveSettings();
    return true;
}
#endif
