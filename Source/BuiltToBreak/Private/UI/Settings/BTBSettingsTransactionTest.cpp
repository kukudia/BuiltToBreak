// Exercise the real video rollback and preference store only in an isolated Editor profile.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "UI/Settings/BTBSettingsWidget.h"
#include "UI/BTBPrompt.h"
#include "Gameplay/Input/BTBShortcuts.h"
#include "InputMappingContext.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"

#include "Engine/Engine.h"
#include "Editor.h"
#include "Tests/AutomationEditorCommon.h"
#include "Tests/AutomationCommon.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "UI/BTBMainMenuWidget.h"
#include "UI/BTBMenuDesignPreview.h"
#include "UI/BTBLanguage.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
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
    BTB::UI::ApplyLanguage(Original->Language);
    Video->SetFullscreenMode(OriginalMode);
    Video->SetScreenResolution(OriginalSize);
    Video->ConfirmVideoMode();
    Video->ApplyResolutionSettings(false);
    Video->SaveSettings();
    return true;
}
DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckBilingualMenu, FAutomationTestBase*, Test);
bool FCheckBilingualMenu::Update()
{
    auto* Context = GEditor->GetPIEWorldContext();
    auto* Controller = Context ? Cast<ABTBPlayablePlayerController>(Context->World()->GetFirstPlayerController()) : nullptr;
    auto* Menu = Controller ? Controller->GetMenuWidget() : nullptr;
    if (!Menu && FPlatformTime::Seconds() - StartTime < 10)
    {
        return false;
    }
    if (!Test->TestNotNull(TEXT("Menu ready"), Menu))
    {
        return true;
    }
    const FString Original = UBTBGameSettings::LoadOrCreate()->Language;
    const FString Vehicle = Menu->GetSelectedDesignPath();
    const int32 Count = Menu->DesignPreview->GetPartCount();
    Menu->SelectSiege();
    Test->TestTrue(TEXT("Siege switches to base"), Menu->SiegeButton->IsVisible() &&
        Menu->DesignPreview->GetPartCount() > 0 && Menu->DesignPreview->GetPartCount() != Count);
    for (const FString& Language : {FString(TEXT("zh-Hans")), FString(TEXT("en")), Original})
    {
        Menu->HandleSettingsClicked();
        auto* Page = Menu->SettingsPage.Get();
        Page->DraftLanguage = Language;
        Page->ApplyChanges();
        Page->ConfirmChanges();
        if (Page->IsInViewport())
        {
            Page->CancelChanges();
        }
        Menu->ToggleGuide();
        Test->TestTrue(TEXT("Guide opens"), Menu->Guide && Menu->Guide->IsVisible());
        Test->TestEqual(TEXT("Chord prompts"), BTB::Prompt::Plain(TEXT("<Undo> <Redo> <Save> <SelectAll>")),
            FString(TEXT("Ctrl+Z Ctrl+Y Ctrl+S Ctrl+A")));
        Menu->ToggleGuide();
        Test->TestTrue(TEXT("Guide restores menu"), Menu->MenuContent->IsVisible());
        Test->TestTrue(TEXT("Menu remains visible"), Menu->IsInViewport());
        Test->TestEqual(TEXT("Language persisted"), UBTBGameSettings::LoadOrCreate()->Language, Language);
        Test->TestEqual(TEXT("Menu refreshed immediately"), Menu->ModeText->GetText().ToString(),
            FString(Language == TEXT("zh-Hans") ? TEXT("选择模式") : TEXT("SELECT MODE")));
    }
    if (const auto* Undo = BTB::Keys::Mapping(TEXT("IA_Undo")))
    {
        auto* IMC = const_cast<UInputMappingContext*>(BTB::Keys::Context());
        auto& Binding = IMC->GetMapping(Undo - IMC->GetMappings().GetData());
        TGuardValue<FKey> TemporaryKey(Binding.Key, EKeys::U);
        Test->TestEqual(TEXT("Remapped chord"), BTB::Prompt::Plain(TEXT("<Undo>")), FString(TEXT("Ctrl+U")));
    }
    Menu->SelectExploration();
    Test->TestTrue(TEXT("Exploration restores vehicle"), Menu->DesignPreview->GetPartCount() == Count &&
        Menu->LaunchButton->IsVisible() && Vehicle == Menu->GetSelectedDesignPath());
    if (FParse::Param(FCommandLine::Get(), TEXT("BTBGuideShot")))
    {
        Menu->ToggleGuide();

    }
    Test->TestNotNull(TEXT("Quit action"), Menu->GetWidgetFromName(TEXT("QuitButton")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBBilingualMenu, "BTB.Editor.BilingualMenu",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBBilingualMenu::RunTest(const FString&)
{
    if (!FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()).Contains(TEXT("/Saved/Automation/")))
    {
        AddWarning(TEXT("Requires isolated profile"));
        return true;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBilingualMenu(this));
    if (FParse::Param(FCommandLine::Get(), TEXT("BTBGuideShot")))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(4.f));
        ADD_LATENT_AUTOMATION_COMMAND(FExecStringLatentCommand(TEXT("Shot ShowUI")));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.f));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
