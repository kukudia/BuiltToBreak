// Shared projected handle geometry for workshop drawing and cursor picking.
#pragma once

#include "Build/BuildGrid.h"

namespace BTB::Build::AxisHandles
{
inline constexpr int32 Segments = 24;

inline FVector Axis(int32 Index)
{
    FVector Result = FVector::ZeroVector;
    Result[Index] = 1.0;
    return Result;
}

inline FVector Point(const FPlacedBlock& Block, const FVector& Extent, bool bRing, int32 Index, int32 Step)
{
    if (!bRing)
    {
        return Block.CenterCm + Axis(Index) * (Extent[Index] + (Step == 0 ? 16.0 : 125.0));
    }
    const double Angle = 2.0 * PI * Step / Segments;
    return Block.CenterCm + (Extent.Size() + 55.0) *
        (Axis((Index + 1) % 3) * FMath::Cos(Angle) + Axis((Index + 2) % 3) * FMath::Sin(Angle));
}

inline bool Intersect(const FVector& Origin, const FVector& Direction, const FVector& Center,
    const FVector& Normal, FVector& OutPoint)
{
    const double Denominator = Direction | Normal;
    if (FMath::Abs(Denominator) < 0.015)
    {
        return false;
    }
    const double Distance = ((Center - Origin) | Normal) / Denominator;
    if (Distance <= 0.0)
    {
        return false;
    }
    OutPoint = Origin + Direction * Distance;
    return true;
}
}
