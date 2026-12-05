// Verifies bundled examples through the formal Workshop panel and the saved world building library.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Build/BTBBuildGameMode.h"
#include "Build/BTBBuildPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ComboBoxString.h"
#include "Editor.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBBuildEntryButton.h"
#include "UI/BTBBuildWidget.h"
#include "World/WorldBuildingLibrary.h"

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckBTBOutpostExamples, FAutomationTestBase*, Test);

bool FCheckBTBOutpostExamples::Update()
{
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    auto* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
    auto* Controller = World ? Cast<ABTBBuildPlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Widget = Controller ? Controller->GetBuildWidget() : nullptr;
    if ((!Mode || !Mode->IsReady() || !Widget) && FPlatformTime::Seconds() - StartTime < 10.0)
    {
        return false;
    }
    if (!Test->TestTrue(TEXT("Formal Workshop enters PIE"), Mode && Mode->IsReady() && Widget))
    {
        return true;
    }

    auto* Workshop = Mode->GetWorkshop();
    FString Error;
    const FString Root = FPaths::ProjectSavedDir() / TEXT("BTB/OutpostExamplesTest") / FGuid::NewGuid().ToString();
    constexpr auto Kind = BTB::Build::EBuildTargetKind::BuildingDesign;
    if (!Test->TestTrue(TEXT("Open Building Designs with a disposable library"),
        Workshop->Initialize(FPaths::ProjectConfigDir() / TEXT("DesignParts.json"), Root, Error) &&
        Mode->SwitchTargetKind(Kind, Error)))
    {
        Test->AddError(Error);
        return true;
    }

    UBTBBuildEntryButton* Open = nullptr;
    UBTBBuildEntryButton* Copy = nullptr;
    Widget->WidgetTree->ForEachWidget([&](UWidget* Child)
    {
        if (auto* Entry = Cast<UBTBBuildEntryButton>(Child))
        {
            if (Entry->GetName().StartsWith(TEXT("OpenOutpost")))
            {
                Open = Entry;
            }
            else if (Entry->GetName().StartsWith(TEXT("CopyOutpostExample")))
            {
                Copy = Entry;
            }
        }
    });
    auto* Examples = Cast<UComboBoxString>(Widget->GetWidgetFromName(TEXT("OutpostBuildingExample")));
    auto* Enemies = Cast<UComboBoxString>(Widget->GetWidgetFromName(TEXT("OutpostEnemy")));
    if (!Test->TestTrue(TEXT("The garrison panel exposes template and defender selectors"), Open && Copy && Examples && Enemies))
    {
        return true;
    }
    Open->OnEntryClicked.Broadcast(TEXT("OpenOutpost"));
    Test->TestEqual(TEXT("The six original building examples are available"), Examples->GetOptionCount(), 6);
    Test->TestEqual(TEXT("Defenders are available in an empty library"), Enemies->GetOptionCount(), 3);
    const TArray<FString> Names = Workshop->ListOutpostBuildingExamples();
    for (const FString& Name : Names)
    {
        Open->OnEntryClicked.Broadcast(TEXT("OpenOutpost"));
        Examples->SetSelectedOption(Name);
        Copy->OnEntryClicked.Broadcast(TEXT("CopyOutpostExample"));
        Test->TestEqual(TEXT("The copied template opens as an editable design"), Workshop->GetCurrentName(), Name);
    }
    const FString Finch = TEXT("CODEX_E01_Finch Outpost");
    Open->OnEntryClicked.Broadcast(TEXT("OpenOutpost"));
    Examples->SetSelectedOption(Finch);
    Copy->OnEntryClicked.Broadcast(TEXT("CopyOutpostExample"));
    Test->TestEqual(TEXT("Repeating the copy picks a distinct name"), Workshop->GetCurrentName(), Finch + TEXT(" (1)"));
    const auto& Garrison = Workshop->GetSession().GetOutpost();
    Test->TestTrue(TEXT("The copied Finch outpost keeps the original guard snapshot"),
        Garrison.IsSet() && Garrison->Defenders.Num() == 1 && Garrison->Defenders[0].Parts.Num() == 95);

    BTB::World::FWorldBuildingLibrary WorldLibrary;
    WorldLibrary.Load(Workshop->GetLibrary(), Workshop->GetCatalog());
    Test->TestEqual(TEXT("World streaming accepts all copied buildings"), WorldLibrary.GetTemplates().Num(), 7);
    for (const FString& Reason : WorldLibrary.GetErrors())
    {
        Test->AddError(Reason);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBOutpostExamplesTest, "BTB.Editor.OutpostExamples",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBOutpostExamplesTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_BuildWorkshop")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBOutpostExamples(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
