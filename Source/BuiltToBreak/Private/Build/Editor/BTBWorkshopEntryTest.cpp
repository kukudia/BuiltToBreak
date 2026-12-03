// PIE regression for the saved Workshop map and the production main menu button.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Build/BTBBuildGameMode.h"
#include "Build/BTBBuildPlayerController.h"
#include "Components/Button.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBBuildWidget.h"
#include "UI/BTBMainMenuWidget.h"

namespace
{
UWorld* WorkshopTestWorld()
{
    FWorldContext* Context = GEditor->GetPIEWorldContext();
    return Context ? Context->World() : nullptr;
}
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FClickWorkshopMenu, FAutomationTestBase*, Test);
bool FClickWorkshopMenu::Update()
{
    UWorld* World = WorkshopTestWorld();
    ABTBPlayablePlayerController* Controller = World ?
        Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController()) : nullptr;
    UBTBMainMenuWidget* Menu = Controller ? Controller->GetMenuWidget() : nullptr;
    UButton* Button = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("WorkshopButton"))) : nullptr;
    if (!Button && FPlatformTime::Seconds() - StartTime < 8.0)
    {
        return false;
    }
    if (Test->TestNotNull(TEXT("Main menu built the Workshop button"), Button))
    {
        Button->OnClicked.Broadcast();
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckWorkshopWorld, FAutomationTestBase*, Test);
bool FCheckWorkshopWorld::Update()
{
    UWorld* World = WorkshopTestWorld();
    ABTBBuildGameMode* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
    ABTBBuildPlayerController* Controller = World ?
        Cast<ABTBBuildPlayerController>(World->GetFirstPlayerController()) : nullptr;
    UBTBBuildWidget* Widget = Controller ? Controller->GetBuildWidget() : nullptr;
    if ((!Mode || !Widget) && FPlatformTime::Seconds() - StartTime < 8.0)
    {
        return false;
    }
    if (Test->TestNotNull(TEXT("PIE resolved the Workshop GameMode"), Mode))
    {
        Test->TestTrue(TEXT("Workshop loaded the catalog and stage"), Mode->IsReady());
        if (Mode->IsReady())
        {
            Test->TestTrue(TEXT("Workshop starts in Select mode"),
                Mode->GetWorkshop()->GetTool() == BTB::Build::EBuildTool::Select);
        }
    }
    if (Test->TestNotNull(TEXT("Workshop uses the building HUD"), Widget))
    {
        Test->TestTrue(TEXT("Workshop HUD is shown"), Widget->IsInViewport());
        const UWidget* Library = Widget->GetWidgetFromName(TEXT("BuildLibraryPanel"));
        Test->TestTrue(TEXT("Library is closed during editing"), Library && !Library->IsVisible());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWorkshopEntryTest, "BTB.Editor.WorkshopEntry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBWorkshopEntryTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_BuildWorkshop")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckWorkshopWorld(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FClickWorkshopMenu(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckWorkshopWorld(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
