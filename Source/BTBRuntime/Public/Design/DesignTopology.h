// Exposes a design's static adjacency and connected components to assembly consumers.
#pragma once

#include "Design/DesignStore.h"

namespace BTB::Design
{
// One matched connector pair in design space. Several contacts can support a single edge.
struct FBlockContact
{
    int32 PartA;
    int32 PartB;
    FVector PositionCm;
};

class BTBRUNTIME_API FBlockGraph
{
public:
    // Compact indices follow the source design's part order. Rebuild after geometry or membership changes.
    static bool Build(const FDesignDocument& Design, const FDesignCatalog& Catalog, FBlockGraph& OutGraph,
        FString& OutError, TArray<FBlockContact>* OutContacts = nullptr);

    // Removes both directions of every edge touching a marked part; indices stay stable.
    void DisconnectParts(const TBitArray<>& DisconnectedParts);
    TConstArrayView<int32> GetNeighbors(int32 PartIndex) const;
    int32 GetEdgeCount() const { return NeighborIndices.Num() / 2; }
    int32 GetPartCount() const { return FMath::Max(0, Offsets.Num() - 1); }
    TArray<TArray<int32>> FindComponents() const;

private:
    TArray<int32> Offsets;
    TArray<int32> NeighborIndices;
};
}
