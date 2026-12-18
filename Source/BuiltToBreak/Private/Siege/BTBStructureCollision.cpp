// Packs solid runs of authored base bricks into bounded collision boxes, retaining module identities.
#include "Siege/BTBStructureActor.h"

#include "Algo/AllOf.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
struct FBrickRun
{
    FBox Bounds;
    TArray<int32> Members;
};

// Only merge full shared faces. The cap bounds both hit lookup and the cost of opening a hole.
void MergeBrickRuns(TArray<FBrickRun>& Runs, int32 Axis)
{
    const int32 U = (Axis + 1) % 3;
    const int32 V = (Axis + 2) % 3;
    Runs.Sort([=](const FBrickRun& A, const FBrickRun& B)
    {
        for (int32 Side : {U, V, Axis})
        {
            if (A.Bounds.Min[Side] != B.Bounds.Min[Side])
            {
                return A.Bounds.Min[Side] < B.Bounds.Min[Side];
            }
            if (A.Bounds.Max[Side] != B.Bounds.Max[Side])
            {
                return A.Bounds.Max[Side] < B.Bounds.Max[Side];
            }
        }
        return false;
    });
    TArray<FBrickRun> Merged;
    for (auto& Run : Runs)
    {
        if (!Merged.IsEmpty())
        {
            auto& Last = Merged.Last();
            if (Last.Members.Num() + Run.Members.Num() <= 64 &&
                Last.Bounds.Max[Axis] == Run.Bounds.Min[Axis] &&
                Last.Bounds.Min[U] == Run.Bounds.Min[U] && Last.Bounds.Max[U] == Run.Bounds.Max[U] &&
                Last.Bounds.Min[V] == Run.Bounds.Min[V] && Last.Bounds.Max[V] == Run.Bounds.Max[V])
            {
                Last.Bounds.Max[Axis] = Run.Bounds.Max[Axis];
                Last.Members.Append(Run.Members);
                continue;
            }
        }
        Merged.Add(MoveTemp(Run));
    }
    Runs = MoveTemp(Merged);
}
}

void ABTBStructureActor::BuildBaseCollision(UStaticMesh& Cube)
{
    check(bCollectingBase);
    bCollectingBase = false;
    GroupByModule.Init(INDEX_NONE, OrderedModules.Num());
    TArray<FBrickRun> Runs;
    BlastIndex.Reset();
    // Validate once before the bulk physics registration, including Blueprint extensions.
    const bool bSceneOnly = Algo::AllOf(GetComponents(), [](const UActorComponent* Component)
    {
        return !Component || Component->IsA<USceneComponent>();
    });
    TGuardValue<bool> Guard(bOnlySceneComponents, bSceneOnly);
    for (int32 Index = 0; Index < OrderedModules.Num(); ++Index)
    {
        auto* Module = OrderedModules[Index];
        const FVector Center = Module->GetComponentLocation();
        const FIntVector Cell(FMath::FloorToInt(Center.X / 800.0), FMath::FloorToInt(Center.Y / 800.0),
            FMath::FloorToInt(Center.Z / 800.0));
        const int32 Bucket = BlastIndex.FindOrAdd(Cell, BlastBuckets.Num());
        if (Bucket == BlastBuckets.Num())
        {
            BlastBuckets.AddDefaulted();
        }
        BlastBuckets[Bucket].Indices.Add(Index);
        BlastBuckets[Bucket].Bounds += Module->Bounds.GetBox();
        BlastBuckets[Bucket].Bounds += Center;
        const FBox WorldBox = Module->Bounds.GetBox();
        BlastPadding = BlastPadding.ComponentMax((WorldBox.Min - Center).GetAbs()).ComponentMax(
            (WorldBox.Max - Center).GetAbs());
        if (Module == Core)
        {
            continue;
        }
        const FTransform& Pose = Module->GetRelativeTransform();
        const FBox Local = Cube.GetBoundingBox().TransformBy(Pose);
        const FBox Snapped(Local.Min.GridSnap(1.0), Local.Max.GridSnap(1.0));
        const double Volume = Cube.GetBoundingBox().GetVolume() * FMath::Abs(Pose.GetDeterminant());
        if (Module->GetStaticMesh() != &Cube || !Local.Min.Equals(Snapped.Min, 0.001) ||
            !Local.Max.Equals(Snapped.Max, 0.001) || !FMath::IsNearlyEqual(Local.GetVolume(), Volume, Volume * 1.e-6))
        {
            Module->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            continue;
        }
        Runs.Add(FBrickRun{Snapped, {Index}});
    }
    for (int32 Axis : {0, 1, 2})
    {
        MergeBrickRuns(Runs, Axis);
    }
    int32 Packed = 0;
    for (auto& Run : Runs)
    {
        if (Run.Members.Num() == 1)
        {
            OrderedModules[Run.Members[0]]->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            continue;
        }
        auto* Box = NewObject<UBoxComponent>(this);
        Box->SetupAttachment(RootComponent);
        Box->SetRelativeLocation(Run.Bounds.GetCenter());
        Box->InitBoxExtent(Run.Bounds.GetExtent());
        Box->SetCanEverAffectNavigation(false);
        Box->SetGenerateOverlapEvents(false);
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->SetNotifyRigidBodyCollision(true);
        Box->OnComponentHit.AddUniqueDynamic(this, &ABTBStructureActor::HandleModuleCollision);
        const int32 GroupIndex = CollisionGroups.Num();
        for (int32 Index : Run.Members)
        {
            GroupByModule[Index] = GroupIndex;
        }
        Packed += Run.Members.Num();
        GroupByBox.Add(Box, GroupIndex);
        CollisionGroups.Add(FCollisionGroup{MoveTemp(Run.Members), Box, {}});
        Box->RegisterComponent();
    }
    UE_LOG(LogTemp, Display, TEXT("Base collision: %d modules, %d bodies, %d packed groups"),
        OrderedModules.Num(), OrderedModules.Num() - Packed + CollisionGroups.Num(), CollisionGroups.Num());
}

// Keep the original group as a bounded rebuild domain. A hole only costs the surviving
// solid runs; pool extra boxes so a repair/damage cycle does not accumulate components.
void ABTBStructureActor::FlushStructureChanges()
{
    if (bBatchChanges || DirtyGroups.IsEmpty())
    {
        return;
    }
    const bool bSceneOnly = Algo::AllOf(GetComponents(), [](const UActorComponent* Component)
    {
        return !Component || Component->IsA<USceneComponent>();
    });
    TGuardValue<bool> Guard(bOnlySceneComponents, bSceneOnly);
    LastRebuilt = DirtyGroups.Num();
    for (int32 Id : DirtyGroups)
    {
        auto& Group = CollisionGroups[Id];
        TArray<FBrickRun> Runs;
        for (int32 Index : Group.Members)
        {
            if (IsModuleAlive(Index))
            {
                const auto* Part = OrderedModules[Index];
                const FBox Local = Part->GetStaticMesh()->GetBoundingBox().TransformBy(Part->GetRelativeTransform());
                Runs.Add({FBox(Local.Min.GridSnap(1.0), Local.Max.GridSnap(1.0)), {Index}});
            }
        }
        Group.bDamaged = Runs.Num() != Group.Members.Num();
        for (int32 Axis : {0, 1, 2})
        {
            MergeBrickRuns(Runs, Axis);
        }
        while (Group.Spare.Num() + 1 < Runs.Num())
        {
            auto* Box = NewObject<UBoxComponent>(this);
            Box->SetupAttachment(RootComponent);
            Box->SetCanEverAffectNavigation(false);
            Box->SetGenerateOverlapEvents(false);
            Box->SetCollisionProfileName(TEXT("BlockAll"));
            Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Box->SetNotifyRigidBodyCollision(true);
            Box->OnComponentHit.AddUniqueDynamic(this, &ABTBStructureActor::HandleModuleCollision);
            GroupByBox.Add(Box, Id);
            Group.Spare.Add(Box);
            Box->RegisterComponent();
        }
        for (int32 Slot = 0; Slot < FMath::Max(Group.Active, Runs.Num()); ++Slot)
        {
            auto* Box = Slot ? Group.Spare[Slot - 1] : Group.Box;
            Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            if (Runs.IsValidIndex(Slot))
            {
                const FBox& Shape = Runs[Slot].Bounds;
                Box->SetBoxExtent(Shape.GetExtent(), false);
                Box->SetRelativeLocation(Shape.GetCenter());
                Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            }
        }
        Group.Active = Runs.Num();
    }
    DirtyGroups.Reset();
}

UStaticMeshComponent* ABTBStructureActor::ResolveModuleHit(const FHitResult& Hit) const
{
    const int32* Group = GroupByBox.Find(Hit.GetComponent());
    if (!Group)
    {
        return Cast<UStaticMeshComponent>(Hit.GetComponent());
    }
    // Resolve in actor space so rotated bases do not pick an overlapping world AABB.
    const FVector Point = GetActorTransform().InverseTransformPosition(Hit.ImpactPoint - Hit.ImpactNormal * 0.1);
    double Best = TNumericLimits<double>::Max();
    UStaticMeshComponent* Result = nullptr;
    for (int32 Index : CollisionGroups[*Group].Members)
    {
        if (!IsModuleAlive(Index))
        {
            continue;
        }
        auto* Module = OrderedModules[Index];
        const FBox Bounds = Module->GetStaticMesh()->GetBoundingBox().TransformBy(Module->GetRelativeTransform());
        const double Distance = Bounds.ComputeSquaredDistanceToPoint(Point);
        if (Distance < Best)
        {
            Result = Module;
            Best = Distance;
        }
    }
    return Result;
}

FBox ABTBStructureActor::GetLiveBounds() const
{
    if (!LiveBounds.IsSet())
    {
        LiveBounds = GetComponentsBoundingBox(false);
    }
    return LiveBounds.GetValue();
}
