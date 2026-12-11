// Exercises the base workshop's resize controls against a saved, rotated hangar.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/WidgetTree.h"
#include "Build/BTBBuildGameMode.h"
#include "Build/BTBBuildPlayerController.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBBuildEntryButton.h"
#include "UI/BTBBuildWidget.h"

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckBTBHangarResize, FAutomationTestBase*, Test);

bool FCheckBTBHangarResize::Update()
{
    using namespace BTB::Build;
    using namespace BTB::Design;
    const auto* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    auto* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
    auto* Controller = World ? Cast<ABTBBuildPlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Widget = Controller ? Controller->GetBuildWidget() : nullptr;
    if (!Mode || !Mode->IsReady() || !Widget)
    {
        if (FPlatformTime::Seconds() - StartTime < 10.0)
        {
            return false;
        }
        Test->AddError(TEXT("The workshop did not initialize"));
        return true;
    }

    auto& Workshop = *Mode->GetWorkshop();
    auto& Library = Workshop.GetLibrary();
    const FString PreviousRoot = Library.GetRootDirectory();
    const FString Root = FPaths::ProjectSavedDir() / TEXT("BTB/Tests/HangarResize") / FGuid::NewGuid().ToString();
    Library.SetRootDirectory(Root);
    ON_SCOPE_EXIT
    {
        Library.SetRootDirectory(PreviousRoot);
        IFileManager::Get().DeleteDirectory(*Root, false, true);
    };
    const auto& Catalog = Workshop.GetCatalog();
    const auto* Hangar = Catalog.FindByPredicate([](const auto& Part) { return Part.bHangar; });
    const auto* Armor = Catalog.FindByPredicate([](const auto& Part)
    {
        return FPaths::GetBaseFilename(Part.UnityPath) == TEXT("2x2x2");
    });
    if (!Test->TestTrue(TEXT("The catalog contains the hangar and obstacle"), Hangar && Armor))
    {
        return true;
    }

    FString Error;
    Workshop.SetCameraLocation(FVector(0, 0, 1500));
    if (!Test->TestTrue(TEXT("Place a new hangar on the ground from the Base palette"),
        Workshop.SwitchTarget(EBuildTargetKind::BaseDesign, TEXT("New Hangar"), Error) &&
        Workshop.SetPendingPart(Hangar->Id, Error) &&
        Workshop.PlacePreview(FVector(0, 0, 1500), FVector::DownVector, Error)))
    {
        Test->AddError(Error);
        return true;
    }
    FDesignDocument NewHangar;
    Test->TestTrue(TEXT("The freshly placed hangar loads back from the library"),
        Library.Load(EBuildTargetKind::BaseDesign, TEXT("New Hangar"), Catalog, NewHangar, Error) &&
        NewHangar.Parts.Num() == 1 && NewHangar.Parts[0].TypeId == Hangar->Id);

    FDesignDocument Design;
    auto& Bay = Design.Parts.AddDefaulted_GetRef();
    Bay.Id = TEXT("bay");
    Bay.TypeId = Hangar->Id;
    const FRotator Rotation(0, 90, 0);
    const FVector Center(0, 0, 300);
    Bay.LocalTransform = FTransform(Rotation, Center, FVector(6));
    Bay.HangarEntrance = BTB::Siege::EHangarEntrance::Roof;
    auto& Obstacle = Design.Parts.AddDefaulted_GetRef();
    Obstacle.Id = TEXT("obstacle");
    Obstacle.TypeId = Armor->Id;
    Obstacle.LocalTransform = FTransform(FRotator::ZeroRotator, FVector(0, 400, 100), FVector(2));
    Design.CorePartId = TEXT("obstacle");
    if (!Test->TestTrue(TEXT("Open an isolated base design"),
        Library.Save(EBuildTargetKind::BaseDesign, TEXT("Resize"), Catalog, Design, Error) &&
        Workshop.SwitchTarget(EBuildTargetKind::BaseDesign, TEXT("Resize"), Error)))
    {
        Test->AddError(Error);
        return true;
    }
    const auto* Block = Workshop.GetSession().GetBlocks().FindByPredicate(
        [](const auto& Entry) { return Entry.DesignPartId == TEXT("bay"); });
    Test->TestTrue(TEXT("Base has a placeable hangar in its part palette"),
        Workshop.GetPartIds().Contains(Hangar->Id));
    UInstancedStaticMeshComponent* Shell = nullptr;
    UInstancedStaticMeshComponent* Selection = nullptr;
    for (TActorIterator<AActor> It(World); It; ++It)
    {
        TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(*It);
        for (auto* Mesh : Meshes)
        {
            if (Mesh->GetFName() == TEXT("WorkshopHangarShell"))
            {
                Shell = Mesh;
            }
            if (Mesh->GetFName() == TEXT("BuildSelection"))
            {
                Selection = Mesh;
            }
        }
    }
    TArray<FTransform> ShellTiles;
    for (int32 Index = 0; Shell && Index < Shell->GetInstanceCount(); ++Index)
    {
        Shell->GetInstanceTransform(Index, ShellTiles.AddDefaulted_GetRef(), true);
    }
    if (!Test->TestTrue(TEXT("Select the roof bay"), Block && Workshop.SelectBlock(Block->Id)))
    {
        return true;
    }
    if (Test->TestTrue(TEXT("Selecting the hangar keeps its open shell and changes its material"),
        Shell && Selection && ShellTiles.Num() > 1 && Shell->GetInstanceCount() == 0 &&
        Selection->GetInstanceCount() == ShellTiles.Num() &&
        Selection->GetStaticMesh() == Shell->GetStaticMesh() && Selection->GetMaterial(0) != Shell->GetMaterial(0)))
    {
        for (int32 Index = 0; Index < ShellTiles.Num(); ++Index)
        {
            FTransform SelectedTile;
            Selection->GetInstanceTransform(Index, SelectedTile, true);
            Test->TestTrue(TEXT("Highlighted shell keeps each tile in place"), ShellTiles[Index].Equals(SelectedTile));
        }
    }
    auto* Panel = Widget->GetWidgetFromName(TEXT("HangarResizePanel"));
    Test->TestTrue(TEXT("Resize panel appears for the selected bay"), Panel && Panel->IsVisible());
    const auto Click = [this, Widget](int32 Index)
    {
        const FString Payload = FString::Printf(TEXT("HangarResize%d"), Index);
        TArray<UWidget*> Widgets;
        Widget->WidgetTree->GetAllWidgets(Widgets);
        for (auto* Child : Widgets)
        {
            if (auto* Button = Cast<UBTBBuildEntryButton>(Child); Button && Button->GetName().StartsWith(Payload))
            {
                Button->OnEntryClicked.Broadcast(Payload);
                return;
            }
        }
        Test->AddError(Payload);
    };
    Click(1);
    Test->TestTrue(TEXT("A blocked expansion keeps the original dimensions"),
        Workshop.GetSelectedBlock()->Dimensions == FIntVector(6) && Workshop.GetSession().GetUndoCount() == 0);
    Click(5);
    const auto* Expanded = Workshop.GetSelectedBlock();
    Test->TestTrue(TEXT("Raising a roof bay holds the floor and preserves its ID and entrance"),
        Expanded->Dimensions == FIntVector(6, 6, 8) && Expanded->CenterCm.Equals(FVector(0, 0, 400)) &&
        Expanded->DesignPartId == TEXT("bay") && Expanded->HangarEntrance.GetValue() == BTB::Siege::EHangarEntrance::Roof);
    FDesignDocument Saved;
    Test->TestTrue(TEXT("Resize persists to the base library"), Library.Load(EBuildTargetKind::BaseDesign,
        TEXT("Resize"), Catalog, Saved, Error) && Saved.Parts[0].LocalTransform.GetScale3D().Equals(FVector(6, 6, 8)));
    Test->TestTrue(TEXT("Undo restores the original size and center"), Workshop.Undo(Error) &&
        Workshop.GetSession().GetBlocks()[0].Dimensions == FIntVector(6) &&
        Workshop.GetSession().GetBlocks()[0].CenterCm.Equals(Center));
    Test->TestTrue(TEXT("Redo restores the expanded height"), Workshop.Redo(Error) &&
        Workshop.GetSession().GetBlocks()[0].Dimensions == FIntVector(6, 6, 8));

    // The DOOR control is the source ChangeHangarEntranceAction exposed from the base workshop.
    const auto ClickDoor = [this, Widget]()
    {
        TArray<UWidget*> Widgets;
        Widget->WidgetTree->GetAllWidgets(Widgets);
        for (auto* Child : Widgets)
        {
            if (auto* Button = Cast<UBTBBuildEntryButton>(Child);
                Button && Button->GetName().StartsWith(TEXT("HangarDoor")))
            {
                Button->OnEntryClicked.Broadcast(TEXT("HangarDoor"));
                return;
            }
        }
        Test->AddError(TEXT("The hangar door control is missing"));
    };
    ClickDoor();
    Test->TestTrue(TEXT("The door control flips the bay to a front entrance"),
        Workshop.GetSelectedBlock() &&
        Workshop.GetSelectedBlock()->HangarEntrance.GetValue() == BTB::Siege::EHangarEntrance::Front);
    FDesignDocument Flipped;
    Test->TestTrue(TEXT("The entrance choice persists to the base library"), Library.Load(
        EBuildTargetKind::BaseDesign, TEXT("Resize"), Catalog, Flipped, Error) &&
        Flipped.Parts[0].HangarEntrance.GetValue() == BTB::Siege::EHangarEntrance::Front);
    Test->TestTrue(TEXT("Undo restores the roof entrance"), Workshop.Undo(Error) &&
        Workshop.GetSelectedBlock()->HangarEntrance.GetValue() == BTB::Siege::EHangarEntrance::Roof);
    Test->TestTrue(TEXT("Redo restores the front entrance"), Workshop.Redo(Error) &&
        Workshop.GetSelectedBlock()->HangarEntrance.GetValue() == BTB::Siege::EHangarEntrance::Front);
    Workshop.SetCameraLocation(FVector(0, 0, 400));
    FBuildPreviewResult Preview;
    Test->TestFalse(TEXT("The obstacle blocks one footprint stride"),
        Workshop.PreviewAxisEdit(FVector::RightVector, 1, false, true, Preview));
    Test->TestTrue(TEXT("Copy preview advances a whole footprint"),
        Workshop.PreviewAxisEdit(FVector::RightVector, -1, false, true, Preview) &&
        Preview.CenterCm.Equals(FVector(0, -600, 400)));
    if (Test->TestTrue(TEXT("Copy the resized rotated bay"),
        Workshop.MoveSelected(FVector::RightVector, -1, true, Error)))
    {
        const auto* Copy = Workshop.GetSelectedBlock();
        Test->TestTrue(TEXT("Copy keeps instance attributes and receives a new ID"),
            Copy && Copy->Dimensions == FIntVector(6, 6, 8) && Copy->DesignPartId != TEXT("bay") &&
            Copy->Rotation.Equals(Rotation.Quaternion()) && Copy->CenterCm.Equals(Preview.CenterCm) &&
            Copy->HangarEntrance.GetValue() == BTB::Siege::EHangarEntrance::Front);
        Test->TestTrue(TEXT("Normal movement still advances one cell and ignores the moving part itself"),
            Workshop.MoveSelected(FVector::RightVector, -1, false, Error) &&
            Workshop.GetSelectedBlock()->CenterCm.Equals(FVector(0, -700, 400)));
        FDesignDocument Copied;
        Test->TestTrue(TEXT("The changed copy survives a save/reload"), Library.Load(
            EBuildTargetKind::BaseDesign, TEXT("Resize"), Catalog, Copied, Error) &&
            Copied.Parts.Num() == 3 && Copied.Parts.Last().LocalTransform.GetScale3D().Equals(FVector(6, 6, 8)) &&
            Copied.Parts.Last().LocalTransform.GetLocation().Equals(FVector(0, -700, 400)));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBHangarResizeTest, "BTB.Editor.HangarResize",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBHangarResizeTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_BuildWorkshop")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBHangarResize(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
