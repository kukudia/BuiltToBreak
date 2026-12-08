#include "Render/ClusterBuilder.h"

namespace BTB::Render
{
namespace
{
FIntVector FloorDiv(const FIntVector& Value, int32 Divisor)
{
    return FIntVector(
        Value.X >= 0 ? Value.X / Divisor : -(((-Value.X) + Divisor - 1) / Divisor),
        Value.Y >= 0 ? Value.Y / Divisor : -(((-Value.Y) + Divisor - 1) / Divisor),
        Value.Z >= 0 ? Value.Z / Divisor : -(((-Value.Z) + Divisor - 1) / Divisor));
}

// One plane of exposed faces keyed by the two in-plane coordinates.
using FFaceMask = TMap<FIntPoint, uint16>;

void AddFace(FFaceMask& Mask, int32 Axis, int32 U, int32 V, uint16 Material)
{
    Mask.Add(FIntPoint(U, V), Material);
}

int32 GreedyMergePlane(const FFaceMask& Mask)
{
    if (Mask.IsEmpty())
    {
        return 0;
    }

    TArray<FIntPoint> Keys;
    Mask.GetKeys(Keys);
    Keys.Sort([](const FIntPoint& A, const FIntPoint& B)
    {
        return A.Y != B.Y ? A.Y < B.Y : A.X < B.X;
    });

    TSet<FIntPoint> Used;
    int32 Quads = 0;
    for (const FIntPoint& Key : Keys)
    {
        if (Used.Contains(Key))
        {
            continue;
        }

        const uint16 Material = Mask.FindChecked(Key);
        int32 Width = 1;
        while (true)
        {
            const FIntPoint Next(Key.X + Width, Key.Y);
            const uint16* NextMaterial = Mask.Find(Next);
            if (!NextMaterial || *NextMaterial != Material || Used.Contains(Next))
            {
                break;
            }
            ++Width;
        }

        int32 Height = 1;
        bool bCanExtend = true;
        while (bCanExtend)
        {
            for (int32 Offset = 0; Offset < Width; ++Offset)
            {
                const FIntPoint Next(Key.X + Offset, Key.Y + Height);
                const uint16* NextMaterial = Mask.Find(Next);
                if (!NextMaterial || *NextMaterial != Material || Used.Contains(Next))
                {
                    bCanExtend = false;
                    break;
                }
            }
            if (bCanExtend)
            {
                ++Height;
            }
        }

        for (int32 Y = 0; Y < Height; ++Y)
        {
            for (int32 X = 0; X < Width; ++X)
            {
                Used.Add(FIntPoint(Key.X + X, Key.Y + Y));
            }
        }
        ++Quads;
    }
    return Quads;
}
}

FClusterBuildResult FClusterBuilder::Build(TConstArrayView<FClusterCell> Cells, int32 ClusterSize,
    float CellSizeCm)
{
    FClusterBuildResult Result;
    if (Cells.IsEmpty() || ClusterSize <= 0 || CellSizeCm <= 0.0f)
    {
        return Result;
    }

    TMap<FIntVector, uint16> Occupancy;
    for (const FClusterCell& Cell : Cells)
    {
        Occupancy.Add(Cell.Cell, Cell.MaterialId);
    }
    Result.CellCount = Occupancy.Num();

    TMap<FIntVector, TArray<FIntVector>> Clusters;
    for (const TPair<FIntVector, uint16>& Entry : Occupancy)
    {
        Clusters.FindOrAdd(FloorDiv(Entry.Key, ClusterSize)).Add(Entry.Key);
    }

    TArray<FIntVector> ClusterKeys;
    Clusters.GetKeys(ClusterKeys);
    ClusterKeys.Sort([](const FIntVector& A, const FIntVector& B)
    {
        if (A.Z != B.Z) return A.Z < B.Z;
        if (A.Y != B.Y) return A.Y < B.Y;
        return A.X < B.X;
    });

    // Face directions: axis 0..2 and sign -1/+1.
    static const int32 AxisOrder[6][3] = {
        {0, -1, 0}, {0, 1, 0}, {1, -1, 0}, {1, 1, 0}, {2, -1, 0}, {2, 1, 0}
    };

    for (const FIntVector& ClusterKey : ClusterKeys)
    {
        const TArray<FIntVector>& ClusterCells = Clusters.FindChecked(ClusterKey);
        FClusterMeshStats Stats;
        Stats.Cluster = ClusterKey;
        Stats.Cells = ClusterCells.Num();
        FBox Bounds(ForceInit);
        for (const FIntVector& Cell : ClusterCells)
        {
            const FVector Center = FVector(Cell) * CellSizeCm + FVector(CellSizeCm * 0.5f);
            Bounds += Center - FVector(CellSizeCm * 0.5f);
            Bounds += Center + FVector(CellSizeCm * 0.5f);
        }
        Stats.BoundsCm = Bounds;

        for (const auto& Direction : AxisOrder)
        {
            const int32 Axis = Direction[0];
            const int32 Sign = Direction[1];
            const int32 UAxis = (Axis + 1) % 3;
            const int32 VAxis = (Axis + 2) % 3;
            const FIntVector Step = FIntVector(Axis == 0 ? Sign : 0, Axis == 1 ? Sign : 0, Axis == 2 ? Sign : 0);

            TMap<int32, FFaceMask> Planes;
            for (const FIntVector& Cell : ClusterCells)
            {
                const uint16 Material = Occupancy.FindChecked(Cell);
                const FIntVector Neighbor = Cell + Step;
                const uint16* NeighborMaterial = Occupancy.Find(Neighbor);
                // Clusters are drawn independently, so a same-material neighbor in another cluster
                // still needs this face; only an intra-cluster neighbor hides it.
                const bool bSameCluster = NeighborMaterial && FloorDiv(Neighbor, ClusterSize) == ClusterKey;
                const bool bExposed = !NeighborMaterial || *NeighborMaterial != Material || !bSameCluster;
                if (!bExposed)
                {
                    continue;
                }
                ++Stats.ExposedFaces;

                const FIntVector Local = Cell - ClusterKey * ClusterSize;
                const int32 Slice = Local[Axis];
                FFaceMask& Plane = Planes.FindOrAdd(Slice);
                AddFace(Plane, Axis, Local[UAxis], Local[VAxis], Material);
            }

            TArray<int32> Slices;
            Planes.GetKeys(Slices);
            Slices.Sort();
            for (const int32 Slice : Slices)
            {
                Stats.Quads += GreedyMergePlane(Planes.FindChecked(Slice));
            }
        }

        Stats.Triangles = Stats.Quads * 2;
        Result.Triangles += Stats.Triangles;
        Result.Quads += Stats.Quads;
        Result.ExposedFaces += Stats.ExposedFaces;
        Result.Clusters.Add(MoveTemp(Stats));
    }

    if (Result.CellCount > 0)
    {
        const int32 NaiveTriangles = Result.CellCount * 12;
        Result.TriangleReduction = NaiveTriangles > 0
            ? 1.0f - static_cast<float>(Result.Triangles) / static_cast<float>(NaiveTriangles)
            : 0.0f;
    }
    return Result;
}

void FClusterDirtyQueue::Mark(const FIntVector& Cluster)
{
    if (PendingSet.Contains(Cluster))
    {
        return;
    }
    PendingSet.Add(Cluster);
    Pending.Add(Cluster);
}

bool FClusterDirtyQueue::PopBatch(int32 Budget, TArray<FIntVector>& Out)
{
    Out.Reset();
    if (Budget <= 0 || Pending.IsEmpty())
    {
        return false;
    }
    const int32 Count = FMath::Min(Budget, Pending.Num());
    Out.Append(Pending.GetData(), Count);
    for (int32 Index = 0; Index < Count; ++Index)
    {
        PendingSet.Remove(Pending[Index]);
    }
    Pending.RemoveAt(0, Count, EAllowShrinking::No);
    return true;
}

void FClusterDirtyQueue::Reset()
{
    Pending.Reset();
    PendingSet.Reset();
}
}
