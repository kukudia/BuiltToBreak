// Builds a static design graph from authored connectors and pinned prefab box geometry.
#include "Design/DesignTopology.h"
#include "Algo/BinarySearch.h"

namespace BTB::Design
{
namespace
{
constexpr double ProbeOffsetCm = 5;
constexpr double ProbeRadiusCm = 8;
constexpr double MatchRadiusCm = 25;
constexpr double OppositeDotThreshold = 0.75;

struct FPlacedConnections
{
    FVector BoxCenter = FVector::ZeroVector;
    FVector HalfSize = FVector::ZeroVector;
    FQuat BoxRotation = FQuat::Identity;
    FBox ProbeBounds = FBox(ForceInit);
    FBox BoxBounds = FBox(ForceInit);
    TArray<FDesignConnector> Points;
};

FPlacedConnections PlaceConnections(const FTransform& Pose, const FDesignPartDefinition& Definition)
{
    const FDesignConnectionDefinition& Connection = Definition.Connection.GetValue();
    FPlacedConnections Result;
    Result.BoxCenter = Pose.TransformPositionNoScale(Connection.ProbeCenterCm);
    Result.BoxRotation = Pose.GetRotation();
    // The exported BoxCollider size is the same proxy that assembly and damage use.
    Result.HalfSize = Definition.Collision.SizeCm * 0.5;
    const FBox LocalBox(-Result.HalfSize, Result.HalfSize);
    Result.BoxBounds = LocalBox.TransformBy(FTransform(Result.BoxRotation, Result.BoxCenter));
    for (const FDesignConnector& Point : Connection.Connectors)
    {
        // Pose scale stores grid dimensions. Connector positions already encode the prefab's physical size.
        const FDesignConnector Placed{Pose.TransformPositionNoScale(Point.PositionCm), Pose.TransformVectorNoScale(Point.Normal)};
        Result.Points.Add(Placed);
        Result.ProbeBounds += Placed.PositionCm + ProbeOffsetCm * Placed.Normal;
    }
    Result.ProbeBounds = Result.ProbeBounds.ExpandBy(ProbeRadiusCm);
    return Result;
}

const FDesignConnector* FindMatch(const FDesignConnector& Source, const FPlacedConnections& Target)
{
    const FVector Probe = Source.PositionCm + ProbeOffsetCm * Source.Normal;
    const FVector LocalProbe = Target.BoxRotation.UnrotateVector(Probe - Target.BoxCenter);
    const FVector Outside = (LocalProbe.GetAbs() - Target.HalfSize).ComponentMax(FVector::ZeroVector);
    if (Outside.SizeSquared() > FMath::Square(ProbeRadiusCm))
    {
        return nullptr;
    }
    // Unity accepts the first matching enabled point on each candidate, in prefab order.
    for (const FDesignConnector& Point : Target.Points)
    {
        const double DistanceSquared = FVector::DistSquared(Source.PositionCm, Point.PositionCm);
        if (DistanceSquared < FMath::Square(MatchRadiusCm) &&
            FVector::DotProduct(Source.Normal, Point.Normal) < -OppositeDotThreshold)
        {
            return &Point;
        }
    }
    return nullptr;
}
}

bool FBlockGraph::Build(const FDesignDocument& Design, const FDesignCatalog& Catalog, FBlockGraph& OutGraph,
    FString& OutError, TArray<FBlockContact>* OutContacts)
{
    TArray<FPlacedConnections> Placed;
    Placed.Reserve(Design.Parts.Num());
    for (const FDesignPart& Part : Design.Parts)
    {
        const auto* Definition = Catalog.FindByPredicate([&Part](const FDesignPartDefinition& Entry)
        {
            return Entry.Id.Equals(Part.TypeId, ESearchCase::CaseSensitive);
        });
        if (!Definition || !Definition->Connection.IsSet())
        {
            OutError = FString::Printf(TEXT("Missing connection geometry for instance %s (type %s)"), *Part.Id, *Part.TypeId);
            return false;
        }
        Placed.Add(PlaceConnections(Part.LocalTransform, *Definition));
    }

    // Sort by left edge. Prefix maxima retain wide or rotated targets even when
    // their left edge is far behind the probe. Touching bounds must stay inclusive.
    TArray<int32> ByLeft;
    for (int32 Index = 0; Index < Placed.Num(); ++Index)
    {
        ByLeft.Add(Index);
    }
    ByLeft.Sort([&Placed](int32 A, int32 B)
    {
        return Placed[A].BoxBounds.Min.X < Placed[B].BoxBounds.Min.X;
    });
    TArray<double> Rightmost;
    for (int32 Index : ByLeft)
    {
        const double Right = Placed[Index].BoxBounds.Max.X;
        Rightmost.Add(Rightmost.IsEmpty() ? Right : FMath::Max(Rightmost.Last(), Right));
    }
    TMap<FIntPoint, TArray<FVector, TInlineAllocator<2>>> Joints;
    TArray<TSet<int32>> Adjacency;
    Adjacency.SetNum(Placed.Num());
    TArray<FBlockContact> Contacts;
    TArray<int32> Candidates;
    for (int32 Source = 0; Source < Placed.Num(); ++Source)
    {
        if (Placed[Source].Points.IsEmpty())
        {
            continue;
        }
        Candidates.Reset();
        const FBox& Probe = Placed[Source].ProbeBounds;
        for (int32 Cursor = Algo::LowerBound(Rightmost, Probe.Min.X); Cursor < ByLeft.Num(); ++Cursor)
        {
            const int32 Target = ByLeft[Cursor];
            if (Placed[Target].BoxBounds.Min.X > Probe.Max.X)
            {
                break;
            }
            if (Source != Target && Probe.Intersect(Placed[Target].BoxBounds))
            {
                Candidates.Add(Target);
            }
        }
        Candidates.Sort();
        for (const FDesignConnector& Point : Placed[Source].Points)
        {
            int32 Best = INDEX_NONE;
            const FDesignConnector* BestMatch = nullptr;
            double BestDistance = TNumericLimits<double>::Max();
            for (const int32 Target : Candidates)
            {
                const FDesignConnector* Match = FindMatch(Point, Placed[Target]);
                if (!Match)
                {
                    continue;
                }
                const double Distance = FVector::DistSquared(Point.PositionCm, Match->PositionCm);
                if (Distance < BestDistance || (Best != INDEX_NONE && Distance == BestDistance &&
                    Design.Parts[Target].Id.Compare(Design.Parts[Best].Id, ESearchCase::CaseSensitive) < 0))
                {
                    Best = Target;
                    BestMatch = Match;
                    BestDistance = Distance;
                }
            }
            if (Best != INDEX_NONE)
            {
                // A directional hit suffices for static adjacency. Multiple points on one face share one graph edge.
                Adjacency[Source].Add(Best);
                Adjacency[Best].Add(Source);
                if (OutContacts)
                {
                    // Reverse matches share a midpoint. Keep at most one contact at each joint position.
                    const FBlockContact Contact{FMath::Min(Source, Best), FMath::Max(Source, Best),
                        (Point.PositionCm + BestMatch->PositionCm) * 0.5};
                    auto& Positions = Joints.FindOrAdd(FIntPoint(Contact.PartA, Contact.PartB));
                    if (Source < Best || !Positions.Contains(Contact.PositionCm))
                    {
                        Positions.Add(Contact.PositionCm);
                        Contacts.Add(Contact);
                    }
                }
            }
        }
    }

    FBlockGraph Candidate;
    Candidate.Offsets.Reserve(Adjacency.Num() + 1);
    for (const TSet<int32>& Row : Adjacency)
    {
        Candidate.Offsets.Add(Candidate.NeighborIndices.Num());
        TArray<int32> Sorted = Row.Array();
        Sorted.Sort();
        Candidate.NeighborIndices.Append(Sorted);
    }
    Candidate.Offsets.Add(Candidate.NeighborIndices.Num());
    OutGraph = MoveTemp(Candidate);
    if (OutContacts)
    {
        *OutContacts = MoveTemp(Contacts);
    }
    OutError.Reset();
    return true;
}

void FBlockGraph::DisconnectParts(const TBitArray<>& DisconnectedParts)
{
    check(DisconnectedParts.Num() == GetPartCount());
    FBlockGraph Updated;
    Updated.Offsets.Reserve(Offsets.Num());
    Updated.NeighborIndices.Reserve(NeighborIndices.Num());
    for (int32 Part = 0; Part < GetPartCount(); ++Part)
    {
        Updated.Offsets.Add(Updated.NeighborIndices.Num());
        if (!DisconnectedParts[Part])
        {
            for (const int32 Neighbor : GetNeighbors(Part))
            {
                if (!DisconnectedParts[Neighbor])
                {
                    Updated.NeighborIndices.Add(Neighbor);
                }
            }
        }
    }
    Updated.Offsets.Add(Updated.NeighborIndices.Num());
    *this = MoveTemp(Updated);
}

TConstArrayView<int32> FBlockGraph::GetNeighbors(int32 PartIndex) const
{
    if (PartIndex < 0 || PartIndex >= Offsets.Num() - 1)
    {
        return {};
    }
    return MakeArrayView(NeighborIndices).Slice(Offsets[PartIndex], Offsets[PartIndex + 1] - Offsets[PartIndex]);
}

TArray<TArray<int32>> FBlockGraph::FindComponents() const
{
    TArray<TArray<int32>> Result;
    TBitArray<> Visited(false, FMath::Max(0, Offsets.Num() - 1));
    for (int32 Root = 0; Root < Visited.Num(); ++Root)
    {
        if (Visited[Root])
        {
            continue;
        }
        TArray<int32>& Component = Result.AddDefaulted_GetRef();
        Component.Add(Root);
        Visited[Root] = true;
        for (int32 Head = 0; Head < Component.Num(); ++Head)
        {
            for (const int32 Neighbor : GetNeighbors(Component[Head]))
            {
                if (!Visited[Neighbor])
                {
                    Visited[Neighbor] = true;
                    Component.Add(Neighbor);
                }
            }
        }
    }
    return Result;
}
}
