#include "Build/StructureSupport.h"

namespace BTB::Build
{
namespace
{
void BuildAdjacency(TConstArrayView<FStructureBlock> Blocks, TConstArrayView<FIntPoint> Connections,
    TMap<int32, TArray<int32>>& OutAdjacency)
{
    OutAdjacency.Reset();
    for (const FStructureBlock& Block : Blocks)
    {
        OutAdjacency.FindOrAdd(Block.Id);
    }
    for (const FIntPoint& Connection : Connections)
    {
        if (Connection.X == Connection.Y || !OutAdjacency.Contains(Connection.X) || !OutAdjacency.Contains(Connection.Y))
        {
            continue;
        }
        OutAdjacency.FindOrAdd(Connection.X).AddUnique(Connection.Y);
        OutAdjacency.FindOrAdd(Connection.Y).AddUnique(Connection.X);
    }
    // Sorted adjacency keeps every traversal deterministic regardless of insertion order.
    for (TPair<int32, TArray<int32>>& Pair : OutAdjacency)
    {
        Pair.Value.Sort();
    }
}
}

int32 FStructureFootprint::GetCellCount() const
{
    const int32 Width = MaxCell.X - MinCell.X + 1;
    const int32 Height = MaxCell.Y - MinCell.Y + 1;
    return FMath::Max(0, Width) * FMath::Max(0, Height);
}

bool FStructureSupportSolver::HasGroundSupport(const FStructureBlock& Block, const FStructureFootprint& Footprint)
{
    if (!Block.bHasGroundConnector)
    {
        return false;
    }
    // The bottom anchor sits at the block center in X/Z; size does not shift the sample.
    const FIntPoint Anchor(Block.Cell.X, Block.Cell.Y);
    return Anchor.X >= Footprint.MinCell.X && Anchor.X <= Footprint.MaxCell.X &&
        Anchor.Y >= Footprint.MinCell.Y && Anchor.Y <= Footprint.MaxCell.Y &&
        Footprint.GroundedCells.Contains(Anchor);
}

FStructureSupport FStructureSupportSolver::Evaluate(TConstArrayView<FStructureBlock> Blocks,
    TConstArrayView<FIntPoint> Connections, const FStructureFootprint& Footprint)
{
    FStructureSupport Result;
    Result.bFullySupported = !Blocks.IsEmpty();

    TMap<int32, FStructureBlock> ById;
    for (const FStructureBlock& Block : Blocks)
    {
        if (Block.Id != INDEX_NONE)
        {
            ById.Add(Block.Id, Block);
        }
    }

    TMap<int32, TArray<int32>> Adjacency;
    BuildAdjacency(Blocks, Connections, Adjacency);

    TSet<int32> Visited;
    TArray<int32> Stack;
    for (const FStructureBlock& Seed : Blocks)
    {
        if (Visited.Contains(Seed.Id))
        {
            continue;
        }

        TArray<int32> Group;
        Stack.Reset();
        Stack.Add(Seed.Id);
        Visited.Add(Seed.Id);
        bool bGroupSupported = false;
        while (!Stack.IsEmpty())
        {
            const int32 Id = Stack.Pop(EAllowShrinking::No);
            Group.Add(Id);
            if (const FStructureBlock* Block = ById.Find(Id))
            {
                bGroupSupported |= HasGroundSupport(*Block, Footprint);
            }
            if (const TArray<int32>* Neighbors = Adjacency.Find(Id))
            {
                for (const int32 Neighbor : *Neighbors)
                {
                    if (!Visited.Contains(Neighbor))
                    {
                        Visited.Add(Neighbor);
                        Stack.Add(Neighbor);
                    }
                }
            }
        }

        Group.Sort();
        if (bGroupSupported)
        {
            Result.SupportedBlocks.Append(Group);
        }
        else
        {
            Result.UnsupportedGroups.Add(MoveTemp(Group));
            Result.bFullySupported = false;
        }
    }

    Result.SupportedBlocks.Sort();
    Result.UnsupportedGroups.Sort([](const TArray<int32>& A, const TArray<int32>& B)
    {
        return A.Num() > 0 && B.Num() > 0 ? A[0] < B[0] : A.Num() < B.Num();
    });
    const int32 CellCount = Footprint.GetCellCount();
    Result.SupportRatio = CellCount > 0
        ? static_cast<float>(Footprint.GroundedCells.Num()) / static_cast<float>(CellCount)
        : 0.0f;
    return Result;
}

bool FStructureSupportSolver::CanRemove(TConstArrayView<FStructureBlock> Blocks,
    TConstArrayView<FIntPoint> Connections, const FStructureFootprint& Footprint, int32 RemoveBlockId,
    FStructureSupport& OutAfter)
{
    const int32 Index = Blocks.IndexOfByPredicate([RemoveBlockId](const FStructureBlock& Block)
    {
        return Block.Id == RemoveBlockId;
    });
    if (Index == INDEX_NONE)
    {
        OutAfter = FStructureSupport();
        return false;
    }

    TArray<FStructureBlock> Remaining(Blocks);
    Remaining.RemoveAt(Index);
    OutAfter = Evaluate(Remaining, Connections, Footprint);
    return OutAfter.bFullySupported;
}

FStructureSupport FStructureSupportSolver::AfterDamage(TConstArrayView<FStructureBlock> Blocks,
    TConstArrayView<FIntPoint> Connections, const FStructureFootprint& Footprint,
    TConstArrayView<int32> RemovedBlockIds)
{
    TSet<int32> Removed;
    for (const int32 Id : RemovedBlockIds)
    {
        Removed.Add(Id);
    }
    TArray<FStructureBlock> Remaining;
    Remaining.Reserve(Blocks.Num());
    for (const FStructureBlock& Block : Blocks)
    {
        if (!Removed.Contains(Block.Id))
        {
            Remaining.Add(Block);
        }
    }
    return Evaluate(Remaining, Connections, Footprint);
}
}
