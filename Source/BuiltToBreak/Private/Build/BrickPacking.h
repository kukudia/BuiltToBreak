// Shared full-face packing for collision boxes and opaque structural cube meshes.
#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"

namespace BTB::Bricks
{
struct FBrickRun
{
    FBox Bounds;
    TArray<int32> Members;
    // Collision runs have no surface constraints. Visual runs retain the source UV period.
    FVector TileCm = FVector::ZeroVector;

    FVector Tiles() const { return Bounds.GetSize() / TileCm; }
};

// Only merge full shared faces. The cap bounds both hit lookup and the cost of opening a hole.
inline void MergeBrickRuns(TArray<FBrickRun>& Runs, int32 Axis)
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
            if (Last.TileCm == Run.TileCm && Last.Members.Num() + Run.Members.Num() <= 64 &&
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

inline void Pack(TArray<FBrickRun>& Runs)
{
    for (int32 Axis : {0, 1, 2})
    {
        MergeBrickRuns(Runs, Axis);
    }
}

inline FTransform CubePose(const FBrickRun& Run)
{
    return FTransform(FQuat::Identity, Run.Bounds.GetCenter(), Run.Bounds.GetSize() / 100.0);
}

// Only the known, centred metre cube can be stretched. Quarter turns permute dimensions; reject oblique boxes.
inline bool AddCube(TArray<FBrickRun>& Runs, const FTransform& Pose, int32 Index)
{
    const FVector Size = Pose.GetScale3D() * 100.0;
    const FVector Half = FBox(-Size * 0.5, Size * 0.5).TransformBy(FTransform(Pose.GetRotation())).GetExtent();
    const FVector Min = Pose.GetLocation() - Half;
    const FVector Max = Pose.GetLocation() + Half;
    if (Size.GetMin() <= 0 || !FMath::IsNearlyEqual(Half.X * Half.Y * Half.Z * 8.0,
        Size.X * Size.Y * Size.Z, Size.X * Size.Y * Size.Z * 1.e-6) ||
        !Min.Equals(Min.GridSnap(1.0), 0.001) || !Max.Equals(Max.GridSnap(1.0), 0.001))
    {
        return false;
    }
    const FBox Bounds(Min.GridSnap(1.0), Max.GridSnap(1.0));
    if (Bounds.GetSize().GetMin() <= 0)
    {
        return false;
    }
    Runs.Add(FBrickRun{Bounds, {Index}, Bounds.GetSize()});
    return true;
}

inline bool IsCube(const UStaticMesh* Mesh)
{
    return Mesh && Mesh->GetPathName() == TEXT("/Engine/BasicShapes/Cube.Cube");
}
}
