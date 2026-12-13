// Covers the SaveManager port (directories, CRUD, empty designs) and the BuildManager port (target
// switching, ghost placement, structure rules, move/rotate/delete, undo/redo and autosave).
#include "Build/BuildLibrary.h"

#include "Design/Parts/PartCatalog.h"
#include "Build/BuildWorkshop.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Dom/JsonObject.h"
#include "Design/DesignTopology.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

using namespace BTB::Build;
using namespace BTB::Design;

namespace
{
FString MakeTestRoot(const TCHAR* Name)
{
    return FPaths::ProjectSavedDir() / TEXT("BTB/Tests") /
        FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
}

void CleanupRoot(const FString& Root)
{
    IFileManager::Get().DeleteDirectory(*Root, false, true);
}

const FDesignPartDefinition* FindPartByPrefab(const FDesignCatalog& Catalog, const TCHAR* Prefab)
{
    return Catalog.FindByPredicate([Prefab](const FDesignPartDefinition& Entry)
    {
        return Entry.UnityPath.EndsWith(Prefab);
    });
}

bool LoadCatalog(FDesignCatalog& OutCatalog, FAutomationTestBase& Test)
{
    FString Error;
    if (!LoadPartCatalog(OutCatalog, Error))
    {
        Test.AddError(Error);
        return false;
    }
    return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBBuildConnectorEditTest, "BTB.Build.ConnectorEdit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWorkshopDragCopyTest, "BTB.Build.DragCopy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWorkshopFootprintTest, "BTB.Build.AutoFootprint",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBWorkshopFootprintTest::RunTest(const FString&)
{
    const FString Root = MakeTestRoot(TEXT("AutoFootprint"));
    ON_SCOPE_EXIT { CleanupRoot(Root); };
    FBuildWorkshop Workshop;
    FString Error;
    constexpr auto Kind = EBuildTargetKind::BaseDesign;
    const FString Name = TEXT("Legacy Base");
    if (!Workshop.Initialize(Root, Error))
    {
        AddError(Error);
        return false;
    }
    const auto* Part = FindPartByPrefab(Workshop.GetCatalog(), TEXT("2x2x2.prefab"));
    if (!TestNotNull(TEXT("A structural module is available"), Part))
    {
        return false;
    }
    FDesignDocument Original;
    Original.Id = Name;
    Original.Foundation = FDesignFoundation{12.0, 10.0};
    FDesignPart& Module = Original.Parts.AddDefaulted_GetRef();
    Module.Id = TEXT("original");
    Module.TypeId = Part->Id;
    Module.ResourcePath = Part->UnityPath;
    Module.LocalTransform = FTransform(FQuat::Identity, FVector(100, 100, 100), FVector(2));
    if (!Workshop.GetLibrary().Save(Kind, Name, Workshop.GetCatalog(), Original, Error) ||
        !Workshop.SwitchTarget(Kind, Name, Error))
    {
        AddError(Error);
        return false;
    }

    const auto Check = [&](const TCHAR* Label, const FBox& Expected)
    {
        FDesignDocument Saved;
        if (!Workshop.GetLibrary().Load(Kind, Name, Workshop.GetCatalog(), Saved, Error) ||
            !TestTrue(TEXT("Saved design has a footprint"), Saved.Foundation.IsSet()))
        {
            AddError(Error);
            return;
        }
        const FBox Actual = Saved.Foundation->GetLocalBoundsCm();
        TestTrue(Label, Actual.Min.Equals(Expected.Min) && Actual.Max.Equals(Expected.Max));
        TestTrue(TEXT("The original module keeps its ID and exact pose"), Saved.Parts.ContainsByPredicate(
            [&](const FDesignPart& Candidate)
            {
                return Candidate.Id == Module.Id && Candidate.LocalTransform.Equals(Module.LocalTransform);
            }));
    };
    const FBox Expanded(FVector(-700, -300, 0), FVector(300, 300, 0));
    Check(TEXT("Opening preserves the authored legacy footprint"),
        FBox(FVector(-200, -200, 0), FVector(800, 1000, 0)));
    Workshop.SetCameraLocation(FVector(0, 0, 500));
    if (!Workshop.SetPendingPart(Part->Id, Error) ||
        !Workshop.PlacePreview(FVector(-500, -100, 1000), -FVector::UpVector, Error))
    {
        AddError(Error);
        return false;
    }
    FBox ExpandedFromPlacement = Expanded;
    const FVector PlacedCenter = Workshop.GetSession().GetBlocks().Last().CenterCm;
    ExpandedFromPlacement.Min = FVector(PlacedCenter.X - 200.0, PlacedCenter.Y - 200.0, 0);
    Check(TEXT("Ground placement extends the saved footprint into negative coordinates"), ExpandedFromPlacement);
    if (!Workshop.Undo(Error))
    {
        AddError(Error);
        return false;
    }
    Check(TEXT("Undo shrinks to the original module plus one-cell padding"),
        FBox(FVector(-100, -100, 0), FVector(300, 300, 0)));
    if (!Workshop.Redo(Error))
    {
        AddError(Error);
        return false;
    }
    Check(TEXT("Redo restores the expanded footprint"), ExpandedFromPlacement);
    return true;
}

bool FBTBWorkshopDragCopyTest::RunTest(const FString& Parameters)
{
    const FString Root = MakeTestRoot(TEXT("DragCopy"));
    ON_SCOPE_EXIT { CleanupRoot(Root); };
    FBuildWorkshop Workshop;
    FString Error;
    if (!TestTrue(TEXT("Open an isolated design"), Workshop.Initialize(Root, Error) &&
        Workshop.SwitchTarget(EBuildTargetKind::PlayerDesign, TEXT("Drag Copy"), Error)))
    {
        AddError(Error);
        return false;
    }
    const auto* Part = FindPartByPrefab(Workshop.GetCatalog(), TEXT("2x2x2.prefab"));
    const FVector Down = -FVector::UpVector;
    Workshop.SetCameraLocation(FVector(0, 0, 500));
    if (!TestTrue(TEXT("Place an original and a blocker"), Part && Workshop.SetPendingPart(Part->Id, Error) &&
        Workshop.PlacePreview(FVector(0, 0, 1000), Down, Error) &&
        Workshop.PlacePreview(FVector(600, 0, 1000), Down, Error)))
    {
        AddError(Error);
        return false;
    }
    const FPlacedBlock Original = Workshop.GetSession().GetBlocks()[0];
    Workshop.SelectBlock(Original.Id);
    const FVector Axis = FVector::ForwardVector;
    const FVector Target = Original.CenterCm + Axis * 800.0;
    TestFalse(TEXT("A cursor inside the footprint cannot copy"),
        Workshop.DuplicateTowardAxisTarget(Axis, Original.CenterCm + Axis * 100.0));
    if (!TestTrue(TEXT("Two updates can create two copies without releasing the drag"),
        Workshop.DuplicateTowardAxisTarget(Axis, Target) && Workshop.DuplicateTowardAxisTarget(Axis, Target)))
    {
        return false;
    }
    TestTrue(TEXT("Selection advances by two footprints"),
        Workshop.GetSelectedBlock()->CenterCm.Equals(Original.CenterCm + Axis * 400.0));
    TestFalse(TEXT("A blocked adjacent cell stops the chain even with a clear target beyond it"),
        Workshop.DuplicateTowardAxisTarget(Axis, Target));
    FDesignDocument Saved;
    TestTrue(TEXT("Copies already exist on disk"), Workshop.GetLibrary().Load(EBuildTargetKind::PlayerDesign,
        Workshop.GetCurrentName(), Workshop.GetCatalog(), Saved, Error));
    TestEqual(TEXT("Original, blocker and two copies"), Saved.Parts.Num(), 4);
    TestTrue(TEXT("Undo removes one copy"), Workshop.Undo(Error));
    TestEqual(TEXT("Original, blocker and first copy remain"), Workshop.GetSession().GetBlockCount(), 3);
    return true;
}

bool FBTBBuildConnectorEditTest::RunTest(const FString& Parameters)
{
    const FString Root = MakeTestRoot(TEXT("ConnectorEdit"));
    FBuildWorkshop Workshop;
    FString Error;
    if (!TestTrue(TEXT("Open an isolated workshop"), Workshop.Initialize(Root, Error) &&
        Workshop.SwitchTarget(EBuildTargetKind::PlayerDesign, TEXT("Connector Edit"), Error)))
    {
        CleanupRoot(Root);
        return false;
    }

    const auto* Small = FindPartByPrefab(Workshop.GetCatalog(), TEXT("/1x1x1.prefab"));
    const auto* Turret = FindPartByPrefab(Workshop.GetCatalog(), TEXT("/Turret.prefab"));
    const FVector Origin(550, 50, 50);
    const FVector Direction = -FVector::ForwardVector;
    Workshop.SetCameraLocation(Origin);
    FBuildPreviewResult Preview;
    if (!TestTrue(TEXT("Place the base and select a restricted part"), Small && Turret &&
        Workshop.SetPendingPart(Small->Id, Error) &&
        Workshop.PlacePreview(FVector(50, 50, 500), -FVector::UpVector, Error) &&
        Workshop.SetPendingPart(Turret->Id, Error)))
    {
        CleanupRoot(Root);
        return false;
    }

    TestTrue(TEXT("With auto orient off, the hover keeps the authored rotation"),
        Workshop.PreviewAt(Origin, Direction, Preview) && Preview.Rotation.Equals(FQuat::Identity));
    Workshop.SetAutoOrientEnabled(true);
    TestTrue(TEXT("The restricted mounting face turns toward the side connector"),
        Workshop.PreviewAt(Origin, Direction, Preview) &&
        Preview.Rotation.RotateVector(-FVector::UpVector).Equals(Direction, 0.001) &&
        Preview.CenterCm.Equals(FVector(150, 50, 50), 0.001));

    if (!TestTrue(TEXT("Commit the same placement shown by the ghost"), Workshop.PlacePreview(Origin, Direction, Error)))
    {
        CleanupRoot(Root);
        return false;
    }

    const auto Placed = Workshop.GetSession().GetBlocks().Last();
    Workshop.SetTool(EBuildTool::Move);
    Workshop.SelectBlock(Placed.Id);
    const int32 UndoCount = Workshop.GetSession().GetUndoCount();
    TestFalse(TEXT("A drag into the base is blocked"),
        Workshop.PreviewAxisEdit(FVector::ForwardVector, -1, false, false, Preview));
    TestTrue(TEXT("A drag away can preview without changing the selected block or undo stack"),
        Workshop.PreviewAxisEdit(FVector::ForwardVector, 2, false, false, Preview) &&
        Preview.CenterCm.Equals(FVector(350, 50, 50), 0.001) &&
        Workshop.GetSelectedBlock()->CenterCm.Equals(Placed.CenterCm) &&
        Workshop.GetSession().GetUndoCount() == UndoCount);
    TestTrue(TEXT("One release commits one edit"), Workshop.MoveSelected(FVector::ForwardVector, 2, false, Error) &&
        Workshop.GetSession().GetUndoCount() == UndoCount + 1);
    TestTrue(TEXT("Undo autosaves the mounted pose again"), Workshop.Undo(Error));

    FDesignDocument Design;
    FBlockGraph Graph;
    TestTrue(TEXT("The saved mount reloads into the assembly graph with one edge"),
        FDesignStore::Load(Workshop.GetCurrentPath(), Workshop.GetCatalog(), Design, Error) &&
        Design.Parts.Num() == 2 && Design.Parts[1].Id == Placed.DesignPartId &&
        FBlockGraph::Build(Design, Workshop.GetCatalog(), Graph, Error) && Graph.GetEdgeCount() == 1);
    CleanupRoot(Root);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBBuildLibraryTest, "BTB.Build.Library",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBBuildLibraryTest::RunTest(const FString& Parameters)
{
    const FString Root = MakeTestRoot(TEXT("Library"));
    FBuildLibrary Library(Root);

    FDesignCatalog Catalog;
    if (!LoadCatalog(Catalog, *this))
    {
        CleanupRoot(Root);
        return false;
    }
    const FDesignPartDefinition* Cockpit = FindPartByPrefab(Catalog, TEXT("Cockpit.prefab"));
    if (!TestNotNull(TEXT("Cockpit part"), Cockpit))
    {
        CleanupRoot(Root);
        return false;
    }

    FString Error;
    TestTrue(TEXT("Create an empty player design"), Library.Create(EBuildTargetKind::PlayerDesign, TEXT("Alpha"),
        false, Error));
    TestFalse(TEXT("Refuse to overwrite an existing design"),
        Library.Create(EBuildTargetKind::PlayerDesign, TEXT("Alpha"), false, Error));
    TestTrue(TEXT("Error explains the collision"), Error.Contains(TEXT("already exists")));

    TArray<FString> Names;
    TestTrue(TEXT("List player designs"), Library.List(EBuildTargetKind::PlayerDesign, Names, Error));
    TestEqual(TEXT("One design is listed"), Names.Num(), 1);
    TestEqual(TEXT("The listed name matches"), Names[0], FString(TEXT("Alpha")));

    // Empty documents are a valid source state and must load as an empty design.
    FDesignDocument Empty;
    TestTrue(TEXT("An empty design loads"), Library.Load(EBuildTargetKind::PlayerDesign, TEXT("Alpha"), Catalog,
        Empty, Error));
    TestEqual(TEXT("An empty design has no parts"), Empty.Parts.Num(), 0);

    FBuildSession Session(Catalog);
    TestTrue(TEXT("Place a cockpit"), Session.Place(Cockpit->Id, FVector(0, 0, 100), FQuat::Identity, Error));
    FDesignDocument Saved = Session.ExportDesign(TEXT("Alpha"));
    TestTrue(TEXT("Save a nonempty design"), Library.Save(EBuildTargetKind::PlayerDesign, TEXT("Alpha"), Catalog,
        Saved, Error));
    TestTrue(TEXT("Saved file has bytes"), Library.GetSizeBytes(EBuildTargetKind::PlayerDesign, TEXT("Alpha")) > 0);

    FDesignDocument Loaded;
    TestTrue(TEXT("Reload the saved design"), Library.Load(EBuildTargetKind::PlayerDesign, TEXT("Alpha"), Catalog,
        Loaded, Error));
    TestEqual(TEXT("Reload preserves the part count"), Loaded.Parts.Num(), 1);
    TestEqual(TEXT("Reload uses the library name"), Loaded.Id, FString(TEXT("Alpha")));

    TestTrue(TEXT("Rename the design"), Library.Rename(EBuildTargetKind::PlayerDesign, TEXT("Alpha"), TEXT("Beta"),
        Error));
    TestFalse(TEXT("The old name is gone"), Library.Exists(EBuildTargetKind::PlayerDesign, TEXT("Alpha")));
    TestTrue(TEXT("The new name exists"), Library.Exists(EBuildTargetKind::PlayerDesign, TEXT("Beta")));

    FString Duplicate;
    TestTrue(TEXT("Duplicate the design"), Library.Duplicate(EBuildTargetKind::PlayerDesign, TEXT("Beta"),
        Duplicate, Error));
    TestEqual(TEXT("The copy is named like the source"), Duplicate, FString(TEXT("Beta Copy")));
    TestTrue(TEXT("The copy exists"), Library.Exists(EBuildTargetKind::PlayerDesign, Duplicate));

    TestTrue(TEXT("Delete the copy"), Library.Delete(EBuildTargetKind::PlayerDesign, Duplicate, Error));
    TestFalse(TEXT("The deleted copy is gone"), Library.Exists(EBuildTargetKind::PlayerDesign, Duplicate));
    TestFalse(TEXT("Deleting a missing design fails"),
        Library.Delete(EBuildTargetKind::PlayerDesign, TEXT("Nope"), Error));

    TestFalse(TEXT("Reject path traversal"), FBuildLibrary::IsValidName(TEXT("../escape"), Error));
    TestFalse(TEXT("Reject a trailing period"), FBuildLibrary::IsValidName(TEXT("name."), Error));
    TestTrue(TEXT("Spaces are legal"), FBuildLibrary::IsValidName(TEXT("Finch Mk II"), Error));

    // Each kind has its own directory and cannot see the others.
    TestTrue(TEXT("Create an enemy design"), Library.Create(EBuildTargetKind::EnemyDesign, TEXT("Raider"), false,
        Error));
    TestTrue(TEXT("Enemy list has its own entry"), Library.List(EBuildTargetKind::EnemyDesign, Names, Error) &&
        Names.Num() == 1 && Names[0] == TEXT("Raider"));
    TestTrue(TEXT("Building list stays empty"), Library.List(EBuildTargetKind::BuildingDesign, Names, Error) &&
        Names.Num() == 0);

    CleanupRoot(Root);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWorkshopUnitySaveTest, "BTB.Build.WorkshopUnitySave",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBWorkshopUnitySaveTest::RunTest(const FString& Parameters)
{
    const FString Root = MakeTestRoot(TEXT("UnitySave"));
    const FString SourceRoot = Root / TEXT("Unity");
    const FString Original = SourceRoot / TEXT("BuildingBlueprints/Old Outpost.json");
    IFileManager::Get().MakeDirectory(*(SourceRoot / TEXT("BuildingBlueprints")), true);
    const FString Legacy = TEXT(R"json({"siegeCoreId":"old-core","foundation":{"width":8},"outpost":{"radius":12},"blocks":[{"id":"old-core","resourcePath":"Assets/Resources/Blocks/1x1x1.prefab","x":1,"y":1,"z":1,"posX":0.5,"posY":0.5,"posZ":0.5,"rotX":0,"rotY":0,"rotZ":0,"rotW":1,"cargo":[{"opaque":17}]}]})json");
    const FBuildLibrary Library(Root / TEXT("UE"));
    FBuildWorkshop Workshop;
    FString Error;
    if (!TestTrue(TEXT("Write Unity-format source"), FFileHelper::SaveStringToFile(Legacy, *Original)) ||
        !TestTrue(TEXT("Start in a separate UE library"), Workshop.Initialize(Root / TEXT("UE"), Error)) ||
        !TestTrue(TEXT("Place a legacy document in the UE library"),
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(
                Library.GetPath(EBuildTargetKind::BuildingDesign, TEXT("Old Outpost"))), true) &&
            FFileHelper::SaveStringToFile(Legacy, *Library.GetPath(EBuildTargetKind::BuildingDesign, TEXT("Old Outpost")))) ||
        !TestTrue(TEXT("Open the named imported building"),
            Workshop.SwitchTarget(EBuildTargetKind::BuildingDesign, TEXT("Old Outpost"), Error)))
    {
        AddError(Error);
        CleanupRoot(Root);
        return false;
    }
    const FPlacedBlock& First = Workshop.GetSession().GetBlocks()[0];
    Workshop.SelectBlock(First.Id);
    TestTrue(TEXT("Move the legacy block and autosave"), Workshop.MoveSelected(FVector::ForwardVector, 1, false, Error));
    FDesignDocument Reloaded;
    const FString Path = Workshop.GetCurrentPath();
    TestTrue(TEXT("Read autosave with the normal runtime reader"),
        FDesignStore::Load(Path, Workshop.GetCatalog(), Reloaded, Error));
    if (TestEqual(TEXT("Saved block count"), Reloaded.Parts.Num(), 1))
    {
        TestEqual(TEXT("Stable part ID survives"), Reloaded.Parts[0].Id, FString(TEXT("old-core")));
        TestEqual(TEXT("The position changed"), Reloaded.Parts[0].LocalTransform.GetLocation().X, 150.0);
        TestTrue(TEXT("Legacy opaque cargo survives"),
            Reloaded.Parts[0].SourceFields && Reloaded.Parts[0].SourceFields->HasField(TEXT("cargo")));
    }
    TestTrue(TEXT("Construction metadata survives"), Reloaded.SourceFields &&
        Reloaded.SourceFields->GetStringField(TEXT("siegeCoreId")) == TEXT("old-core") &&
        Reloaded.SourceFields->HasField(TEXT("foundation")) && Reloaded.SourceFields->HasField(TEXT("outpost")));
    FString AfterSource;
    FFileHelper::LoadFileToString(AfterSource, *Original);
    TestEqual(TEXT("Unity source stays byte-for-byte unchanged"), AfterSource, Legacy);
    CleanupRoot(Root);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBBuildWorkshopTest, "BTB.Build.Workshop",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBBuildWorkshopTest::RunTest(const FString& Parameters)
{
    const FString Root = MakeTestRoot(TEXT("Workshop"));
    FBuildWorkshop Workshop;
    FString Error;
    if (!TestTrue(TEXT("Workshop initializes"), Workshop.Initialize(Root, Error)))
    {
        AddError(Error);
        CleanupRoot(Root);
        return false;
    }
    const FDesignPartDefinition* Cockpit = FindPartByPrefab(Workshop.GetCatalog(), TEXT("Cockpit.prefab"));
    const FDesignPartDefinition* Small = FindPartByPrefab(Workshop.GetCatalog(), TEXT("1x1x1.prefab"));
    const FDesignPartDefinition* Large = FindPartByPrefab(Workshop.GetCatalog(), TEXT("2x2x2.prefab"));
    if (!TestNotNull(TEXT("Cockpit"), Cockpit) || !TestNotNull(TEXT("Small block"), Small) ||
        !TestNotNull(TEXT("Large block"), Large))
    {
        CleanupRoot(Root);
        return false;
    }

    Workshop.SetCameraLocation(FVector(0, 0, 500));
    TestTrue(TEXT("Open the first player design"), Workshop.SwitchTargetKind(EBuildTargetKind::PlayerDesign, Error));
    TestTrue(TEXT("Player target is active"), Workshop.GetTargetKind() == EBuildTargetKind::PlayerDesign);
    TestEqual(TEXT("A fresh design starts empty"), Workshop.GetSession().GetBlockCount(), 0);
    TestFalse(TEXT("Opening an untouched draft does not create a save"),
        Workshop.GetLibrary().Exists(EBuildTargetKind::PlayerDesign, Workshop.GetCurrentName()));

    TestTrue(TEXT("Choose the cockpit"), Workshop.SetPendingPart(Cockpit->Id, Error));
    TestTrue(TEXT("Choosing a part enters Build"), Workshop.GetTool() == EBuildTool::Build);
    const FVector Down(0, 0, -1);
    TestTrue(TEXT("Place the first cockpit"), Workshop.PlacePreview(FVector(0, 0, 1000), Down, Error));
    TestEqual(TEXT("One block after the cockpit"), Workshop.GetSession().GetBlockCount(), 1);
    TestTrue(TEXT("First edit persists without the Save button"),
        Workshop.GetLibrary().Exists(EBuildTargetKind::PlayerDesign, Workshop.GetCurrentName()));
    TestEqual(TEXT("Cockpit stat is one"), Workshop.GetStats().CockpitCount, 1);

    TestTrue(TEXT("Choose a small block"), Workshop.SetPendingPart(Small->Id, Error));
    TestTrue(TEXT("Place a block beside the cockpit"), Workshop.PlacePreview(FVector(300, 0, 1000), Down, Error));
    TestEqual(TEXT("Two blocks placed"), Workshop.GetSession().GetBlockCount(), 2);
    TestEqual(TEXT("Stats count both blocks"), Workshop.GetStats().BlockCount, 2);
    TestTrue(TEXT("Mass is accumulated"), Workshop.GetStats().MassKg > 0.0f);

    // A second cockpit is refused by the session rule before any file write.
    TestTrue(TEXT("Choose the cockpit again"), Workshop.SetPendingPart(Cockpit->Id, Error));
    FBuildPreviewResult Rejected;
    TestFalse(TEXT("Preview rejects a second cockpit"), Workshop.PreviewAt(FVector(-300, 0, 1000), Down, Rejected));
    TestTrue(TEXT("Reason mentions the cockpit rule"), Rejected.Reason.Contains(TEXT("Cockpit")));

    // Undo/redo restore the exact part counts and counters.
    TestTrue(TEXT("Undo the block"), Workshop.Undo(Error));
    TestEqual(TEXT("Undo removes one block"), Workshop.GetSession().GetBlockCount(), 1);
    TestTrue(TEXT("Redo restores it"), Workshop.Redo(Error));
    TestEqual(TEXT("Redo brings the count back"), Workshop.GetSession().GetBlockCount(), 2);
    TestEqual(TEXT("Undo counter is one"), Workshop.GetActionCounts().Undone, 1);
    TestEqual(TEXT("Redo counter is one"), Workshop.GetActionCounts().Redone, 1);

    const auto OriginalGroup = Workshop.GetSession().GetBlocks();
    const int32 History = Workshop.GetSession().GetUndoCount();
    const int32 PortsBefore = Workshop.ExposedPorts().Num();
    FBuildPreviewResult GroupPreview;
    TestTrue(TEXT("Select all enters move and previews every part"), Workshop.SelectAll() &&
        Workshop.GetTool() == EBuildTool::Move &&
        Workshop.PreviewAxisEdit(FVector::RightVector, 1, false, false, GroupPreview) && GroupPreview.Group.Num() == 2);
    TestFalse(TEXT("Remote group edit rejected"), Workshop.MoveSelected(FVector::RightVector, 100, false, Error));
    TestTrue(TEXT("Failed drag is atomic"), Workshop.GetSession().GetUndoCount() == History &&
        Workshop.GetSession().GetBlocks()[0].CenterCm.Equals(OriginalGroup[0].CenterCm));
    TestTrue(TEXT("One action translates both parts"), Workshop.MoveSelected(FVector::RightVector, 1, false, Error) &&
        Workshop.GetSession().GetUndoCount() == History + 1 &&
        Workshop.GetSession().GetBlocks()[1].CenterCm.Equals(OriginalGroup[1].CenterCm + FVector(0, 100, 0)));
    TestTrue(TEXT("Rotate entire group"), Workshop.RotateSelected(FVector::UpVector, 90, Error));
    const auto& Turned = Workshop.GetSession().GetBlocks();
    TestTrue(TEXT("Relative offset rotates about the same pivot"), (Turned[1].CenterCm - Turned[0].CenterCm).Equals(
        (OriginalGroup[1].CenterCm - OriginalGroup[0].CenterCm).RotateAngleAxis(90, FVector::UpVector), 0.001));
    for (int32 Turn = 0; Turn < 3; ++Turn)
    {
        TestTrue(TEXT("Turn about fixed pivot"), Workshop.RotateSelected(FVector::UpVector, 90, Error));
    }
    TestTrue(TEXT("Four turns leave both blocks at their translated positions"),
        Turned[0].CenterCm.Equals(OriginalGroup[0].CenterCm + FVector(0, 100, 0), 0.001) &&
        Turned[1].CenterCm.Equals(OriginalGroup[1].CenterCm + FVector(0, 100, 0), 0.001));
    TestTrue(TEXT("Step back to the first turn"), Workshop.Undo(Error) && Workshop.Undo(Error) &&
        Workshop.Undo(Error) && Workshop.SelectAll());
    TestTrue(TEXT("Delete preserves cockpit and invalidates connector cache"), Workshop.DeleteSelected(Error) &&
        Workshop.GetStats().CockpitCount == 1 && Workshop.GetStats().BlockCount == 1 &&
        Workshop.ExposedPorts().Num() < PortsBefore);
    TestTrue(TEXT("Group delete can be undone and redone"), Workshop.Undo(Error) && Workshop.Redo(Error) &&
        Workshop.GetSession().GetBlockCount() == 1);
    TestTrue(TEXT("Undo restores original identities and locations"), Workshop.Undo(Error) &&
        Workshop.Undo(Error) && Workshop.Undo(Error) && Workshop.GetSession().GetBlockCount() == 2 &&
        Workshop.GetSession().GetBlocks()[1].DesignPartId == OriginalGroup[1].DesignPartId &&
        Workshop.GetSession().GetBlocks()[1].CenterCm.Equals(OriginalGroup[1].CenterCm));

    // Pick, move, rotate and delete the small block.
    int32 PickedId = INDEX_NONE;
    FVector Point = FVector::ZeroVector;
    FVector Normal = FVector::ZeroVector;
    // Ground placement puts an odd footprint on half cells, so the 1x1x1 sits at (250, 50, 50).
    TestTrue(TEXT("Ray pick finds the small block"),
        Workshop.PickBlock(FVector(250, 50, 1000), Down, 2000, PickedId, Point, Normal));
    TestTrue(TEXT("Picked block is selected"), Workshop.SelectBlock(PickedId));
    TestEqual(TEXT("Picked id matches the selection"), Workshop.GetSelectedBlockId(), PickedId);
    TestTrue(TEXT("Normal points up"), Normal.Equals(FVector::UpVector, 0.01));
    TestTrue(TEXT("Move the block one cell"), Workshop.MoveSelected(FVector::ForwardVector, 1, false, Error));
    const FPlacedBlock* Moved = Workshop.GetSession().FindBlock(PickedId);
    TestNotNull(TEXT("Moved block exists"), Moved);
    TestTrue(TEXT("Move snaps to the grid"), Moved && Moved->CenterCm.Equals(FVector(350, 50, 50), 0.1));
    TestTrue(TEXT("Rotate the block"), Workshop.RotateSelected(FVector::UpVector, 90, Error));
    TestTrue(TEXT("Delete the block"), Workshop.DeleteSelected(Error));
    TestEqual(TEXT("Delete leaves the cockpit"), Workshop.GetSession().GetBlockCount(), 1);

    TestTrue(TEXT("Save the player design"), Workshop.SaveCurrent(Error));
    TestTrue(TEXT("Autosave wrote the file"), Workshop.GetLibrary().Exists(EBuildTargetKind::PlayerDesign,
        Workshop.GetCurrentName()));

    // Enemy target: independent file and name.
    TestTrue(TEXT("Switch to an enemy design"),
        Workshop.SwitchTarget(EBuildTargetKind::EnemyDesign, TEXT("Raider Test"), Error));
    TestTrue(TEXT("Enemy target is active"), Workshop.GetTargetKind() == EBuildTargetKind::EnemyDesign);
    TestTrue(TEXT("Enemy design starts empty"), Workshop.GetSession().GetBlockCount() == 0);
    TestTrue(TEXT("Choose a block for the enemy"), Workshop.SetPendingPart(Large->Id, Error));
    TestTrue(TEXT("Place an enemy block"), Workshop.PlacePreview(FVector(0, 0, 1000), Down, Error));

    // Building target: no cockpit, but ordinary blocks are allowed.
    TestTrue(TEXT("Switch to a building design"),
        Workshop.SwitchTarget(EBuildTargetKind::BuildingDesign, TEXT("Wall Test"), Error));
    TestTrue(TEXT("Choose a cockpit for a building"), Workshop.SetPendingPart(Cockpit->Id, Error));
    TestFalse(TEXT("Building placement rejects a cockpit"),
        Workshop.PlacePreview(FVector(0, 0, 1000), Down, Error));
    TestTrue(TEXT("Reason mentions ground support"), Error.Contains(TEXT("ground support")));
    TestTrue(TEXT("Choose a building block"), Workshop.SetPendingPart(Small->Id, Error));
    TestTrue(TEXT("Place a building block"), Workshop.PlacePreview(FVector(0, 0, 1000), Down, Error));
    TestTrue(TEXT("The building file is created by autosave"),
        Workshop.GetLibrary().Exists(EBuildTargetKind::BuildingDesign, TEXT("Wall Test")));

    // Base target: same structure rules, separate directory.
    TestTrue(TEXT("Switch to a base design"), Workshop.SwitchTarget(EBuildTargetKind::BaseDesign,
        TEXT("Fort Test"), Error));
    const auto* Core = Workshop.GetCatalog().FindByPredicate([](const auto& Part) { return Part.bBaseCore; });
    if (!TestNotNull(TEXT("Dedicated base core is in the catalog"), Core))
    {
        return false;
    }
    TestTrue(TEXT("Choose the dedicated base core"), Workshop.SetPendingPart(Core->Id, Error));
    TestTrue(TEXT("Place the base core"), Workshop.PlacePreview(FVector(0, 0, 1000), Down, Error));
    TestFalse(TEXT("A second core cannot be placed on an empty cell"),
        Workshop.PlacePreview(FVector(500, 0, 1000), Down, Error));
    TestTrue(TEXT("The base file is created"), Workshop.GetLibrary().Exists(EBuildTargetKind::BaseDesign,
        TEXT("Fort Test")));
    FDesignDocument SavedBase;
    TestTrue(TEXT("Reload the base draft"), Workshop.GetLibrary().Load(EBuildTargetKind::BaseDesign, TEXT("Fort Test"),
        Workshop.GetCatalog(), SavedBase, Error));
    TestTrue(TEXT("The base core references the same saved instance"), SavedBase.Parts.Num() == 1 &&
        SavedBase.CorePartId == SavedBase.Parts[0].Id);
    TestTrue(TEXT("The new draft has a foundation footprint"), SavedBase.Foundation.IsSet());
    TestFalse(TEXT("Base Core cannot be saved in a standalone building"),
        Workshop.GetLibrary().Save(EBuildTargetKind::BuildingDesign, TEXT("Invalid"), Workshop.GetCatalog(),
            SavedBase, Error));

    // Switching back reloads the player file rather than the last edited structure.
    TestTrue(TEXT("Return to the player design"), Workshop.SwitchTarget(EBuildTargetKind::PlayerDesign,
        TEXT("My Design"), Error));
    TestEqual(TEXT("Player design survived the round trip"), Workshop.GetSession().GetBlockCount(), 1);
    TestEqual(TEXT("Player stat is one cockpit"), Workshop.GetStats().CockpitCount, 1);
    TestFalse(TEXT("Base Core is absent from the player palette"), Workshop.GetPartIds().Contains(Core->Id));
    TestFalse(TEXT("Directly selecting a core in a vehicle workshop is also rejected"),
        Workshop.SetPendingPart(Core->Id, Error));
    TestTrue(TEXT("SwitchTargetKind remembers the enemy target"),
        Workshop.SwitchTargetKind(EBuildTargetKind::EnemyDesign, Error) &&
        Workshop.GetCurrentName() == TEXT("Raider Test"));

    // Rename and duplicate through the workshop keep the active target consistent.
    TestTrue(TEXT("Rename the enemy design"), Workshop.RenameTarget(TEXT("Raider Renamed"), Error));
    TestTrue(TEXT("Renamed file exists"), Workshop.GetLibrary().Exists(EBuildTargetKind::EnemyDesign,
        TEXT("Raider Renamed")));
    FString CopyName;
    TestTrue(TEXT("Duplicate the enemy design"), Workshop.DuplicateTarget(CopyName, Error));
    TestEqual(TEXT("Duplicate becomes active"), Workshop.GetCurrentName(), CopyName);

    CleanupRoot(Root);
    return true;
}

// The menu must not keep one workshop entry per legacy sortie. The migration moves the old
// "<design> <mission> <22-char id>" copies aside and leaves real player designs untouched.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBArchiveSortieDesignsTest, "BTB.Build.ArchiveSortieDesigns",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBArchiveSortieDesignsTest::RunTest(const FString&)
{
    const FString Root = MakeTestRoot(TEXT("SortieArchive"));
    const FString Designs = Root / TEXT("Designs");
    IFileManager::Get().MakeDirectory(*Designs, true);
    const FString Id = FGuid::NewGuid().ToString(EGuidFormats::Short);
    const FString SiegeName = FString::Printf(TEXT("Finch Siege %s.design.json"), *Id);
    const FString ExplorationName = FString::Printf(TEXT("SalvageFinch Exploration -%s.design.json"), *Id);
    TestTrue(TEXT("Write a legacy siege copy"), FFileHelper::SaveStringToFile(TEXT("{}"), *(Designs / SiegeName)));
    TestTrue(TEXT("Write a legacy exploration copy"),
        FFileHelper::SaveStringToFile(TEXT("{}"), *(Designs / ExplorationName)));
    FFileHelper::SaveStringToFile(TEXT("{}"), *(Designs / (SiegeName + TEXT(".cargo.bak"))));
    const FString KeptNames[] = {TEXT("My Design.design.json"), TEXT("Finch Siege.design.json")};
    for (const FString& Kept : KeptNames)
    {
        TestTrue(TEXT("Write a current design"), FFileHelper::SaveStringToFile(TEXT("{}"), *(Designs / Kept)));
    }

    FString Error;
    const int32 Archived = ArchiveLegacySortieDesigns(Root, Error);
    TestEqual(TEXT("Both legacy per-sortie copies move to the archive"), Archived, 2);
    TestTrue(TEXT("The migration reports no error"), Error.IsEmpty());
    TestFalse(TEXT("The legacy siege copy is no longer listed"),
        IFileManager::Get().FileExists(*(Designs / SiegeName)));
    TestFalse(TEXT("The legacy exploration copy is no longer listed"),
        IFileManager::Get().FileExists(*(Designs / ExplorationName)));
    TestTrue(TEXT("The stable design copy stays in the library"),
        IFileManager::Get().FileExists(*(Designs / TEXT("Finch Siege.design.json"))));
    TestTrue(TEXT("A normal player design stays in the library"),
        IFileManager::Get().FileExists(*(Designs / TEXT("My Design.design.json"))));
    TestTrue(TEXT("The archive keeps the moved files"),
        IFileManager::Get().DirectoryExists(*(Root / TEXT("Archive/Sorties"))));

    CleanupRoot(Root);
    return true;
}
#endif
