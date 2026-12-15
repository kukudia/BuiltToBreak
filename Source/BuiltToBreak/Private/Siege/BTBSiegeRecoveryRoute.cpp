// Implements hull-clear 3D return routing from real world collision bounds.
#include "Siege/BTBSiegeRecoveryRoute.h"

#include "Algo/Reverse.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Navigation/LocalFlightPath.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "World/BTBWorldColumnActor.h"

namespace BTB::Siege
{
namespace
{
// Hull clearance margins. The wide profile is yaw independent and used in open air; the tight
// profile tracks the exact rotation from the ship's current yaw to its berth yaw; the descent
// profile is the berth-aligned hull and matches the existing approach corridor clearances.
constexpr double WideHorizontalMarginCm = 150.0;
constexpr double WideVerticalMarginCm = 150.0;
constexpr double TightHorizontalMarginCm = 120.0;
constexpr double TightVerticalMarginCm = 100.0;
constexpr double ApproachHorizontalMarginCm = 50.0;
constexpr double ApproachVerticalMarginCm = 40.0;
// Other ships and reserved airspace stay at least this far outside the moving hull envelope.
constexpr double TrafficMarginCm = 300.0;
// Vertical clearance kept above the highest swept obstacle when choosing the cruise altitude.
constexpr double SafeExtraMarginCm = 150.0;
// Horizontal search slack beyond the Start/Approach box for detours and gates.
constexpr double SearchMarginCm = 12000.0;
// Obstacles taller than this above the route endpoints are outside the searched ceiling.
constexpr double RouteCeilingAboveCm = 30000.0;
constexpr double HorizontalCellCm = 650.0;
constexpr int32 HorizontalNodeBudget = 2048;
constexpr double RouteEpsilonCm = 0.5;

struct FEnvelope
{
    // Hull AABB centre and half extents relative to the actor origin.
    FVector Offset = FVector::ZeroVector;
    FVector HalfExtents = FVector::ZeroVector;
};

struct FProfile
{
    TArray<FEnvelope, TInlineAllocator<5>> Envelopes;
    double HorizontalReach = 0.0;
    double LowestZ = 0.0;
    double HighestZ = 0.0;
};

struct FObstacleSet
{
    TArray<FBox> Static;
    TArray<FBox> Traffic;
};

struct FHorizontalBounds
{
    double MinX = 0.0;
    double MinY = 0.0;
    double MaxX = 0.0;
    double MaxY = 0.0;

    bool Contains(const FVector2D& Point) const
    {
        return Point.X >= MinX && Point.X <= MaxX && Point.Y >= MinY && Point.Y <= MaxY;
    }
};

struct FPlanContext
{
    const UWorld* World = nullptr;
    const ABTBVehicle* Ship = nullptr;
    FVector Start = FVector::ZeroVector;
    FVector Approach = FVector::ZeroVector;
    FQuat DockRotation = FQuat::Identity;
    FVector Outward = FVector::ForwardVector;
    FVector Lateral = FVector::RightVector;
    FProfile Profiles[2]; // 0 wide, 1 tight
    FProfile Descent;
    FObstacleSet Obstacles;
    FHorizontalBounds HorizontalBounds;
    double Ceiling = 0.0;
    double LayerOffsetCm = 0.0;
};

struct FRouteCandidate
{
    // Starts at the current position and ends at the approach point.
    TArray<FVector> Points;
    // One flag per segment: true uses the berth-aligned descent envelope.
    TArray<uint8> DescentFlags;
};

void UpdateProfileExtents(FProfile& Profile)
{
    Profile.HorizontalReach = 0.0;
    Profile.LowestZ = TNumericLimits<double>::Max();
    Profile.HighestZ = -TNumericLimits<double>::Max();
    for (const FEnvelope& Envelope : Profile.Envelopes)
    {
        Profile.HorizontalReach = FMath::Max(Profile.HorizontalReach,
            FMath::Max(FMath::Abs(Envelope.Offset.X) + Envelope.HalfExtents.X,
                FMath::Abs(Envelope.Offset.Y) + Envelope.HalfExtents.Y));
        Profile.LowestZ = FMath::Min(Profile.LowestZ, Envelope.Offset.Z - Envelope.HalfExtents.Z);
        Profile.HighestZ = FMath::Max(Profile.HighestZ, Envelope.Offset.Z + Envelope.HalfExtents.Z);
    }
}

FEnvelope RotateBoundsEnvelope(const FBox& LocalBounds, const FQuat& Rotation, double HorizontalMargin,
    double VerticalMargin)
{
    FBox Rotated(ForceInit);
    for (int32 Corner = 0; Corner < 8; ++Corner)
    {
        const FVector Point((Corner & 1) ? LocalBounds.Max.X : LocalBounds.Min.X,
            (Corner & 2) ? LocalBounds.Max.Y : LocalBounds.Min.Y,
            (Corner & 4) ? LocalBounds.Max.Z : LocalBounds.Min.Z);
        Rotated += Rotation.RotateVector(Point);
    }
    FEnvelope Envelope;
    Envelope.Offset = Rotated.GetCenter();
    Envelope.HalfExtents = Rotated.GetExtent() + FVector(HorizontalMargin, HorizontalMargin, VerticalMargin);
    return Envelope;
}

FProfile MakeWideProfile(const FBox& LocalBounds)
{
    // A yaw-independent cylinder around the actor origin covers every possible hull rotation.
    const double X = FMath::Max(FMath::Abs(LocalBounds.Min.X), FMath::Abs(LocalBounds.Max.X));
    const double Y = FMath::Max(FMath::Abs(LocalBounds.Min.Y), FMath::Abs(LocalBounds.Max.Y));
    FEnvelope Envelope;
    Envelope.Offset = FVector(0.0, 0.0, (LocalBounds.Min.Z + LocalBounds.Max.Z) * 0.5);
    Envelope.HalfExtents = FVector(FMath::Sqrt(X * X + Y * Y) + WideHorizontalMarginCm,
        FMath::Sqrt(X * X + Y * Y) + WideHorizontalMarginCm,
        (LocalBounds.Max.Z - LocalBounds.Min.Z) * 0.5 + WideVerticalMarginCm);
    FProfile Profile;
    Profile.Envelopes.Add(Envelope);
    UpdateProfileExtents(Profile);
    return Profile;
}

FProfile MakeTightProfile(const FBox& LocalBounds, const FQuat& CurrentRotation, const FQuat& DockRotation)
{
    FProfile Profile;
    // Sample the shortest yaw arc so intermediate hull corners stay inside the tested envelopes.
    for (int32 Step = 0; Step <= 8; ++Step)
    {
        const float Alpha = static_cast<float>(Step) / 8.0f;
        const FQuat Rotation = FQuat::Slerp(CurrentRotation, DockRotation, Alpha).GetNormalized();
        const FEnvelope Candidate = RotateBoundsEnvelope(LocalBounds, Rotation, TightHorizontalMarginCm,
            TightVerticalMarginCm);
        bool bDuplicate = false;
        for (const FEnvelope& Existing : Profile.Envelopes)
        {
            if (Existing.Offset.Equals(Candidate.Offset, 2.0) && Existing.HalfExtents.Equals(Candidate.HalfExtents, 2.0))
            {
                bDuplicate = true;
                break;
            }
        }
        if (!bDuplicate)
        {
            Profile.Envelopes.Add(Candidate);
        }
    }
    UpdateProfileExtents(Profile);
    return Profile;
}

FProfile MakeDescentProfile(const FBox& LocalBounds, const FQuat& DockRotation)
{
    FProfile Profile;
    Profile.Envelopes.Add(RotateBoundsEnvelope(LocalBounds, DockRotation, ApproachHorizontalMarginCm,
        ApproachVerticalMarginCm));
    UpdateProfileExtents(Profile);
    return Profile;
}

FCollisionObjectQueryParams MakeObstacleQueryTypes()
{
    FCollisionObjectQueryParams Types(ECC_WorldStatic);
    Types.AddObjectTypesToQuery(ECC_WorldDynamic);
    return Types;
}

bool IsBlockingForHull(const UPrimitiveComponent& Component, const UBTBHullBody& Hull)
{
    if (Component.IsSimulatingPhysics() || !Component.IsCollisionEnabled())
    {
        return false;
    }
    return Component.GetCollisionResponseToChannel(Hull.GetCollisionObjectType()) == ECR_Block &&
        Hull.GetCollisionResponseToChannel(Component.GetCollisionObjectType()) == ECR_Block;
}

void GatherStaticObstacles(const UWorld& World, const ABTBVehicle& Ship, const FBox& Region, TArray<FBox>& OutBoxes)
{
    const UBTBHullBody* Hull = Ship.GetHull();
    if (!Hull || !Region.IsValid)
    {
        return;
    }
    TArray<FOverlapResult> Overlaps;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBSiegeRecoveryObstacles), false, &Ship);
    World.OverlapMultiByObjectType(Overlaps, Region.GetCenter(), FQuat::Identity, MakeObstacleQueryTypes(),
        FCollisionShape::MakeBox(Region.GetExtent()), Query);
    TSet<const UPrimitiveComponent*> Seen;
    OutBoxes.Reserve(OutBoxes.Num() + Overlaps.Num());
    for (const FOverlapResult& Overlap : Overlaps)
    {
        const UPrimitiveComponent* Component = Overlap.GetComponent();
        if (!Component || Seen.Contains(Component))
        {
            continue;
        }
        Seen.Add(Component);
        const AActor* Owner = Component->GetOwner();
        if (Owner == &Ship || (Owner && Owner->IsA<ABTBVehicle>()))
        {
            continue;
        }
        // The finite island is a floor, never an overhang. Routes never dip below the launch or
        // approach altitude, and exact hull sweeps still reject any descent into the ground.
        if (Owner && Owner->IsA<ABTBWorldColumnActor>())
        {
            continue;
        }
        if (!IsBlockingForHull(*Component, *Hull))
        {
            continue;
        }
        const FBox Bounds = Component->Bounds.GetBox();
        if (Bounds.IsValid)
        {
            OutBoxes.Add(Bounds);
        }
    }
}

FObstacleSet FilterObstacles(const FObstacleSet& Source, const FBox& Region)
{
    FObstacleSet Filtered;
    for (const FBox& Box : Source.Static)
    {
        if (Box.Intersect(Region))
        {
            Filtered.Static.Add(Box);
        }
    }
    for (const FBox& Box : Source.Traffic)
    {
        if (Box.Intersect(Region))
        {
            Filtered.Traffic.Add(Box);
        }
    }
    return Filtered;
}

bool SegmentIntersectsBox(const FVector& Start, const FVector& End, const FBox& Box)
{
    double Enter = 0.0;
    double Exit = 1.0;
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        const double Delta = End[Axis] - Start[Axis];
        if (FMath::Abs(Delta) < 1.0e-9)
        {
            if (Start[Axis] < Box.Min[Axis] || Start[Axis] > Box.Max[Axis])
            {
                return false;
            }
            continue;
        }
        double First = (Box.Min[Axis] - Start[Axis]) / Delta;
        double Second = (Box.Max[Axis] - Start[Axis]) / Delta;
        if (First > Second)
        {
            Swap(First, Second);
        }
        Enter = FMath::Max(Enter, First);
        Exit = FMath::Min(Exit, Second);
        if (Enter > Exit)
        {
            return false;
        }
    }
    return true;
}

bool SegmentClearTraffic(const FVector& From, const FVector& To, const FProfile& Profile,
    const TArray<FBox>& Traffic)
{
    for (const FEnvelope& Envelope : Profile.Envelopes)
    {
        const FVector A = From + Envelope.Offset;
        const FVector B = To + Envelope.Offset;
        for (const FBox& Box : Traffic)
        {
            const FBox Expanded = Box.ExpandBy(Envelope.HalfExtents);
            // A hull that already overlaps traffic may move out of it; it may not re-enter.
            if (Expanded.IsInsideOrOn(A))
            {
                continue;
            }
            if (SegmentIntersectsBox(A, B, Expanded))
            {
                return false;
            }
        }
    }
    return true;
}

bool SegmentClearFast(const FVector& From, const FVector& To, const FProfile& Profile, const FObstacleSet& Obstacles,
    bool bTraffic)
{
    for (const FEnvelope& Envelope : Profile.Envelopes)
    {
        const FVector A = From + Envelope.Offset;
        const FVector B = To + Envelope.Offset;
        for (const FBox& Box : Obstacles.Static)
        {
            if (SegmentIntersectsBox(A, B, Box.ExpandBy(Envelope.HalfExtents)))
            {
                return false;
            }
        }
    }
    return !bTraffic || SegmentClearTraffic(From, To, Profile, Obstacles.Traffic);
}

bool HitBlocksRecovery(const FHitResult& Hit, const ABTBVehicle& Ship, const UBTBHullBody& Hull, FString* OutBlocker)
{
    const UPrimitiveComponent* Component = Hit.GetComponent();
    const AActor* Owner = Component ? Component->GetOwner() : nullptr;
    if (!Component || Owner == &Ship || (Owner && Owner->IsA<ABTBVehicle>()) || !IsBlockingForHull(*Component, Hull))
    {
        return false;
    }
    if (OutBlocker)
    {
        *OutBlocker = FString::Printf(TEXT("%s/%s"), *GetNameSafe(Owner), *GetNameSafe(Component));
    }
    return true;
}

bool SegmentClearSwept(const UWorld& World, const ABTBVehicle& Ship, const FVector& From, const FVector& To,
    const FProfile& Profile, FString* OutBlocker = nullptr)
{
    const UBTBHullBody* Hull = Ship.GetHull();
    if (!Hull || From.Equals(To, 0.5))
    {
        return true;
    }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBSiegeRecoverySweep), false, &Ship);
    const FCollisionObjectQueryParams Types = MakeObstacleQueryTypes();
    TArray<FHitResult> Hits;
    for (const FEnvelope& Envelope : Profile.Envelopes)
    {
        Hits.Reset();
        World.SweepMultiByObjectType(Hits, From + Envelope.Offset, To + Envelope.Offset, FQuat::Identity, Types,
            FCollisionShape::MakeBox(Envelope.HalfExtents), Query);
        for (const FHitResult& Hit : Hits)
        {
            if (HitBlocksRecovery(Hit, Ship, *Hull, OutBlocker))
            {
                return false;
            }
        }
    }
    return true;
}

// Sweeps the real compound hull (every live part box at the berth rotation) along a descent segment.
// The envelope profiles are rotated hull AABBs; their empty corners can clip raised terrain cells or
// an overhang edge that the actual ship does not occupy. Used only when an envelope rejects a descent.
bool SegmentClearHullParts(const FPlanContext& Context, const FVector& From, const FVector& To,
    FString* OutBlocker = nullptr)
{
    const UBTBHullBody* Hull = Context.Ship ? Context.Ship->GetHull() : nullptr;
    if (!Hull || From.Equals(To, 0.5))
    {
        return true;
    }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBSiegeRecoveryPartSweep), false, Context.Ship);
    const FCollisionObjectQueryParams Types = MakeObstacleQueryTypes();
    TArray<FHitResult> Hits;
    for (const BTB::Assembly::FPartPhysics& Part : Context.Ship->GetAssembly().Parts)
    {
        if (!Context.Ship->IsPartAlive(Part.PartIndex))
        {
            continue;
        }
        const FVector LocalCenter = Context.DockRotation.RotateVector(Part.Box.CenterCm);
        const FVector Start = From + LocalCenter;
        const FVector End = To + LocalCenter;
        Hits.Reset();
        Context.World->SweepMultiByObjectType(Hits, Start, End, Context.DockRotation * Part.Box.Rotation, Types,
            FCollisionShape::MakeBox(Part.Box.SizeCm * 0.5 + FVector(5.0)), Query);
        for (const FHitResult& Hit : Hits)
        {
            if (HitBlocksRecovery(Hit, *Context.Ship, *Hull, OutBlocker))
            {
                return false;
            }
        }
    }
    return true;
}

bool ValidateCandidate(const FPlanContext& Context, const FProfile& ClimbProfile, const FRouteCandidate& Candidate)
{
    if (Candidate.Points.Num() < 2 || !Candidate.Points[0].Equals(Context.Start, 5.0) ||
        !Candidate.Points.Last().Equals(Context.Approach, 2.0) ||
        Candidate.DescentFlags.Num() != Candidate.Points.Num() - 1)
    {
        return false;
    }
    for (int32 Segment = 0; Segment + 1 < Candidate.Points.Num(); ++Segment)
    {
        const bool bDescent = Candidate.DescentFlags[Segment] != 0;
        const FProfile& Profile = bDescent ? Context.Descent : ClimbProfile;
        const FVector& From = Candidate.Points[Segment];
        const FVector& To = Candidate.Points[Segment + 1];
        FString Blocker;
        bool bClear = SegmentClearFast(From, To, Profile, Context.Obstacles, true) &&
            SegmentClearSwept(*Context.World, *Context.Ship, From, To, Profile, &Blocker);
        if (!bClear && bDescent)
        {
            FString PartBlocker;
            if (SegmentClearTraffic(From, To, Context.Descent, Context.Obstacles.Traffic) &&
                SegmentClearHullParts(Context, From, To, &PartBlocker))
            {
                UE_LOG(LogTemp, Display,
                    TEXT("Recovery plan: segment %d descent accepted by part sweep (envelope blocked by %s)"),
                    Segment, Blocker.IsEmpty() ? TEXT("AABB") : *Blocker);
                bClear = true;
            }
            else if (!PartBlocker.IsEmpty())
            {
                Blocker = PartBlocker;
            }
        }
        if (!bClear)
        {
            UE_LOG(LogTemp, Display,
                TEXT("Recovery plan: segment %d blocked %s %s (%.0f,%.0f,%.0f)->(%.0f,%.0f,%.0f)"),
                Segment, bDescent ? TEXT("descent") : TEXT("climb"), Blocker.IsEmpty() ? TEXT("AABB") : *Blocker,
                From.X, From.Y, From.Z, To.X, To.Y, To.Z);
            return false;
        }
    }
    return true;
}

void AppendSegment(FRouteCandidate& Candidate, const FVector& Point, bool bDescent)
{
    if (Candidate.Points.IsEmpty())
    {
        Candidate.Points.Add(Point);
        return;
    }
    if (FVector::DistSquared(Candidate.Points.Last(), Point) <= FMath::Square(RouteEpsilonCm))
    {
        return;
    }
    Candidate.DescentFlags.Add(bDescent ? 1 : 0);
    Candidate.Points.Add(Point);
}

void ExpandLocalFlightPath(const FVector& Start, TConstArrayView<FVector> Path, TArray<FVector>& OutPoints)
{
    // LocalFlightPath validates each leg as vertical-then-horizontal; spell that bend out so the
    // hangar servo never cuts the corner on a straight diagonal.
    OutPoints.Reset();
    OutPoints.Add(Start);
    for (const FVector& Point : Path)
    {
        const FVector& From = OutPoints.Last();
        const FVector Bend(From.X, From.Y, Point.Z);
        if (!Bend.Equals(From, 1.0) && !Bend.Equals(Point, 1.0))
        {
            OutPoints.Add(Bend);
        }
        OutPoints.Add(Point);
    }
}

template <typename TClear>
void SimplifyPolyline(const TArray<FVector>& Input, TClear&& IsClear, TArray<FVector>& OutPoints)
{
    OutPoints.Reset();
    if (Input.IsEmpty())
    {
        return;
    }
    OutPoints.Add(Input[0]);
    int32 Index = 0;
    while (Index < Input.Num() - 1)
    {
        int32 Farthest = Index + 1;
        for (int32 Next = Input.Num() - 1; Next > Index + 1; --Next)
        {
            if (IsClear(Input[Index], Input[Next]))
            {
                Farthest = Next;
                break;
            }
        }
        OutPoints.Add(Input[Farthest]);
        Index = Farthest;
    }
}

double ComputeSafeZ(const FVector& Start, const FVector& Approach, const FProfile& Profile,
    const TArray<FBox>& StaticObstacles, double LayerOffsetCm)
{
    const double MinX = FMath::Min(Start.X, Approach.X) - Profile.HorizontalReach;
    const double MaxX = FMath::Max(Start.X, Approach.X) + Profile.HorizontalReach;
    const double MinY = FMath::Min(Start.Y, Approach.Y) - Profile.HorizontalReach;
    const double MaxY = FMath::Max(Start.Y, Approach.Y) + Profile.HorizontalReach;
    double Top = -1.0e30;
    for (const FBox& Box : StaticObstacles)
    {
        if (Box.Max.X < MinX || Box.Min.X > MaxX || Box.Max.Y < MinY || Box.Min.Y > MaxY)
        {
            continue;
        }
        Top = FMath::Max(Top, Box.Max.Z);
    }
    double SafeZ = FMath::Max(Start.Z, Approach.Z);
    if (Top > -1.0e29)
    {
        SafeZ = FMath::Max(SafeZ, Top - Profile.LowestZ + SafeExtraMarginCm);
    }
    return SafeZ + LayerOffsetCm;
}

struct FHorizontalNode
{
    FIntPoint Parent = FIntPoint::ZeroValue;
    double Cost = 0.0;
    bool bClosed = false;
};

struct FHorizontalQueueEntry
{
    FIntPoint Cell = FIntPoint::ZeroValue;
    double Cost = 0.0;
    double Score = 0.0;

    bool operator<(const FHorizontalQueueEntry& Other) const { return Score < Other.Score; }
};

bool PlanHorizontalPath(const FVector2D& Start, const FVector2D& Goal, double Z, const FProfile& Profile,
    const FObstacleSet& Obstacles, const FHorizontalBounds& Bounds, TArray<FVector2D>& OutPath)
{
    OutPath.Reset();
    const auto Clear2D = [&](const FVector2D& From, const FVector2D& To, const FObstacleSet& Set)
    {
        if (FVector2D::DistSquared(From, To) <= FMath::Square(0.1))
        {
            return true;
        }
        return SegmentClearFast(FVector(From.X, From.Y, Z), FVector(To.X, To.Y, Z), Profile, Set, true);
    };
    // Only obstacles that overlap the hull's altitude slab and the search box can matter here.
    FBox SlabRegion(FVector(Bounds.MinX - Profile.HorizontalReach, Bounds.MinY - Profile.HorizontalReach,
        Z + Profile.LowestZ), FVector(Bounds.MaxX + Profile.HorizontalReach, Bounds.MaxY + Profile.HorizontalReach,
        Z + Profile.HighestZ));
    SlabRegion = SlabRegion.ExpandBy(5.0);
    const FObstacleSet Local = FilterObstacles(Obstacles, SlabRegion);

    if (Clear2D(Start, Goal, Local))
    {
        OutPath.Add(Start);
        OutPath.Add(Goal);
        return true;
    }

    static const FIntPoint Neighbors[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    const FVector2D Anchor = Start;
    const double Radius = FVector2D::Distance(Start, Goal) + SearchMarginCm;
    TMap<FIntPoint, FHorizontalNode> Nodes;
    TArray<FHorizontalQueueEntry> Open;
    const FIntPoint Root(0, 0);
    FHorizontalNode RootNode;
    RootNode.Parent = Root;
    Nodes.Add(Root, RootNode);
    Open.HeapPush(FHorizontalQueueEntry{Root, 0.0, FVector2D::Distance(Anchor, Goal)});
    int32 Expanded = 0;
    while (!Open.IsEmpty() && Expanded < HorizontalNodeBudget)
    {
        FHorizontalQueueEntry Entry;
        Open.HeapPop(Entry, EAllowShrinking::No);
        FHorizontalNode& Node = Nodes.FindChecked(Entry.Cell);
        if (Node.bClosed || Node.Cost != Entry.Cost)
        {
            continue;
        }
        Node.bClosed = true;
        ++Expanded;
        const FVector2D Here = Anchor + FVector2D(Entry.Cell.X, Entry.Cell.Y) * HorizontalCellCm;
        if (Clear2D(Here, Goal, Local))
        {
            TArray<FVector2D> Raw;
            Raw.Add(Goal);
            for (FIntPoint Key = Entry.Cell; Key != Root; Key = Nodes.FindChecked(Key).Parent)
            {
                Raw.Add(Anchor + FVector2D(Key.X, Key.Y) * HorizontalCellCm);
            }
            Raw.Add(Anchor);
            Algo::Reverse(Raw);
            // Keep only corners: the servo should not stop at every grid cell.
            OutPath.Add(Raw[0]);
            int32 Index = 0;
            while (Index < Raw.Num() - 1)
            {
                int32 Farthest = Index + 1;
                for (int32 Next = Raw.Num() - 1; Next > Index + 1; --Next)
                {
                    if (Clear2D(Raw[Index], Raw[Next], Local))
                    {
                        Farthest = Next;
                        break;
                    }
                }
                if (FVector2D::DistSquared(OutPath.Last(), Raw[Farthest]) > FMath::Square(0.1))
                {
                    OutPath.Add(Raw[Farthest]);
                }
                Index = Farthest;
            }
            if (!OutPath.Last().Equals(Goal, 0.5))
            {
                OutPath.Add(Goal);
            }
            return true;
        }

        for (const FIntPoint& Step : Neighbors)
        {
            const FIntPoint Key = Entry.Cell + Step;
            const FVector2D Next = Anchor + FVector2D(Key.X, Key.Y) * HorizontalCellCm;
            if (!Bounds.Contains(Next) || FVector2D::DistSquared(Next, Anchor) > FMath::Square(Radius))
            {
                continue;
            }
            const double StepLength = (Step.X != 0 && Step.Y != 0) ? 1.41421356237 : 1.0;
            const double Cost = Entry.Cost + HorizontalCellCm * StepLength;
            const FHorizontalNode* Previous = Nodes.Find(Key);
            if (Previous && (Previous->bClosed || Previous->Cost <= Cost))
            {
                continue;
            }
            if (!Clear2D(Here, Next, Local))
            {
                continue;
            }
            if (Step.X != 0 && Step.Y != 0)
            {
                // Do not squeeze diagonally past a corner that either orthogonal move would hit.
                const FVector2D CornerX(Next.X, Here.Y);
                const FVector2D CornerY(Here.X, Next.Y);
                if (!Clear2D(Here, CornerX, Local) || !Clear2D(CornerX, Next, Local) ||
                    !Clear2D(Here, CornerY, Local) || !Clear2D(CornerY, Next, Local))
                {
                    continue;
                }
            }
            FHorizontalNode Created;
            Created.Parent = Entry.Cell;
            Created.Cost = Cost;
            Nodes.Add(Key, Created);
            Open.HeapPush(FHorizontalQueueEntry{Key, Cost, Cost + FVector2D::Distance(Next, Goal)});
        }
    }
    return false;
}

void FillPlan(const FRouteCandidate& Candidate, int32 ProfileIndex, double CruiseZ, FHangarRoutePlan& OutPlan)
{
    OutPlan = FHangarRoutePlan();
    OutPlan.CruiseZ = CruiseZ;
    OutPlan.Profile = ProfileIndex;
    for (int32 Index = 1; Index < Candidate.Points.Num(); ++Index)
    {
        OutPlan.Waypoints.Add(Candidate.Points[Index]);
    }
    // A single approach waypoint means the straight approach column is already clear.
    OutPlan.bDirect = OutPlan.Waypoints.Num() == 1;
}

TArray<FVector> MakeGateCandidates(const FPlanContext& Context, double ClimbZ)
{
    TArray<FVector> Gates;
    const bool bVertical = FMath::Abs(Context.Outward.Z) > 0.7;
    const double OutwardDistances[] = {1200.0, 2400.0, 3600.0, 4800.0, 6000.0};
    // A near-hangar overhang starting just outside the approach column still leaves a clear descent
    // column between the hangar mouth and the overhang; the ship can drop there and line up.
    const double InwardDistances[] = {900.0, 1400.0, 1900.0, 2400.0, 3000.0};
    const double Laterals[] = {0.0, 1800.0, -1800.0, 3600.0, -3600.0};
    const auto AddGate = [&](const FVector& Gate)
    {
        if (Gate.Z > ClimbZ - 100.0 || Gate.Z < Context.Approach.Z - 100.0)
        {
            return;
        }
        if (FVector::DistSquared2D(Gate, Context.Start) < 100.0 * 100.0)
        {
            return;
        }
        Gates.Add(Gate);
    };
    for (const double Distance : OutwardDistances)
    {
        AddGate(Context.Approach + Context.Outward * Distance);
    }
    if (!bVertical)
    {
        for (const double Distance : InwardDistances)
        {
            AddGate(Context.Approach - Context.Outward * Distance);
        }
    }
    const int32 LateralCount = bVertical ? 1 : static_cast<int32>(UE_ARRAY_COUNT(Laterals));
    for (int32 LateralIndex = 1; LateralIndex < LateralCount; ++LateralIndex)
    {
        for (const double Distance : OutwardDistances)
        {
            AddGate(Context.Approach + Context.Outward * Distance + Context.Lateral * Laterals[LateralIndex]);
        }
    }
    return Gates;
}

bool TryDescentFallback(const FPlanContext& Context, const FProfile& ClimbProfile, int32 ProfileIndex,
    double ClimbZ, const FRouteCandidate& Base, FHangarRoutePlan& OutPlan)
{
    const FVector CruiseEnd = Base.Points.Last();
    BTB::Nav::FLocalFlightSettings Settings;
    Settings.CellCm = 700.0;
    Settings.RadiusCm = FMath::Clamp(ClimbZ - Context.Approach.Z + 14000.0, 16000.0, 50000.0);
    Settings.MaxClimbCm = 1500.0;
    Settings.MaxDescentCm = 0.0;
    Settings.NodeBudget = 1024;
    FBox Region(FVector(FMath::Min(CruiseEnd.X, Context.Approach.X) - Settings.RadiusCm - Context.Descent.HorizontalReach,
        FMath::Min(CruiseEnd.Y, Context.Approach.Y) - Settings.RadiusCm - Context.Descent.HorizontalReach,
        Context.Approach.Z + Context.Descent.LowestZ - 1500.0),
        FVector(FMath::Max(CruiseEnd.X, Context.Approach.X) + Settings.RadiusCm + Context.Descent.HorizontalReach,
        FMath::Max(CruiseEnd.Y, Context.Approach.Y) + Settings.RadiusCm + Context.Descent.HorizontalReach,
        ClimbZ + Context.Descent.HighestZ + 1000.0));
    const FObstacleSet Local = FilterObstacles(Context.Obstacles, Region);
    const auto Clear = [&](const FVector& From, const FVector& To)
    {
        return SegmentClearFast(From, To, Context.Descent, Local, true);
    };
    TArray<FVector> Path;
    if (!BTB::Nav::FLocalFlightPath::Find(CruiseEnd, Context.Approach, Context.Approach.Z, Settings, Clear, Path))
    {
        return false;
    }
    TArray<FVector> Expanded;
    ExpandLocalFlightPath(CruiseEnd, Path, Expanded);
    TArray<FVector> Simplified;
    SimplifyPolyline(Expanded, Clear, Simplified);
    if (Simplified.Num() < 2 || !Simplified.Last().Equals(Context.Approach, 2.0))
    {
        return false;
    }
    FRouteCandidate Candidate = Base;
    for (int32 Index = 1; Index < Simplified.Num(); ++Index)
    {
        AppendSegment(Candidate, Simplified[Index], true);
    }
    if (!ValidateCandidate(Context, ClimbProfile, Candidate))
    {
        return false;
    }
    FillPlan(Candidate, ProfileIndex, ClimbZ, OutPlan);
    OutPlan.bUsedFallbackPath = true;
    return true;
}

// Given a validated prefix ending at a fixed altitude, plan the horizontal leg to the approach
// column, choose a descent that clears near-hangar geometry, and verify the complete chain.
bool TryCompleteFromAbove(const FPlanContext& Context, const FProfile& ClimbProfile, int32 ProfileIndex,
    double ClimbZ, const TArray<FVector>& Prefix, FHangarRoutePlan& OutPlan)
{
    const auto TryGoal = [&](const FVector2D& GoalXY, const FVector& DescentTarget, const FVector& FinalTarget,
        FRouteCandidate& OutCandidate) -> bool
    {
        FRouteCandidate Candidate;
        Candidate.Points = Prefix;
        Candidate.DescentFlags.Init(0, FMath::Max(0, Prefix.Num() - 1));
        const FVector2D FromXY(Prefix.Last().X, Prefix.Last().Y);
        TArray<FVector2D> PathXY;
        if (!PlanHorizontalPath(FromXY, GoalXY, ClimbZ, ClimbProfile, Context.Obstacles, Context.HorizontalBounds,
            PathXY))
        {
            return false;
        }
        for (int32 Index = 1; Index < PathXY.Num(); ++Index)
        {
            AppendSegment(Candidate, FVector(PathXY[Index].X, PathXY[Index].Y, ClimbZ), false);
        }
        const FVector Above(GoalXY.X, GoalXY.Y, ClimbZ);
        AppendSegment(Candidate, Above, false);
        AppendSegment(Candidate, DescentTarget, true);
        if (!FinalTarget.Equals(DescentTarget, 0.5))
        {
            AppendSegment(Candidate, FinalTarget, true);
        }
        if (!ValidateCandidate(Context, ClimbProfile, Candidate))
        {
            return false;
        }
        OutCandidate = MoveTemp(Candidate);
        return true;
    };

    FRouteCandidate Candidate;
    if (TryGoal(FVector2D(Context.Approach.X, Context.Approach.Y), Context.Approach, Context.Approach, Candidate))
    {
        FillPlan(Candidate, ProfileIndex, ClimbZ, OutPlan);
        UE_LOG(LogTemp, Display, TEXT("Recovery plan: profile %d direct descent at %.0f cm"), ProfileIndex, ClimbZ);
        return true;
    }

    UE_LOG(LogTemp, Display, TEXT("Recovery plan: profile %d direct descent at %.0f cm blocked, trying gates"),
        ProfileIndex, ClimbZ);
    const TArray<FVector> Gates = MakeGateCandidates(Context, ClimbZ);
    for (const FVector& Gate : Gates)
    {
        if (TryGoal(FVector2D(Gate.X, Gate.Y), Gate, Context.Approach, Candidate))
        {
            FillPlan(Candidate, ProfileIndex, ClimbZ, OutPlan);
            OutPlan.bUsedGate = true;
            UE_LOG(LogTemp, Display,
                TEXT("Recovery plan: profile %d gate %.0f cm from approach at %.0f cm cruise"), ProfileIndex,
                FVector::Dist2D(Gate, Context.Approach), ClimbZ);
            return true;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("Recovery plan: profile %d all %d gates blocked"), ProfileIndex, Gates.Num());

    // Last resort: a 3D local path from above the approach column around the obstruction.
    FRouteCandidate Base;
    Base.Points = Prefix;
    Base.DescentFlags.Init(0, FMath::Max(0, Prefix.Num() - 1));
    TArray<FVector2D> PathXY;
    if (PlanHorizontalPath(FVector2D(Prefix.Last().X, Prefix.Last().Y),
        FVector2D(Context.Approach.X, Context.Approach.Y), ClimbZ, ClimbProfile, Context.Obstacles,
        Context.HorizontalBounds, PathXY))
    {
        for (int32 Index = 1; Index < PathXY.Num(); ++Index)
        {
            AppendSegment(Base, FVector(PathXY[Index].X, PathXY[Index].Y, ClimbZ), false);
        }
        AppendSegment(Base, FVector(Context.Approach.X, Context.Approach.Y, ClimbZ), false);
        if (TryDescentFallback(Context, ClimbProfile, ProfileIndex, ClimbZ, Base, OutPlan))
        {
            UE_LOG(LogTemp, Display, TEXT("Recovery plan: profile %d used 3D descent fallback"), ProfileIndex);
            return true;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("Recovery plan: profile %d descent fallback failed"), ProfileIndex);
    return false;
}

bool TryEscapeToAbove(const FPlanContext& Context, const FProfile& ClimbProfile, int32 ProfileIndex, double ClimbZ,
    FHangarRoutePlan& OutPlan)
{
    const FVector GoalAbove(Context.Start.X, Context.Start.Y, ClimbZ);
    const auto Clear = [&](const FVector& From, const FVector& To)
    {
        return SegmentClearFast(From, To, ClimbProfile, Context.Obstacles, true);
    };

    // A local 3D search leaves an overhang sideways before climbing; the returned path is already
    // validated with vertical-then-horizontal clearance by LocalFlightPath.
    {
        BTB::Nav::FLocalFlightSettings Settings;
        Settings.CellCm = 650.0;
        Settings.RadiusCm = FMath::Clamp(ClimbZ - Context.Start.Z + 9000.0, 15000.0, 50000.0);
        Settings.MaxClimbCm = FMath::Max(0.0, ClimbZ - Context.Start.Z) + 3000.0;
        Settings.MaxDescentCm = 500.0;
        Settings.NodeBudget = 1024;
        const FBox Region(FVector(FMath::Min(Context.Start.X, GoalAbove.X) - Settings.RadiusCm - ClimbProfile.HorizontalReach,
            FMath::Min(Context.Start.Y, GoalAbove.Y) - Settings.RadiusCm - ClimbProfile.HorizontalReach,
            FMath::Min(Context.Start.Z, GoalAbove.Z) + ClimbProfile.LowestZ - 1000.0),
            FVector(FMath::Max(Context.Start.X, GoalAbove.X) + Settings.RadiusCm + ClimbProfile.HorizontalReach,
            FMath::Max(Context.Start.Y, GoalAbove.Y) + Settings.RadiusCm + ClimbProfile.HorizontalReach,
            FMath::Max(Context.Start.Z, GoalAbove.Z) + ClimbProfile.HighestZ + 1000.0));
        const FObstacleSet Local = FilterObstacles(Context.Obstacles, Region);
        const auto LocalClear = [&](const FVector& From, const FVector& To)
        {
            return SegmentClearFast(From, To, ClimbProfile, Local, true);
        };
        TArray<FVector> Path;
        if (BTB::Nav::FLocalFlightPath::Find(Context.Start, GoalAbove, ClimbZ, Settings, LocalClear, Path))
        {
            TArray<FVector> Expanded;
            ExpandLocalFlightPath(Context.Start, Path, Expanded);
            TArray<FVector> Simplified;
            SimplifyPolyline(Expanded, LocalClear, Simplified);
            if (Simplified.Num() >= 2 && Simplified.Last().Equals(GoalAbove, 5.0))
            {
                FHangarRoutePlan Plan;
                if (TryCompleteFromAbove(Context, ClimbProfile, ProfileIndex, ClimbZ, Simplified, Plan))
                {
                    Plan.bUsedEscape = true;
                    OutPlan = MoveTemp(Plan);
                    return true;
                }
            }
        }
    }

    // A horizontal escape fan handles roofs and bridges where a simple sideways step is enough.
    for (int32 Direction = 0; Direction < 16; ++Direction)
    {
        const double Angle = Direction * (2.0 * UE_PI / 16.0);
        const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
        for (const double Distance : {1500.0, 2500.0, 4000.0, 6000.0})
        {
            const FVector Escape = Context.Start + Dir * Distance;
            if (!Clear(Context.Start, Escape))
            {
                continue;
            }
            const FVector EscapeClimb(Escape.X, Escape.Y, ClimbZ);
            if (!Clear(Escape, EscapeClimb))
            {
                continue;
            }
            TArray<FVector> Prefix;
            Prefix.Add(Context.Start);
            if (FVector::DistSquared(Context.Start, Escape) > FMath::Square(RouteEpsilonCm))
            {
                Prefix.Add(Escape);
            }
            if (FVector::DistSquared(Prefix.Last(), EscapeClimb) > FMath::Square(RouteEpsilonCm))
            {
                Prefix.Add(EscapeClimb);
            }
            FHangarRoutePlan Plan;
            if (TryCompleteFromAbove(Context, ClimbProfile, ProfileIndex, ClimbZ, Prefix, Plan))
            {
                Plan.bUsedEscape = true;
                OutPlan = MoveTemp(Plan);
                return true;
            }
        }
    }
    return false;
}

bool TryProfile(const FPlanContext& Context, int32 ProfileIndex, FHangarRoutePlan& OutPlan)
{
    const FProfile& Profile = Context.Profiles[ProfileIndex];
    const double ClimbZ = ComputeSafeZ(Context.Start, Context.Approach, Profile, Context.Obstacles.Static,
        Context.LayerOffsetCm);
    if (ClimbZ < Context.Approach.Z - 0.5)
    {
        return false;
    }
    const FVector ClimbPoint(Context.Start.X, Context.Start.Y, FMath::Max(ClimbZ, Context.Start.Z));
    TArray<FVector> Prefix;
    Prefix.Add(Context.Start);

    const bool bClimbClear = SegmentClearFast(Context.Start, ClimbPoint, Profile, Context.Obstacles, true) &&
        SegmentClearSwept(*Context.World, *Context.Ship, Context.Start, ClimbPoint, Profile);
    UE_LOG(LogTemp, Display, TEXT("Recovery plan: profile %d safe=%.0f cm climbClear=%d"), ProfileIndex, ClimbZ,
        bClimbClear ? 1 : 0);
    if (bClimbClear)
    {
        if (FVector::DistSquared(Context.Start, ClimbPoint) > FMath::Square(RouteEpsilonCm))
        {
            Prefix.Add(ClimbPoint);
        }
        FHangarRoutePlan Plan;
        if (TryCompleteFromAbove(Context, Profile, ProfileIndex, ClimbZ, Prefix, Plan))
        {
            OutPlan = MoveTemp(Plan);
            return true;
        }
    }
    else
    {
        // The hull is under something: leave sideways first, then climb to the safe altitude.
        FHangarRoutePlan EscapePlan;
        if (TryEscapeToAbove(Context, Profile, ProfileIndex, ClimbZ, EscapePlan))
        {
            OutPlan = MoveTemp(EscapePlan);
            return true;
        }
    }
    return false;
}
} // namespace

bool BuildHangarReturnRoute(const FHangarRoutePlanInput& Input, FHangarRoutePlan& OutPlan)
{
    OutPlan = FHangarRoutePlan();
    if (!Input.World || !Input.Ship || !Input.Ship->GetHull())
    {
        return false;
    }
    const FBox& LocalBounds = Input.Ship->GetAssembly().BoundsCm;
    if (!LocalBounds.IsValid)
    {
        return false;
    }

    FPlanContext Context;
    Context.World = Input.World;
    Context.Ship = Input.Ship;
    Context.Start = Input.Start;
    Context.Approach = Input.Approach;
    Context.DockRotation = Input.DockRotation;
    Context.Outward = Input.EntranceOutward.GetSafeNormal();
    if (Context.Outward.IsNearlyZero())
    {
        Context.Outward = (Context.Approach - Context.Start).GetSafeNormal();
    }
    Context.Lateral = FMath::Abs(Context.Outward.Z) > 0.7 ? FVector::ForwardVector :
        FVector::CrossProduct(FVector::UpVector, Context.Outward).GetSafeNormal();
    Context.LayerOffsetCm = FMath::Max(0.0, Input.CruiseLayerOffsetCm);

    Context.Profiles[0] = MakeWideProfile(LocalBounds);
    Context.Profiles[1] = MakeTightProfile(LocalBounds, Input.Ship->GetActorQuat(), Input.DockRotation);
    Context.Descent = MakeDescentProfile(LocalBounds, Input.DockRotation);
    for (const FBox& HullBox : Input.TrafficHullBoxes)
    {
        if (HullBox.IsValid)
        {
            Context.Obstacles.Traffic.Add(HullBox.ExpandBy(TrafficMarginCm));
        }
    }
    for (const FBox& Reserved : Input.ReservedAirspace)
    {
        if (Reserved.IsValid)
        {
            Context.Obstacles.Traffic.Add(Reserved.ExpandBy(TrafficMarginCm));
        }
    }

    const double MaxReach = FMath::Max3(Context.Profiles[0].HorizontalReach, Context.Profiles[1].HorizontalReach,
        Context.Descent.HorizontalReach);
    const double Lowest = FMath::Min3(Context.Profiles[0].LowestZ, Context.Profiles[1].LowestZ,
        Context.Descent.LowestZ);
    Context.HorizontalBounds.MinX = FMath::Min(Context.Start.X, Context.Approach.X) - SearchMarginCm;
    Context.HorizontalBounds.MaxX = FMath::Max(Context.Start.X, Context.Approach.X) + SearchMarginCm;
    Context.HorizontalBounds.MinY = FMath::Min(Context.Start.Y, Context.Approach.Y) - SearchMarginCm;
    Context.HorizontalBounds.MaxY = FMath::Max(Context.Start.Y, Context.Approach.Y) + SearchMarginCm;
    Context.Ceiling = FMath::Max(Context.Start.Z, Context.Approach.Z) + RouteCeilingAboveCm;
    const FBox GatherRegion(
        FVector(Context.HorizontalBounds.MinX - MaxReach, Context.HorizontalBounds.MinY - MaxReach,
            FMath::Min(Context.Start.Z, Context.Approach.Z) + Lowest - 3000.0),
        FVector(Context.HorizontalBounds.MaxX + MaxReach, Context.HorizontalBounds.MaxY + MaxReach, Context.Ceiling));
    GatherStaticObstacles(*Input.World, *Input.Ship, GatherRegion, Context.Obstacles.Static);
    UE_LOG(LogTemp, Display,
        TEXT("Recovery plan: start=(%.0f,%.0f,%.0f) approach=(%.0f,%.0f,%.0f) static=%d traffic=%d layer=%.0f"),
        Context.Start.X, Context.Start.Y, Context.Start.Z, Context.Approach.X, Context.Approach.Y,
        Context.Approach.Z, Context.Obstacles.Static.Num(), Context.Obstacles.Traffic.Num(), Context.LayerOffsetCm);

    // The wide envelope tolerates any yaw during the first turn. The tight profile tracks the exact
    // rotation and fits between tall structures or along a tall hangar face.
    for (int32 ProfileIndex = 0; ProfileIndex < 2; ++ProfileIndex)
    {
        FHangarRoutePlan Plan;
        if (TryProfile(Context, ProfileIndex, Plan) && Plan.Waypoints.Num() > 0)
        {
            OutPlan = MoveTemp(Plan);
            return true;
        }
    }
    UE_LOG(LogTemp, Warning, TEXT("Recovery plan: no clear route from (%.0f,%.0f,%.0f) to approach (%.0f,%.0f,%.0f)"),
        Context.Start.X, Context.Start.Y, Context.Start.Z, Context.Approach.X, Context.Approach.Y, Context.Approach.Z);
    return false;
}
}
