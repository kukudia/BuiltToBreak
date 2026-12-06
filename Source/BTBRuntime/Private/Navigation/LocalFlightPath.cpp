// Implements bounded local A* without relying on a ground NavMesh or writing physics state.
#include "Navigation/LocalFlightPath.h"

#include "Algo/Reverse.h"

namespace BTB::Nav
{
namespace
{
struct FNode
{
    FIntVector Parent = FIntVector::ZeroValue;
    double Cost = 0.0;
    bool bClosed = false;
};

struct FQueueEntry
{
    FIntVector Cell;
    double Cost;
    double Score;
    bool operator<(const FQueueEntry& Other) const { return Score < Other.Score; }
};

const FIntVector FlightGridNeighborOffsets[] = {
    {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}
};
}

bool FLocalFlightPath::IsLegClear(const FVector& From, const FVector& To, FClearSegment Clear)
{
    const FVector Bend(From.X, From.Y, To.Z);
    return (From.Equals(Bend, 1.0) || Clear(From, Bend)) &&
        (Bend.Equals(To, 1.0) || Clear(Bend, To));
}

bool FLocalFlightPath::Find(const FVector& Start, const FVector& Goal, double CruiseHeightCm,
    const FLocalFlightSettings& Settings, FClearSegment Clear, TArray<FVector>& OutPoints)
{
    OutPoints.Reset();
    const double Cell = FMath::Max(200.0, Settings.CellCm);
    const double Radius = FMath::Max(Cell * 2.0, Settings.RadiusCm);
    const double MinZ = FMath::Min(Start.Z, CruiseHeightCm - Settings.MaxDescentCm);
    const double MaxZ = FMath::Max(Start.Z, CruiseHeightCm + Settings.MaxClimbCm);
    const FVector LocalGoal = Start + (Goal - Start).GetClampedToMaxSize(Radius);
    const auto Position = [&Start, Cell](const FIntVector& Key)
    {
        return Start + FVector(Key.X, Key.Y, Key.Z) * Cell;
    };
    if (IsLegClear(Start, LocalGoal, Clear))
    {
        OutPoints.Add(LocalGoal);
        return true;
    }

    // Prefer a simple height change before searching sideways. Keep the raised/lowered altitude
    // across the obstacle; testing a descent at the far end separately avoids cutting the corner.
    for (int32 Sign : {1, -1})
    {
        for (double Z = Start.Z + Sign * Cell; Z >= MinZ && Z <= MaxZ; Z += Sign * Cell)
        {
            const FVector Across(LocalGoal.X, LocalGoal.Y, Z);
            if (IsLegClear(Start, Across, Clear) && IsLegClear(Across, LocalGoal, Clear))
            {
                OutPoints.Add(Across);
                OutPoints.Add(LocalGoal);
                return true;
            }
        }
    }

    TMap<FIntVector, FNode> Nodes;
    TArray<FQueueEntry> Open;
    const FIntVector Root = FIntVector::ZeroValue;
    Nodes.Add(Root);
    Open.HeapPush(FQueueEntry{Root, 0.0, FVector::Distance(Start, LocalGoal)});
    const int32 Budget = FMath::Clamp(Settings.NodeBudget, 1, 4096);
    for (int32 Expanded = 0; !Open.IsEmpty() && Expanded < Budget;)
    {
        FQueueEntry Entry;
        Open.HeapPop(Entry, EAllowShrinking::No);
        FNode& Node = Nodes.FindChecked(Entry.Cell);
        if (Node.bClosed || Node.Cost != Entry.Cost)
        {
            continue;
        }
        Node.bClosed = true;
        ++Expanded;
        const FVector Here = Position(Entry.Cell);
        if (IsLegClear(Here, LocalGoal, Clear))
        {
            OutPoints.Add(LocalGoal);
            for (FIntVector Key = Entry.Cell; Key != Root; Key = Nodes.FindChecked(Key).Parent)
            {
                OutPoints.Add(Position(Key));
            }
            Algo::Reverse(OutPoints);
            return true;
        }

        for (const FIntVector& Step : FlightGridNeighborOffsets)
        {
            const FIntVector Key = Entry.Cell + Step;
            const FVector Next = Position(Key);
            const double Cost = Entry.Cost + Cell * (Step.Z > 0 ? 1.0 : Step.Z < 0 ? 1.05 : 1.15);
            const FNode* Previous = Nodes.Find(Key);
            if (Next.Z < MinZ || Next.Z > MaxZ || FVector::DistSquared(Start, Next) > FMath::Square(Radius) ||
                (Previous && (Previous->bClosed || Previous->Cost <= Cost)) || !Clear(Here, Next))
            {
                continue;
            }

            // Duplicate heap entries avoid an auxiliary index; only the newest cost can expand a cell.
            Nodes.Add(Key, {Entry.Cell, Cost, false});
            Open.HeapPush(FQueueEntry{Key, Cost, Cost + FVector::Distance(Next, LocalGoal)});
        }
    }
    return false;
}
}
