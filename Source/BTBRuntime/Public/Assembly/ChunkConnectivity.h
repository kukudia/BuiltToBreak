// Contracts connected regions inside local cells. Only real connector edges can cross cells.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Assembly
{
class BTBRUNTIME_API FChunkConnectivity
{
public:
    struct FCluster
    {
        TArray<int32> Members;
        // Store destination part, not its transient cluster ID. Neighbor splits need no relinking.
        TArray<int32> Exits;
        bool bSupported = false;
    };
    struct FCell
    {
        FIntVector Key;
        TArray<int32> Parts;
        TArray<FCluster> Clusters;
    };
    using FNeighbors = TFunctionRef<void(int32, TFunctionRef<void(int32)>)>;
    void Initialize(int32 Count, TFunctionRef<FVector(int32)> Center);
    void Dirty(int32 Part);
    void DirtyAll();
    void Update(TFunctionRef<bool(int32)> Alive, FNeighbors Neighbors, TFunctionRef<bool(int32)> Supported);
    // Empty seeds with bFull visits every region. Otherwise stop at a known support.
    void Collect(TConstArrayView<int32> Seeds, bool bFull, TArray<TArray<int32>>& Groups);
    const FCluster* Resolve(int32 Part) const;
    const TArray<FCell>& GetCells() const { return Cells; }
    int32 Rebuilt = 0;
    int32 Visited = 0;
    static constexpr double Width = 800.0;

private:
    TArray<FCell> Cells;
    TArray<int32> CellOf;
    TArray<int32> ClusterOf;
    TSet<int32> Pending;
};
}
