// Exposes per-unit wireless power: relay topology, load coverage and proportional supply.
#pragma once

#include "CoreMinimal.h"
#include "Design/DesignStore.h"

namespace BTB::Power
{
class BTBRUNTIME_API FPowerNetwork
{
public:
    // Rebuilds the whole allocation from the current nodes. Call it when the assembly or a request changes,
    // not every frame. Nodes carry unit-local positions and the network never sees a world pose, so rotating or
    // moving the hull cannot change coverage. Pairwise box tests cost O(R^2 + R*(G + L)) for R relays, G generators
    // and L loads.
    void Rebuild(TConstArrayView<FPowerNode> Nodes);

    // Drops the topology and clears every state, matching the last relay leaving the unit.
    void Clear();

    // States follow the node order of the last Rebuild.
    TConstArrayView<FPowerNodeState> GetStates() const { return States; }
    const FPowerNodeState& GetState(int32 NodeIndex) const;
    // Debug view of live relay/generator edges and the coverage edges of active loads.
    void GatherLinks(TConstArrayView<FPowerNode> Nodes, TArray<FIntPoint>& OutLinks) const;

    // Resolves catalog power metadata for a design. Positions are unit-local; work requests start false.
    // Publishes only after every part resolves.
    static bool BuildNodes(const Design::FDesignDocument& Design, const Design::FDesignCatalog& Catalog,
        TArray<FPowerNode>& OutNodes, FString& OutError);

private:
    // Supplies the component found by the last breadth-first pass; Node indices are node order.
    void SupplyComponent(TConstArrayView<FPowerNode> Nodes);

    TArray<FPowerNodeState> States;
    TArray<int32> RelayIndices;
    TArray<int32> GeneratorIndices;
    // Adjacency rows are reused between rebuilds; entries of RelayIndices/GeneratorIndices, not node indices.
    TArray<TArray<int32>> RelayNeighbors;
    TArray<TArray<int32>> RelayGenerators;
    TArray<TArray<int32>> GeneratorRelays;
    TArray<uint8> RelayVisited;
    TArray<uint8> GeneratorVisited;
    TArray<uint8> LoadCollected;
    TArray<int32> Queue;
    TArray<int32> ComponentRelays;
    TArray<int32> ComponentGenerators;
    TArray<int32> ComponentLoads;
};
}
