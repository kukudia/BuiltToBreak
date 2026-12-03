// Covers the single-support branch, removable boundary, damage fragments and support ratio.
#include "Build/StructureSupport.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Build;

namespace
{
FStructureBlock MakeBlock(int32 Id, int32 X)
{
    FStructureBlock Block;
    Block.Id = Id;
    Block.Cell = FIntVector(X, 0, 0);
    return Block;
}

FStructureFootprint MakeFootprint(int32 Cells, int32 Grounded)
{
    FStructureFootprint Footprint;
    Footprint.MinCell = FIntPoint(0, 0);
    Footprint.MaxCell = FIntPoint(FMath::Max(0, Cells - 1), 0);
    for (int32 Index = 0; Index < Grounded; ++Index)
    {
        Footprint.GroundedCells.Add(FIntPoint(Index, 0));
    }
    return Footprint;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBStructureSupportTest, "BTB.Build.StructureSupport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBStructureSupportTest::RunTest(const FString& Parameters)
{
    const TArray<FStructureBlock> Chain = {MakeBlock(1, 0), MakeBlock(2, 1), MakeBlock(3, 2)};
    const TArray<FIntPoint> Connections = {FIntPoint(1, 2), FIntPoint(2, 3)};
    FStructureFootprint Footprint = MakeFootprint(4, 1);

    FStructureSupport Support = FStructureSupportSolver::Evaluate(Chain, Connections, Footprint);
    TestTrue(TEXT("The grounded chain is fully supported"), Support.bFullySupported);
    TestEqual(TEXT("All three blocks are supported"), Support.SupportedBlocks.Num(), 3);
    TestEqual(TEXT("Support ratio counts grounded footprint cells"), Support.SupportRatio, 0.25f, 1e-5f);
    TestTrue(TEXT("The first block sits on the ground"), FStructureSupportSolver::HasGroundSupport(Chain[0], Footprint));
    TestFalse(TEXT("The second block has no ground connector sample"),
        FStructureSupportSolver::HasGroundSupport(Chain[1], Footprint));

    // Removing the only grounded block strands the rest of the chain.
    FStructureSupport After;
    TestFalse(TEXT("The sole support cannot be removed"),
        FStructureSupportSolver::CanRemove(Chain, Connections, Footprint, 1, After));
    TestEqual(TEXT("One unsupported group remains"), After.UnsupportedGroups.Num(), 1);
    TestEqual(TEXT("The stranded group keeps both blocks"), After.UnsupportedGroups[0].Num(), 2);

    TestTrue(TEXT("The free end can be removed"),
        FStructureSupportSolver::CanRemove(Chain, Connections, Footprint, 3, After));
    TestEqual(TEXT("Removing the free end leaves a supported pair"), After.SupportedBlocks.Num(), 2);

    // A middle removal splits the chain and strands the far block.
    TestFalse(TEXT("A middle removal that strands a branch is rejected"),
        FStructureSupportSolver::CanRemove(Chain, Connections, Footprint, 2, After));
    TestEqual(TEXT("The stranded branch is reported"), After.UnsupportedGroups.Num(), 1);
    TestEqual(TEXT("The stranded branch is the far block"), After.UnsupportedGroups[0][0], 3);

    // Damage detaches the unsupported branch instead of vetoing it.
    const TArray<int32> Removed = {1, 2};
    Support = FStructureSupportSolver::AfterDamage(Chain, Connections, Footprint, Removed);
    TestFalse(TEXT("Damage can leave the structure unsupported"), Support.bFullySupported);
    TestEqual(TEXT("The far block is a fragment"), Support.UnsupportedGroups.Num(), 1);
    TestEqual(TEXT("The fragment has one block"), Support.UnsupportedGroups[0].Num(), 1);
    TestEqual(TEXT("The fragment is block three"), Support.UnsupportedGroups[0][0], 3);

    // Terrain loss removes ground support without changing connectivity.
    FStructureFootprint NoGround = Footprint;
    NoGround.GroundedCells.Reset();
    Support = FStructureSupportSolver::Evaluate(Chain, Connections, NoGround);
    TestFalse(TEXT("Terrain loss makes the whole chain unsupported"), Support.bFullySupported);
    TestEqual(TEXT("The chain becomes one fragment"), Support.UnsupportedGroups.Num(), 1);
    TestEqual(TEXT("Support ratio is zero"), Support.SupportRatio, 0.0f, 1e-5f);

    const TArray<FStructureBlock> Empty;
    Support = FStructureSupportSolver::Evaluate(Empty, Connections, Footprint);
    TestFalse(TEXT("An empty structure is not supported"), Support.bFullySupported);
    TestTrue(TEXT("An empty structure has no blocks"), Support.SupportedBlocks.IsEmpty());

    // Two disconnected grounded groups both stay supported.
    const TArray<FStructureBlock> TwoGroups = {MakeBlock(1, 0), MakeBlock(2, 2)};
    FStructureFootprint TwoGrounds = Footprint;
    TwoGrounds.GroundedCells.Add(FIntPoint(2, 0));
    Support = FStructureSupportSolver::Evaluate(TwoGroups, {}, TwoGrounds);
    TestTrue(TEXT("Two grounded groups are both supported"), Support.bFullySupported);
    TestEqual(TEXT("Both groups are counted"), Support.SupportedBlocks.Num(), 2);
    return true;
}
#endif
