// Covers grid snapping for both authored sizes, overlap rejection, and undo/redo restoring cells and counts.
#include "Build/BuildGrid.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

using namespace BTB::Build;
using namespace BTB::Design;

namespace
{
const FDesignPartDefinition* FindBuildCatalogPart(const FDesignCatalog& Catalog, const TCHAR* Prefab)
{
    return Catalog.FindByPredicate([Prefab](const FDesignPartDefinition& Entry)
    {
        return Entry.UnityPath.EndsWith(Prefab);
    });
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBBuildGridTest, "BTB.Build.Grid",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBBuildGridTest::RunTest(const FString& Parameters)
{
    FDesignCatalog Catalog;
    FString Error;
    if (!TestTrue(TEXT("Load part catalog"),
        FDesignStore::LoadCatalog(FPaths::ProjectConfigDir() / TEXT("DesignParts.json"), Catalog, Error)))
    {
        AddError(Error);
        return false;
    }
    const FDesignPartDefinition* Small = FindBuildCatalogPart(Catalog, TEXT("1x1x1.prefab"));
    const FDesignPartDefinition* Large = FindBuildCatalogPart(Catalog, TEXT("2x2x2.prefab"));
    const FDesignPartDefinition* Cockpit = FindBuildCatalogPart(Catalog, TEXT("Cockpit.prefab"));
    if (!TestNotNull(TEXT("Small part"), Small) || !TestNotNull(TEXT("Large part"), Large) ||
        !TestNotNull(TEXT("Cockpit part"), Cockpit))
    {
        return false;
    }
    TestTrue(TEXT("Small part is one cell"), Small->GridSizeCells == FIntVector(1, 1, 1));
    TestTrue(TEXT("Large part is two cells"), Large->GridSizeCells == FIntVector(2, 2, 2));

    const FBuildGeometry Geometry(100.0f);
    // Odd dimensions center on half cells; even dimensions center on whole cells.
    TestTrue(TEXT("Odd footprint snaps to a half cell"),
        Geometry.SnapCenterByMinCorner(FVector(50, 50, 50), FQuat::Identity, FIntVector(1, 1, 1)).Equals(
            FVector(50, 50, 50), 0.001));
    TestTrue(TEXT("Odd footprint keeps its half cell off the origin"),
        Geometry.SnapCenterByMinCorner(FVector(150, 50, 50), FQuat::Identity, FIntVector(1, 1, 1)).Equals(
            FVector(150, 50, 50), 0.001));
    TestTrue(TEXT("Even footprint rounds to a whole cell"),
        Geometry.SnapCenterByMinCorner(FVector(150, 150, 150), FQuat::Identity, FIntVector(2, 2, 2)).Equals(
            FVector(200, 200, 200), 0.001));

    // A quarter turn moves an asymmetric footprint by half a cell on the turned axes.
    const FVector Rotated = Geometry.CalculateRotationPosition(FVector(150, 0, 50), FQuat::Identity,
        FQuat(FVector::UpVector, HALF_PI), FIntVector(1, 2, 1));
    TestTrue(TEXT("Rotating an asymmetric footprint re-anchors it"), Rotated.Equals(FVector(100, 50, 50), 0.001));
    const FQuat Snapped = FBuildGeometry::SnapRotationToGrid(FQuat(FVector::UpVector, 0.985));
    TestTrue(TEXT("Rotation snaps to the nearest quarter turn"),
        Snapped.Equals(FQuat(FVector::UpVector, HALF_PI), 0.001));

    const FBox LargeBounds = Geometry.GetBounds(FVector(200, 200, 200), FQuat(FVector::UpVector, HALF_PI),
        FIntVector(2, 2, 2));
    TestTrue(TEXT("Quarter turns keep the bounds exact"), LargeBounds.Min.Equals(FVector(100, 100, 100), 0.001) &&
        LargeBounds.Max.Equals(FVector(300, 300, 300), 0.001));
    const FQuat CompoundTurn = FQuat(FVector::UpVector, HALF_PI) * FQuat(FVector::ForwardVector, HALF_PI);
    const FIntVector SlabSize(2, 2, 1);
    const FVector SlabCenter = Geometry.CalculateRotationPosition(FVector(0, 100, 150),
        FQuat::Identity, CompoundTurn, SlabSize);
    const FBox Slab = Geometry.GetBounds(SlabCenter, CompoundTurn, SlabSize);
    TestTrue(TEXT("Compound turn aligns the thin axis and keeps the footprint on grid"),
        Slab.Min == FVector::ZeroVector && Slab.Max == FVector(100, 200, 200));
    TestFalse(TEXT("A block touching the rotated thin face is allowed"),
        FBuildGeometry::Overlaps(Slab, FBox(FVector(100, 0, 0), FVector(200, 100, 100))));
    TestTrue(TEXT("A block inside the tall side of the rotated slab is rejected"),
        FBuildGeometry::Overlaps(Slab, FBox(FVector(0, 100, 100), FVector(100, 200, 200))));
    TestFalse(TEXT("Touching faces do not count as overlap"),
        FBuildGeometry::Overlaps(FBox(FVector(100, 0, 0), FVector(200, 100, 100)),
            FBox(FVector(200, 0, 0), FVector(300, 100, 100))));
    TestTrue(TEXT("Intersecting boxes overlap"),
        FBuildGeometry::Overlaps(FBox(FVector(100, 0, 0), FVector(200, 100, 100)),
            FBox(FVector(199, 0, 0), FVector(300, 100, 100))));

    // Empty grid session.
    FBuildSession Session(Catalog);
    TestEqual(TEXT("The grid starts empty"), Session.GetBlockCount(), 0);
    FString Reason;
    TestTrue(TEXT("Place a one-cell part"), Session.Place(Small->Id, FVector(0, 0, 0), FQuat::Identity, Reason));
    TestTrue(TEXT("Place a two-cell part beside it"),
        Session.Place(Large->Id, FVector(200, 0, 0), FQuat::Identity, Reason));
    TestEqual(TEXT("Two parts placed"), Session.GetBlockCount(), 2);
    const FPlacedBlock* First = Session.FindBlock(0);
    const FPlacedBlock* Second = Session.FindBlock(1);
    if (!TestNotNull(TEXT("First block"), First) || !TestNotNull(TEXT("Second block"), Second))
    {
        return false;
    }
    TestTrue(TEXT("First part keeps its half-cell center"), First->CenterCm.Equals(FVector(50, 50, 50), 0.001));
    TestTrue(TEXT("Second part occupies a whole cell"), Second->CenterCm.Equals(FVector(200, 0, 0), 0.001));

    // Overlap and cockpit rules.
    TestFalse(TEXT("Overlapping placement is rejected"),
        Session.Place(Small->Id, FVector(40, 40, 40), FQuat::Identity, Reason));
    TestTrue(TEXT("First cockpit is allowed"),
        Session.Place(Cockpit->Id, FVector(0, 300, 0), FQuat::Identity, Reason));
    TestEqual(TEXT("Cockpit count is tracked"), Session.GetCockpitCount(), 1);
    TestFalse(TEXT("A second cockpit is rejected"),
        Session.Place(Cockpit->Id, FVector(400, 300, 0), FQuat::Identity, Reason));
    TestFalse(TEXT("The last cockpit cannot be deleted"), Session.Delete(2, Reason));
    TestEqual(TEXT("Rejected actions leave the part count alone"), Session.GetBlockCount(), 3);

    // Delete, then undo restores the exact block and part count.
    TestTrue(TEXT("Delete the first block"), Session.Delete(0, Reason));
    TestEqual(TEXT("Delete lowers the part count"), Session.GetBlockCount(), 2);
    TestTrue(TEXT("Undo restores the deleted block"), Session.Undo());
    TestEqual(TEXT("Undo restores the part count"), Session.GetBlockCount(), 3);
    const FPlacedBlock* Restored = Session.FindBlock(0);
    TestTrue(TEXT("Undo restores the grid cell"), Restored && Restored->CenterCm.Equals(FVector(50, 50, 50), 0.001));
    TestEqual(TEXT("Undo restores the undo stack size"), Session.GetUndoCount(), 3);
    TestTrue(TEXT("Redo removes the block again"), Session.Redo());
    TestEqual(TEXT("Redo keeps the part count consistent"), Session.GetBlockCount(), 2);
    TestTrue(TEXT("Undo after redo restores it again"), Session.Undo());
    TestEqual(TEXT("Part count is consistent after undo/redo"), Session.GetBlockCount(), 3);

    // Rotation keeps the cell and undo restores the previous orientation.
    const FQuat QuarterTurn = FQuat(FVector::UpVector, HALF_PI);
    TestTrue(TEXT("Rotate the large part"), Session.Rotate(1, QuarterTurn, Reason));
    const FPlacedBlock* RotatedBlock = Session.FindBlock(1);
    TestTrue(TEXT("Rotation keeps the grid cell"), RotatedBlock &&
        RotatedBlock->CenterCm.Equals(FVector(200, 0, 0), 0.001) &&
        RotatedBlock->Rotation.Equals(QuarterTurn, 0.001));
    TestTrue(TEXT("Undo rotation"), Session.Undo());
    const FPlacedBlock* Unrotated = Session.FindBlock(1);
    TestTrue(TEXT("Undo restores the previous orientation"), Unrotated &&
        Unrotated->Rotation.Equals(FQuat::Identity, 0.001) &&
        Unrotated->CenterCm.Equals(FVector(200, 0, 0), 0.001));

    // Move to the next cell and undo back.
    TestTrue(TEXT("Move the large part"), Session.Move(1, FVector(100, 0, 0), Reason));
    TestTrue(TEXT("Move lands on the next cell"),
        Session.FindBlock(1) && Session.FindBlock(1)->CenterCm.Equals(FVector(300, 0, 0), 0.001));
    TestTrue(TEXT("Undo move"), Session.Undo());
    TestTrue(TEXT("Undo restores the move"),
        Session.FindBlock(1) && Session.FindBlock(1)->CenterCm.Equals(FVector(200, 0, 0), 0.001));

    // The exported design round-trips through the store with the same part count and cells.
    const FDesignDocument Design = Session.ExportDesign(TEXT("build-test"));
    TestEqual(TEXT("Export keeps every part"), Design.Parts.Num(), Session.GetBlockCount());
    const FString Directory = FPaths::ProjectSavedDir() / TEXT("BuildTests") / FGuid::NewGuid().ToString();
    struct FCleanup
    {
        FString Directory;
        ~FCleanup() { IFileManager::Get().DeleteDirectory(*Directory, false, true); }
    } Cleanup{Directory};
    const FString Path = Directory / TEXT("session.design.json");
    if (!TestTrue(TEXT("Export saves"), FDesignStore::Save(Path, Catalog, Design, Error)))
    {
        AddError(Error);
        return false;
    }
    FDesignDocument Loaded;
    if (!TestTrue(TEXT("Export reloads"), FDesignStore::Load(Path, Catalog, Loaded, Error)))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("Reload keeps the part count"), Loaded.Parts.Num(), Design.Parts.Num());
    TestTrue(TEXT("Reload keeps the first cell"), Loaded.Parts.ContainsByPredicate([](const FDesignPart& Part)
    {
        return Part.LocalTransform.GetLocation().Equals(FVector(50, 50, 50), 0.01) &&
            Part.LocalTransform.GetScale3D().Equals(FVector(1, 1, 1), 0.01);
    }));

    FBuildSession Imported(Catalog);
    TestTrue(TEXT("A saved design imports"), Imported.ImportDesign(Loaded, Error));
    TestEqual(TEXT("Import restores the part count"), Imported.GetBlockCount(), Loaded.Parts.Num());
    TestEqual(TEXT("Import rebuilds the cockpit count"), Imported.GetCockpitCount(), 1);
    TestEqual(TEXT("Import starts with an empty history"), Imported.GetUndoCount(), 0);
    TestFalse(TEXT("Import clears the redo stack as well"), Imported.Redo());
    Session.ClearHistory();
    TestFalse(TEXT("Cleared history cannot undo"), Session.Undo());
    TestFalse(TEXT("Cleared history cannot redo"), Session.Redo());
    return true;
}
#endif
