// Exercises the official workshop material selector, autosave and runtime assembly rules in PIE.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Assembly/ShipAssembly.h"
#include "Build/BTBBuildGameMode.h"
#include "Build/BTBBuildPlayerController.h"
#include "Build/BTBBuildStage.h"
#include "Build/BuildWorkshop.h"
#include "Build/PartArt.h"
#include "Components/ComboBoxString.h"
#include "Design/StructuralMaterials.h"
#include "Editor.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBBuildWidget.h"

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckStructuralMaterials, FAutomationTestBase*, Test);

bool FCheckStructuralMaterials::Update()
{
    using namespace BTB::Design;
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
    auto* Selector = Cast<UComboBoxString>(Widget->GetWidgetFromName(TEXT("StructuralMaterial")));
    Test->TestNull(TEXT("Demo hides legacy finishes"), Selector);

    auto& Workshop = *Mode->GetWorkshop();
    auto& Library = Workshop.GetLibrary();
    const FString OriginalRoot = Library.GetRootDirectory();
    const FString Root = FPaths::ProjectSavedDir() / TEXT("BTB/Tests/StructuralMaterials") /
        FGuid::NewGuid().ToString(EGuidFormats::Digits);
    Library.SetRootDirectory(Root);
    ON_SCOPE_EXIT
    {
        Library.SetRootDirectory(OriginalRoot);
        IFileManager::Get().DeleteDirectory(*Root, false, true);
    };
    const auto& Catalog = Workshop.GetCatalog();
    const auto* Block = Catalog.FindByPredicate([](const auto& Part)
    {
        return Part.UnityPath.EndsWith(TEXT("/2x2x2.prefab"));
    });
    const auto* Cockpit = Catalog.FindByPredicate([](const auto& Part) { return Part.bCockpit; });
    if (!Test->TestTrue(TEXT("Catalog supports the large structural block and cockpit"), Block && Cockpit))
    {
        return true;
    }
    FString Error;
    const auto Kind = EBuildTargetKind::BuildingDesign;
    const FString Name = TEXT("Material acceptance");
    if (!Workshop.NewTarget(Kind, Name, Error) || !Workshop.SetPendingPart(Block->Id, Error))
    {
        Test->AddError(Error);
        return true;
    }
    Test->TestFalse(TEXT("Old finish intents are rejected"), Workshop.SetPendingMaterial(TEXT("glass")));
    for (const auto& Part : Catalog)
    {
        if (!Part.bHangar && Part.GridSizeCells.GetMax() >= 3)
        {
            Test->TestFalse(TEXT("Oversize parts stay out of the palette"), Workshop.GetPartIds().Contains(Part.Id));
            Test->TestFalse(TEXT("Oversize parts cannot be pinned"), Workshop.SetPendingPart(Part.Id, Error));
        }
    }
    const FVector RayOrigin(500, 500, 500);
    Workshop.SetCameraLocation(RayOrigin);
    if (!Workshop.PlacePreview(RayOrigin, -FVector::UpVector, Error) ||
        !Workshop.SwitchTarget(Kind, Name, Error))
    {
        Test->AddError(Error);
        return true;
    }
    const auto& Blocks = Workshop.GetSession().GetBlocks();
    if (!Test->TestEqual(TEXT("One saved and reopened block"), Blocks.Num(), 1))
    {
        return true;
    }
    Test->TestTrue(TEXT("No finish survives save and reopen"), Blocks[0].MaterialId.IsEmpty());
    Test->TestEqual(TEXT("Default block mass"), Workshop.GetStats().MassKg, Block->MassKg, 0.001f);

    FDesignDocument Invalid;
    auto& Incompatible = Invalid.Parts.AddDefaulted_GetRef();
    Incompatible.Id = TEXT("cab");
    Incompatible.TypeId = Cockpit->Id;
    Incompatible.LocalTransform.SetScale3D(FVector(Cockpit->GridSizeCells));
    Incompatible.MaterialId = TEXT("glass");
    Test->TestFalse(TEXT("Functional module cannot acquire a structural material"),
        FDesignStore::Save(Root / TEXT("invalid.design.json"), Catalog, Invalid, Error));

    // Fixed modules report the source's "module material fixed" detail instead of finish numbers.
    if (Test->TestTrue(TEXT("Select the cockpit"), Workshop.SetPendingPart(Cockpit->Id, Error)))
    {
        Widget->RefreshStats();
        Test->TestTrue(TEXT("Fixed modules report a fixed finish"),
            Widget->GetStatsLabel().Contains(TEXT("MODULE MATERIAL FIXED")));
    }
    Workshop.SetPendingPart(Block->Id, Error);
    for (const auto& Material : StructuralMaterials())
    {
        const auto* Surface = BTB::PartArt::LoadStructuralSurface(Material.Id);
        if (Test->TestNotNull(FString::Printf(TEXT("Baked %s surface loads"), Material.Id), Surface))
        {
            Test->TestEqual(TEXT("Only glass is translucent"), Surface->GetBlendMode() == BLEND_Translucent,
                FCString::Strcmp(Material.Id, TEXT("glass")) == 0);
            // Instanced structural batches silently fall back to the default material without this.
            Test->TestTrue(TEXT("Surface supports instanced meshes"),
                Surface->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes));
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBStructuralMaterialsTest, "BTB.Editor.StructuralMaterials",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBStructuralMaterialsTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_BuildWorkshop")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckStructuralMaterials(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
