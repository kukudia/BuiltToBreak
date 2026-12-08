// Ports M10/M11: 8^3 cluster partitioning with greedy coplanar merging and a budgeted dirty-cluster queue.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Render
{
struct BTBRUNTIME_API FClusterCell
{
    FIntVector Cell = FIntVector::ZeroValue;
    uint16 MaterialId = 0;
};

struct BTBRUNTIME_API FClusterMeshStats
{
    FIntVector Cluster = FIntVector::ZeroValue;
    FBox BoundsCm = FBox(ForceInit);
    int32 Cells = 0;
    int32 ExposedFaces = 0;
    int32 Quads = 0;
    int32 Triangles = 0;
};

struct BTBRUNTIME_API FClusterBuildResult
{
    TArray<FClusterMeshStats> Clusters;
    int32 CellCount = 0;
    int32 ExposedFaces = 0;
    int32 Quads = 0;
    int32 Triangles = 0;
    // Fraction of the naive twelve triangles per cell that merging removed.
    float TriangleReduction = 0.0f;

    bool IsEmpty() const { return CellCount == 0; }
};

class BTBRUNTIME_API FClusterBuilder
{
public:
    // Solid cells are merged only when they share a material; a material change keeps the face.
    static FClusterBuildResult Build(TConstArrayView<FClusterCell> Cells, int32 ClusterSize = 8,
        float CellSizeCm = 100.0f);
};

// Dirty cluster keys are deduplicated and drained in FIFO order with a per-frame budget.
class BTBRUNTIME_API FClusterDirtyQueue
{
public:
    void Mark(const FIntVector& Cluster);
    int32 NumPending() const { return Pending.Num(); }
    bool PopBatch(int32 Budget, TArray<FIntVector>& Out);
    void Reset();

private:
    TArray<FIntVector> Pending;
    TSet<FIntVector> PendingSet;
};
}
