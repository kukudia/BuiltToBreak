// Exercises the official workshop hotbar: slots keep the pinned structural finish, replay it on
// selection and drop it for fixed modules, matching the source quick build bar.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Build/BTBBuildGameMode.h"
#include "Build/BTBBuildPlayerController.h"
#include "Build/BTBBuildStage.h"
#include "Build/BuildWorkshop.h"
#include "Design/StructuralMaterials.h"
#include "Editor.h"
#include "Engine/World.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBBuildWidget.h"

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckHotbarMaterials, FAutomationTestBase*, Test);

bool FCheckHotbarMaterials::Update()
{
    using namespace BTB::Build;
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    auto* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
    auto* Controller = World ? Cast<ABTBBuildPlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Widget = Controller ? Controller->GetBuildWidget() : nullptr;
    if (!Mode || !Mode->IsReady() || !Widget)
    {
        if (FPlatformTime::Seconds() - StartTime > 30.0)
        {
            Test->AddError(TEXT("Official workshop did not start"));
            return true;
        }
        return false;
    }

    auto& Workshop = *Mode->GetWorkshop();
    const auto& Catalog = Workshop.GetCatalog();
    const auto* Block = Catalog.FindByPredicate([](const auto& Part)
    {
        return Part.UnityPath.EndsWith(TEXT("/2x2x2.prefab"));
    });
    const auto* Fixed = Catalog.FindByPredicate([](const auto& Part) { return Part.bCockpit; });
    if (!Test->TestTrue(TEXT("Catalog has a structural block and a fixed module"), Block && Fixed))
    {
        return true;
    }

    // Keep the real user preference intact; the slot is restored before the test ends.
    FString Previous;
    GConfig->GetString(TEXT("BTB.WorkshopHotbar"), TEXT("3"), Previous, GGameUserSettingsIni);
    ON_SCOPE_EXIT
    {
        GConfig->SetString(TEXT("BTB.WorkshopHotbar"), TEXT("3"), *Previous, GGameUserSettingsIni);
        GConfig->Flush(false, GGameUserSettingsIni);
    };

    FString Error;
    Workshop.SetTool(EBuildTool::Build);
    if (!Test->TestTrue(TEXT("Select the large structural block"),
            Workshop.SetPendingPart(Block->Id, Error) && Workshop.SetPendingMaterial(TEXT("glass"))))
    {
        Test->AddError(Error);
        return true;
    }
    Widget->UseHotbar(3, true);
    FString Stored;
    GConfig->GetString(TEXT("BTB.WorkshopHotbar"), TEXT("3"), Stored, GGameUserSettingsIni);
    Test->TestEqual(TEXT("Pinned slot stores the part and its finish"),
        Stored, Block->Id + TEXT("|glass"));

    // Choosing the slot must restore both halves even after the workshop moved on.
    Workshop.SetPendingPart(Fixed->Id, Error);
    Workshop.SetPendingMaterial(TEXT("wood"));
    Widget->UseHotbar(3, false);
    Test->TestEqual(TEXT("Choosing the slot restores the part"), Workshop.GetPendingPartId(), Block->Id);
    Test->TestEqual(TEXT("Choosing the slot restores the finish"), Workshop.GetPendingMaterialId(), FString(TEXT("glass")));

    // Unity BuildHotbarSlot clears the slot on a right click; an empty slot must not select anything.
    Widget->ClearHotbarSlot(3);
    GConfig->GetString(TEXT("BTB.WorkshopHotbar"), TEXT("3"), Stored, GGameUserSettingsIni);
    Test->TestEqual(TEXT("Clearing a slot empties its preference"), Stored, FString());
    const FString PendingBefore = Workshop.GetPendingPartId();
    Widget->UseHotbar(3, false);
    Test->TestEqual(TEXT("An empty slot keeps the current part"), Workshop.GetPendingPartId(), PendingBefore);

    // A fixed module keeps its authored values, so the slot must not carry a finish.
    Workshop.SetPendingPart(Fixed->Id, Error);
    Workshop.SetPendingMaterial(TEXT("wood"));
    Widget->UseHotbar(3, true);
    GConfig->GetString(TEXT("BTB.WorkshopHotbar"), TEXT("3"), Stored, GGameUserSettingsIni);
    Test->TestEqual(TEXT("A fixed module pins no finish"), Stored, Fixed->Id);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBHotbarMaterialsTest, "BTB.Editor.HotbarMaterials",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBHotbarMaterialsTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_BuildWorkshop")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckHotbarMaterials(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
