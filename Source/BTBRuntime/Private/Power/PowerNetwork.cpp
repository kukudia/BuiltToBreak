// Allocates wireless power per unit: relays form separate grids, each grid supplies the covered loads.
#include "Power/PowerNetwork.h"

namespace BTB::Power
{
namespace
{
float RequestedPower(const FPowerNode& Node)
{
    return Node.bWorkRequested ? FMath::Max(0.0f, FMath::Max(Node.MinWorkingPower, Node.StandardWorkingPower)) : 0.0f;
}

// The source network uses an axis-aligned box, not a sphere.
bool IsWithinBoxRange(const FVector& First, const FVector& Second, float Range)
{
    const double Limit = FMath::Max(0.0f, Range);
    return FMath::Abs(First.X - Second.X) <= Limit && FMath::Abs(First.Y - Second.Y) <= Limit &&
        FMath::Abs(First.Z - Second.Z) <= Limit;
}

void CommitLoadState(const FPowerNode& Node, FPowerNodeState& State)
{
    if (Node.Role != EPowerRole::Load)
    {
        return;
    }
    if (!Node.bEnabled)
    {
        // A disabled load keeps no allocation and reports no shortage.
        State = FPowerNodeState();
        return;
    }
    State.bWorking = Node.bWorkRequested && State.CurrentPower > 0.0f &&
        State.CurrentPower >= FMath::Max(0.0f, Node.MinWorkingPower);
    if (!Node.bWorkRequested || Node.StandardWorkingPower <= 0.0f)
    {
        State.SupplyEfficiency = 1.0f;
        return;
    }
    State.SupplyEfficiency = State.bWorking
        ? FMath::Clamp(State.CurrentPower / Node.StandardWorkingPower, 0.0f, 1.0f)
        : 0.0f;
}
}

void FPowerNetwork::Rebuild(TConstArrayView<FPowerNode> Nodes)
{
    States.SetNum(Nodes.Num());
    for (FPowerNodeState& State : States)
    {
        State = FPowerNodeState();
    }
    LoadCollected.Init(false, Nodes.Num());

    RelayIndices.Reset();
    GeneratorIndices.Reset();
    for (int32 NodeIndex = 0; NodeIndex < Nodes.Num(); ++NodeIndex)
    {
        const FPowerNode& Node = Nodes[NodeIndex];
        if (!Node.bEnabled)
        {
            continue;
        }
        if (Node.Role == EPowerRole::Relay)
        {
            RelayIndices.Add(NodeIndex);
        }
        else if (Node.Role == EPowerRole::Generator)
        {
            GeneratorIndices.Add(NodeIndex);
        }
    }

    const int32 RelayCount = RelayIndices.Num();
    RelayNeighbors.SetNum(RelayCount);
    RelayGenerators.SetNum(RelayCount);
    for (int32 RelayEntry = 0; RelayEntry < RelayCount; ++RelayEntry)
    {
        RelayNeighbors[RelayEntry].Reset();
        RelayGenerators[RelayEntry].Reset();
    }
    GeneratorRelays.SetNum(GeneratorIndices.Num());
    for (TArray<int32>& Relays : GeneratorRelays)
    {
        Relays.Reset();
    }

    // A generator joins a grid through any relay whose connection range covers it.
    for (int32 RelayEntry = 0; RelayEntry < RelayCount; ++RelayEntry)
    {
        const FPowerNode& Relay = Nodes[RelayIndices[RelayEntry]];
        for (int32 GeneratorEntry = 0; GeneratorEntry < GeneratorIndices.Num(); ++GeneratorEntry)
        {
            if (IsWithinBoxRange(Relay.LocalPositionCm, Nodes[GeneratorIndices[GeneratorEntry]].LocalPositionCm,
                Relay.ConnectionRangeCm))
            {
                RelayGenerators[RelayEntry].Add(GeneratorEntry);
                GeneratorRelays[GeneratorEntry].Add(RelayEntry);
            }
        }
    }

    // Relay pairs join in both directions only when the smaller connection range covers both.
    for (int32 First = 0; First < RelayCount; ++First)
    {
        for (int32 Second = First + 1; Second < RelayCount; ++Second)
        {
            const float Range = FMath::Min(Nodes[RelayIndices[First]].ConnectionRangeCm,
                Nodes[RelayIndices[Second]].ConnectionRangeCm);
            if (IsWithinBoxRange(Nodes[RelayIndices[First]].LocalPositionCm, Nodes[RelayIndices[Second]].LocalPositionCm,
                Range))
            {
                RelayNeighbors[First].Add(Second);
                RelayNeighbors[Second].Add(First);
            }
        }
    }

    RelayVisited.Init(false, RelayCount);
    GeneratorVisited.Init(false, GeneratorIndices.Num());
    for (int32 RootEntry = 0; RootEntry < RelayCount; ++RootEntry)
    {
        if (RelayVisited[RootEntry])
        {
            continue;
        }
        ComponentRelays.Reset();
        ComponentGenerators.Reset();
        Queue.Reset();
        RelayVisited[RootEntry] = true;
        Queue.Add(RootEntry);
        for (int32 Head = 0; Head < Queue.Num(); ++Head)
        {
            const int32 RelayEntry = Queue[Head];
            ComponentRelays.Add(RelayEntry);
            // One generator covering two relays merges them into the same grid without double counting output.
            for (const int32 GeneratorEntry : RelayGenerators[RelayEntry])
            {
                if (GeneratorVisited[GeneratorEntry])
                {
                    continue;
                }
                GeneratorVisited[GeneratorEntry] = true;
                ComponentGenerators.Add(GeneratorIndices[GeneratorEntry]);
                for (const int32 LinkedRelay : GeneratorRelays[GeneratorEntry])
                {
                    if (!RelayVisited[LinkedRelay])
                    {
                        RelayVisited[LinkedRelay] = true;
                        Queue.Add(LinkedRelay);
                    }
                }
            }
            for (const int32 Neighbor : RelayNeighbors[RelayEntry])
            {
                if (!RelayVisited[Neighbor])
                {
                    RelayVisited[Neighbor] = true;
                    Queue.Add(Neighbor);
                }
            }
        }
        SupplyComponent(Nodes);
    }

    for (int32 NodeIndex = 0; NodeIndex < Nodes.Num(); ++NodeIndex)
    {
        CommitLoadState(Nodes[NodeIndex], States[NodeIndex]);
    }
}

void FPowerNetwork::GatherLinks(TConstArrayView<FPowerNode> Nodes, TArray<FIntPoint>& OutLinks) const
{
    OutLinks.Reset();
    if (Nodes.Num() != States.Num())
    {
        return;
    }
    for (int32 RelayEntry = 0; RelayEntry < RelayIndices.Num(); ++RelayEntry)
    {
        const int32 RelayIndex = RelayIndices[RelayEntry];
        const FPowerNode& Relay = Nodes[RelayIndex];
        for (const int32 Neighbor : RelayNeighbors[RelayEntry])
        {
            if (Neighbor > RelayEntry)
            {
                OutLinks.Emplace(RelayIndex, RelayIndices[Neighbor]);
            }
        }
        for (const int32 Generator : RelayGenerators[RelayEntry])
        {
            OutLinks.Emplace(RelayIndex, GeneratorIndices[Generator]);
        }
        if (States[RelayIndex].AvailableNetworkPower > 0.0f)
        {
            for (int32 Index = 0; Index < Nodes.Num(); ++Index)
            {
                const FPowerNode& Load = Nodes[Index];
                if (Load.bEnabled && Load.Role == EPowerRole::Load && (Load.bWorkRequested || Load.bTrackAvailability) &&
                    IsWithinBoxRange(Load.LocalPositionCm, Relay.LocalPositionCm, Relay.PowerRangeCm))
                {
                    OutLinks.Emplace(RelayIndex, Index);
                }
            }
        }
    }
}

void FPowerNetwork::Clear()
{
    for (FPowerNodeState& State : States)
    {
        State = FPowerNodeState();
    }
    RelayIndices.Reset();
    GeneratorIndices.Reset();
    RelayNeighbors.Reset();
    RelayGenerators.Reset();
    GeneratorRelays.Reset();
    RelayVisited.Reset();
    GeneratorVisited.Reset();
    LoadCollected.Reset();
    Queue.Reset();
    ComponentRelays.Reset();
    ComponentGenerators.Reset();
    ComponentLoads.Reset();
}

void FPowerNetwork::SupplyComponent(TConstArrayView<FPowerNode> Nodes)
{
    float TotalOutput = 0.0f;
    for (const int32 GeneratorIndex : ComponentGenerators)
    {
        TotalOutput += FMath::Max(0.0f, Nodes[GeneratorIndex].OutputPower);
    }
    for (const int32 RelayEntry : ComponentRelays)
    {
        States[RelayIndices[RelayEntry]].AvailableNetworkPower = TotalOutput;
    }
    if (TotalOutput <= 0.0f)
    {
        return;
    }

    // Collect every load covered by at least one relay of this grid. Overlapping relays count once.
    ComponentLoads.Reset();
    for (const int32 RelayEntry : ComponentRelays)
    {
        const FPowerNode& Relay = Nodes[RelayIndices[RelayEntry]];
        for (int32 NodeIndex = 0; NodeIndex < Nodes.Num(); ++NodeIndex)
        {
            const FPowerNode& Load = Nodes[NodeIndex];
            if (!Load.bEnabled || Load.Role != EPowerRole::Load || LoadCollected[NodeIndex] ||
                (!Load.bWorkRequested && !Load.bTrackAvailability))
            {
                continue;
            }
            if (IsWithinBoxRange(Load.LocalPositionCm, Relay.LocalPositionCm, Relay.PowerRangeCm))
            {
                LoadCollected[NodeIndex] = true;
                ComponentLoads.Add(NodeIndex);
            }
        }
    }
    if (ComponentLoads.IsEmpty())
    {
        return;
    }
    // Ascending node order keeps proportional rounding identical between rebuilds.
    ComponentLoads.Sort();

    float RemainingDemand = 0.0f;
    for (const int32 LoadIndex : ComponentLoads)
    {
        States[LoadIndex].PotentialPower += TotalOutput;
        RemainingDemand += FMath::Max(0.0f, RequestedPower(Nodes[LoadIndex]) - States[LoadIndex].CurrentPower);
    }
    if (RemainingDemand > 0.0f)
    {
        const float SupplyRatio = FMath::Min(1.0f, TotalOutput / RemainingDemand);
        for (const int32 LoadIndex : ComponentLoads)
        {
            const float Demand = FMath::Max(0.0f, RequestedPower(Nodes[LoadIndex]) - States[LoadIndex].CurrentPower);
            States[LoadIndex].CurrentPower = FMath::Min(RequestedPower(Nodes[LoadIndex]),
                States[LoadIndex].CurrentPower + FMath::Max(0.0f, Demand * SupplyRatio));
        }
    }
    // Clear marks per grid so an overlapping grid can cover the same load.
    for (const int32 LoadIndex : ComponentLoads)
    {
        LoadCollected[LoadIndex] = false;
    }
}

const FPowerNodeState& FPowerNetwork::GetState(int32 NodeIndex) const
{
    static const FPowerNodeState Empty;
    return States.IsValidIndex(NodeIndex) ? States[NodeIndex] : Empty;
}

bool FPowerNetwork::BuildNodes(const Design::FDesignDocument& Design, const Design::FDesignCatalog& Catalog,
    TArray<FPowerNode>& OutNodes, FString& OutError)
{
    TArray<FPowerNode> Candidate;
    for (int32 PartIndex = 0; PartIndex < Design.Parts.Num(); ++PartIndex)
    {
        const Design::FDesignPart& Part = Design.Parts[PartIndex];
        const Design::FDesignPartDefinition* Definition = Catalog.FindByPredicate(
            [&Part](const Design::FDesignPartDefinition& Entry)
            {
                return Entry.Id.Equals(Part.TypeId, ESearchCase::CaseSensitive);
            });
        if (!Definition)
        {
            OutError = FString::Printf(TEXT("Unknown part in power assembly %s (type %s)"), *Part.Id, *Part.TypeId);
            return false;
        }
        if (!Definition->Power.IsSet())
        {
            continue;
        }
        const FPowerPartDefinition& Power = Definition->Power.GetValue();
        if (Power.Role == EPowerRole::None)
        {
            OutError = FString::Printf(TEXT("Missing power role for catalog part %s"), *Definition->Id);
            return false;
        }
        // Grid scale only stores dimensions; power offsets keep the prefab's physical size. The unit's world pose is
        // deliberately absent so a hull rotation cannot move coverage.
        FPowerNode Node;
        Node.PartIndex = PartIndex;
        Node.Role = Power.Role;
        Node.LocalPositionCm = Part.LocalTransform.TransformPositionNoScale(Power.OffsetCm);
        Node.OutputPower = Power.OutputPower;
        Node.PowerRangeCm = Power.PowerRangeCm;
        Node.ConnectionRangeCm = Power.ConnectionRangeCm;
        Node.MinWorkingPower = Power.MinWorkingPower;
        Node.StandardWorkingPower = Power.StandardWorkingPower;
        Node.bEnabled = true;
        Candidate.Add(Node);
    }
    OutNodes = MoveTemp(Candidate);
    OutError.Reset();
    return true;
}
}
