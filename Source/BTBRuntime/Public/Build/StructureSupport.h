// Ports the building foundation rule from Unity's BlueprintStructureRuntime: every connected block
// group needs at least one ground connector, and a removal that strands a group is rejected.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Build
{
// One building module on the 1 m structure grid. GroundConnector is the center of its bottom anchor.
struct BTBRUNTIME_API FStructureBlock
{
    int32 Id = INDEX_NONE;
    FIntVector Cell = FIntVector::ZeroValue;
    FIntVector SizeCells = FIntVector(1, 1, 1);
    bool bHasGroundConnector = true;
};

// Authored footprint plus the terrain cells that currently provide ground support.
struct BTBRUNTIME_API FStructureFootprint
{
    FIntPoint MinCell = FIntPoint::ZeroValue;
    FIntPoint MaxCell = FIntPoint::ZeroValue;
    TSet<FIntPoint> GroundedCells;
    int32 GetCellCount() const;
};

struct BTBRUNTIME_API FStructureSupport
{
    bool bFullySupported = false;
    float SupportRatio = 0.0f;
    TArray<int32> SupportedBlocks;
    // Connected blocks that no longer reach the ground, sorted by block id.
    TArray<TArray<int32>> UnsupportedGroups;
};

class BTBRUNTIME_API FStructureSupportSolver
{
public:
    // Connections are undirected block-id pairs. Unknown ids are ignored.
    static FStructureSupport Evaluate(TConstArrayView<FStructureBlock> Blocks,
        TConstArrayView<FIntPoint> Connections, const FStructureFootprint& Footprint);

    // A removal is legal only when every remaining group still reaches the ground.
    static bool CanRemove(TConstArrayView<FStructureBlock> Blocks, TConstArrayView<FIntPoint> Connections,
        const FStructureFootprint& Footprint, int32 RemoveBlockId, FStructureSupport& OutAfter);

    // Damage removes several blocks at once; the result names the groups that become fragments.
    static FStructureSupport AfterDamage(TConstArrayView<FStructureBlock> Blocks,
        TConstArrayView<FIntPoint> Connections, const FStructureFootprint& Footprint,
        TConstArrayView<int32> RemovedBlockIds);

    // True when the block's bottom anchor cell is inside the footprint and terrain-grounded.
    static bool HasGroundSupport(const FStructureBlock& Block, const FStructureFootprint& Footprint);
};
}
