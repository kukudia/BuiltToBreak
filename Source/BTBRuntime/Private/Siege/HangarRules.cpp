// Implements the hangar sizing, shell and deployment rules in pure data.
#include "Siege/HangarRules.h"

namespace BTB::Siege
{
namespace
{
constexpr double HalfSqrtTwo = 0.7071067811865476;

// Unity's Up axis maps to UE Z, so the design quaternion is the cyclic permutation (x,y,z,w) -> (z,x,y,w).
// DesignStore applies the same permutation to authored block rotations.
FQuat UnityToDesign(const FQuat& UnityRotation)
{
    return FQuat(UnityRotation.Z, UnityRotation.X, UnityRotation.Y, UnityRotation.W);
}

FVector UnityToDesignCm(const FVector& UnityMeters)
{
    return FVector(UnityMeters.Z, UnityMeters.X, UnityMeters.Y) * 100.0;
}

struct FUnityPose
{
    FVector PositionM = FVector::ZeroVector;
    FQuat Rotation = FQuat::Identity;
};

// Unity's front-facing tiling: full floor and roof, side walls, then the back wall. No corner tiles are added
// twice and the front stays open.
void AddFrontTiles(int32 Width, int32 Height, int32 Depth, TArray<FUnityPose>& Out)
{
    const FQuat Flat(HalfSqrtTwo, 0.0, 0.0, HalfSqrtTwo);
    const FQuat Side(0.0, HalfSqrtTwo, 0.0, HalfSqrtTwo);

    auto Add = [&Out](double X, double Y, double Z, const FQuat& Rotation)
    {
        FUnityPose Pose;
        Pose.PositionM = FVector(X, Y, Z);
        Pose.Rotation = Rotation;
        Out.Add(Pose);
    };

    for (int32 X = 0; X < Width; X += 2)
    {
        for (int32 Z = 0; Z < Depth; Z += 2)
        {
            const double CenterX = X + 1 - Width * 0.5;
            const double CenterZ = Z + 1 - Depth * 0.5;
            Add(CenterX, -0.5 * Height + 0.5, CenterZ, Flat);
            Add(CenterX, 0.5 * Height - 0.5, CenterZ, Flat);
        }
    }

    for (int32 Y = 0; Y < Height - 2; Y += 2)
    {
        const double Level = Y + 2 - Height * 0.5;
        for (int32 Z = 0; Z < Depth; Z += 2)
        {
            const double CenterZ = Z + 1 - Depth * 0.5;
            Add(-Width * 0.5 + 0.5, Level, CenterZ, Side);
            Add(Width * 0.5 - 0.5, Level, CenterZ, Side);
        }

        for (int32 X = 0; X < Width - 2; X += 2)
        {
            Add(X + 2 - Width * 0.5, Level, -Depth * 0.5 + 0.5, FQuat::Identity);
        }
    }
}
}

int32 EvenHangarSize(int32 Meters)
{
    return FMath::Clamp((Meters + 1) / 2 * 2, 4, 64);
}

FHangarSize FHangarSize::FromDesignGrid(const FIntVector& GridCells)
{
    FHangarSize Size;
    Size.WidthM = GridCells.Y;
    Size.HeightM = GridCells.Z;
    Size.DepthM = GridCells.X;
    return Size;
}

FIntVector FHangarSize::ToDesignGrid() const
{
    return FIntVector(DepthM, WidthM, HeightM);
}

FHangarSize FHangarSize::Even() const
{
    FHangarSize Result;
    Result.WidthM = EvenHangarSize(WidthM);
    Result.HeightM = EvenHangarSize(HeightM);
    Result.DepthM = EvenHangarSize(DepthM);
    return Result;
}

FVector FHangarSize::InnerSizeM() const
{
    return FVector(FMath::Max(1, WidthM - 2), FMath::Max(1, HeightM - 2), FMath::Max(1, DepthM - 2));
}

int32 HangarTileCount(const FHangarSize& SizeM, EHangarEntrance Entrance)
{
    FHangarSize Size = SizeM;
    if (Entrance == EHangarEntrance::Roof)
    {
        Swap(Size.HeightM, Size.DepthM);
    }

    return Size.WidthM * Size.DepthM / 2 + (Size.HeightM - 2) * Size.DepthM / 2 +
        (Size.WidthM - 2) * (Size.HeightM - 2) / 4;
}

TArray<FTransform> HangarShellTiles(const FHangarSize& SizeM, EHangarEntrance Entrance)
{
    TArray<FUnityPose> Poses;
    if (Entrance == EHangarEntrance::Roof)
    {
        // Rotate the same tiling so its open face becomes the roof; front snapshots keep their stable ordering.
        AddFrontTiles(SizeM.WidthM, SizeM.DepthM, SizeM.HeightM, Poses);
        const FQuat Turn(-HalfSqrtTwo, 0.0, 0.0, HalfSqrtTwo);
        for (FUnityPose& Pose : Poses)
        {
            Pose.PositionM = Turn.RotateVector(Pose.PositionM);
            Pose.Rotation = Turn * Pose.Rotation;
        }
    }
    else
    {
        AddFrontTiles(SizeM.WidthM, SizeM.HeightM, SizeM.DepthM, Poses);
    }

    TArray<FTransform> Tiles;
    Tiles.Reserve(Poses.Num());
    for (const FUnityPose& Pose : Poses)
    {
        Tiles.Add(FTransform(UnityToDesign(Pose.Rotation), UnityToDesignCm(Pose.PositionM)));
    }

    return Tiles;
}

int64 HangarShellCost(const FHangarPlacement& Hangar, const FHangarLimits& Limits)
{
    const FHangarSize& Size = Hangar.Size;
    const int64 Area = static_cast<int64>(Size.WidthM) * Size.DepthM * 2 +
        static_cast<int64>(Size.HeightM) * (Size.WidthM + Size.DepthM) * 2;
    const FHangarSize Even = Size.Even();
    const int64 MaterialCost = static_cast<int64>(HangarTileCount(Even, Hangar.Entrance)) * 4 *
        FMath::Max(1, Limits.MetalCoinsPerCell);
    return MaterialCost + Area * FMath::Max(1, Limits.ShellCoinsPerSquareMetre);
}

bool ValidateHangars(TConstArrayView<FHangarPlacement> Hangars, const FHangarLimits& Limits, FString& OutReason)
{
    int32 Count = 0;
    for (const FHangarPlacement& Hangar : Hangars)
    {
        ++Count;
        if (Hangar.Entrance != EHangarEntrance::Front && Hangar.Entrance != EHangarEntrance::Roof)
        {
            OutReason = TEXT("Unsupported hangar entrance direction.");
            return false;
        }

        // Upright is enforced against the authored rotation rather than the rounded even size.
        const double UpDot = FVector::DotProduct(Hangar.Rotation.RotateVector(FVector::UpVector), FVector::UpVector);
        if (UpDot < 0.999 || Hangar.Size.WidthM < 3 || Hangar.Size.HeightM < 2 || Hangar.Size.DepthM < 3)
        {
            OutReason = TEXT("Hangars must remain upright and contain positive clear space.");
            return false;
        }
    }

    const int32 Maximum = FMath::Clamp(Limits.MaximumCount, 1, 6);
    OutReason = Count > Maximum
        ? FString::Printf(TEXT("A base supports at most %d hangars."), Maximum)
        : FString();
    return Count <= Maximum;
}

bool HangarFitsBlueprint(const FHangarSize& SizeM, const FVector& BlueprintSizeCm)
{
    const FVector Inner = SizeM.InnerSizeM();
    // Blueprint bounds are UE axes (X=depth, Y=width, Z=height); the inner size is width/height/depth.
    const double WidthCm = BlueprintSizeCm.Y;
    const double HeightCm = BlueprintSizeCm.Z;
    const double DepthCm = BlueprintSizeCm.X;
    if (WidthCm <= 0.0 || HeightCm <= 0.0 || DepthCm <= 0.0)
    {
        return false;
    }

    const double ToleranceCm = 0.1;
    return WidthCm <= Inner.X * 100.0 + ToleranceCm && HeightCm <= Inner.Y * 100.0 + ToleranceCm &&
        DepthCm <= Inner.Z * 100.0 + ToleranceCm;
}

FTransform GetHangarDockTransform(const FTransform& HangarTransform, const FHangarSize& SizeM,
    const FBox& BlueprintBoundsCm)
{
    // Unity local offset (-center.x, -innerHeight/2 - min.y, -center.z) becomes, in UE axes,
    // (-center.X, -center.Y, -innerHeight/2 - min.Z).
    const double InnerHeightCm = SizeM.InnerSizeM().Y * 100.0;
    const FVector LocalCm(
        -BlueprintBoundsCm.GetCenter().X,
        -BlueprintBoundsCm.GetCenter().Y,
        -InnerHeightCm * 0.5 - BlueprintBoundsCm.Min.Z);
    return FTransform(HangarTransform.GetRotation(), HangarTransform.TransformPosition(LocalCm));
}

int32 FindDeploymentSlot(TConstArrayView<FDeploymentSlotState> Slots, const FVector& BlueprintSizeCm,
    int32 RequestedSlot, FString& OutReason)
{
    if (RequestedSlot < INDEX_NONE || RequestedSlot >= Slots.Num())
    {
        OutReason = TEXT("Unknown deployment position.");
        return INDEX_NONE;
    }

    bool bFoundFreeBay = false;
    FString FirstObstruction;
    for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
    {
        if (RequestedSlot >= 0 && RequestedSlot != Slot)
        {
            continue;
        }

        if (Slots[Slot].bOccupied)
        {
            continue;
        }

        bFoundFreeBay = true;
        const bool bUsable = !Slots[Slot].bHasHangar ||
            (Slots[Slot].bOperational && HangarFitsBlueprint(Slots[Slot].HangarSizeM, BlueprintSizeCm));
        if (!bUsable)
        {
            if (FirstObstruction.IsEmpty())
            {
                FirstObstruction = TEXT("Blueprint exceeds the hangar clear size or the hangar is destroyed.");
            }

            continue;
        }

        OutReason.Reset();
        return Slot;
    }

    OutReason = bFoundFreeBay
        ? (FirstObstruction.IsEmpty() ? TEXT("The selected deployment area is blocked.") : FirstObstruction)
        : TEXT("The deployment position is occupied.");
    return INDEX_NONE;
}
}
