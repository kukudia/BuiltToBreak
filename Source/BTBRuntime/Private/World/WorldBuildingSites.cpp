// Uses the Unity site and template hashes with the UE world's native terrain heights.
#include "World/WorldBuildingSites.h"

namespace BTB::World
{
namespace
{
constexpr double BlendCm = 600.0;

uint32 Mix(uint32 Value)
{
    Value ^= Value >> 16;
    Value *= 0x7feb352du;
    Value ^= Value >> 15;
    Value *= 0x846ca68bu;
    return Value ^ (Value >> 16);
}
}

FWorldBuildingSites::FWorldBuildingSites(const FWorldGenerationSettings& InSettings,
    TConstArrayView<FWorldBuildingTemplate> Templates)
    : Settings(InSettings), Noise(FTerrainNoise::FromSeed(InSettings.Seed))
{
    double Width = 0;
    for (const auto& Entry : Templates)
    {
        Footprints.Add(Entry.FootprintCm);
        const FVector Size = Entry.FootprintCm.GetSize();
        Width = FMath::Max3(Width, Size.X, Size.Y);
    }
    Spacing = FMath::Max(1, FMath::CeilToInt((Width + BlendCm * 2.0 + Settings.CellSizeCm * 2.0) /
        Settings.GetColumnSpanCm()));
}

TOptional<FWorldBuildingSite> FWorldBuildingSites::Select(FIntPoint Column) const
{
    const int32 Radius = FMath::Max(FMath::Abs(Column.X), FMath::Abs(Column.Y));
    if (Footprints.IsEmpty() || Column.X % Spacing || Column.Y % Spacing ||
        Radius <= Settings.SpawnClearRadius || Radius > Settings.WorldRadiusInChunks)
    {
        return {};
    }
    const uint32 Seed = static_cast<uint32>(Settings.Seed);
    // Unity's horizontal X/Z becomes UE Y/X. Keep the source hash axes and yaw convention.
    const uint32 X = static_cast<uint32>(Column.Y);
    const uint32 Z = static_cast<uint32>(Column.X);
    const uint32 Hash = Mix(Seed ^ (X * 0x9e3779b9u) ^ (Z * 0x85ebca6bu));
    if ((Hash & 0x00ffffffu) / 16777216.0 >= Settings.BuildingChance)
    {
        return {};
    }
    FWorldBuildingSite Site;
    Site.TemplateIndex = Mix(Seed * 73856093u ^ X * 19349663u ^ Z * 83492791u) % Footprints.Num();
    const FBox& Local = Footprints[Site.TemplateIndex];
    const int32 HalfChunk = Settings.ChunkSize / 2;
    const FIntPoint CenterCell = Column * Settings.ChunkSize + FIntPoint(HalfChunk, HalfChunk);
    Site.PlateauCell = Noise.SurfaceHeight(CenterCell.X, CenterCell.Y, Settings.WorldHeight);
    const FVector Center(CenterCell.X * Settings.CellSizeCm, CenterCell.Y * Settings.CellSizeCm,
        (Site.PlateauCell + 1) * Settings.CellSizeCm);
    const FQuat Rotation = FRotator(0, (Hash % 4) * 90.0, 0).Quaternion();
    Site.BuildingToWorld = FTransform(Rotation, Center - Rotation.RotateVector(Local.GetCenter()));
    Site.FootprintCm = Local.TransformBy(Site.BuildingToWorld);
    const double Extent = Settings.WorldRadiusInChunks * Settings.GetColumnSpanCm();
    if (Site.FootprintCm.Min.X < -Extent || Site.FootprintCm.Min.Y < -Extent ||
        Site.FootprintCm.Max.X > Extent || Site.FootprintCm.Max.Y > Extent)
    {
        return {};
    }
    return Site;
}

int32 FWorldBuildingSites::SampleHeight(int32 CellX, int32 CellY) const
{
    const int32 Raw = Noise.SurfaceHeight(CellX, CellY, Settings.WorldHeight);
    if (Footprints.IsEmpty() || Settings.BuildingChance <= 0)
    {
        return Raw;
    }
    const auto Nearest = [this](int32 Cell)
    {
        return FMath::RoundToInt(((Cell + 0.5) / Settings.ChunkSize - 0.5) / Spacing) * Spacing;
    };
    const auto Site = Select(FIntPoint(Nearest(CellX), Nearest(CellY)));
    if (!Site)
    {
        return Raw;
    }
    const FVector2D CellCenter((CellX + 0.5) * Settings.CellSizeCm, (CellY + 0.5) * Settings.CellSizeCm);
    const auto& Bounds = Site->FootprintCm;
    const double HalfCell = Settings.CellSizeCm * 0.5;
    const FVector2D Offset(FMath::Max3(0.0, Bounds.Min.X - CellCenter.X - HalfCell,
        CellCenter.X - Bounds.Max.X - HalfCell), FMath::Max3(0.0, Bounds.Min.Y - CellCenter.Y - HalfCell,
        CellCenter.Y - Bounds.Max.Y - HalfCell));
    return FMath::RoundToInt(FMath::Lerp(static_cast<double>(Site->PlateauCell), static_cast<double>(Raw),
        FMath::SmoothStep(0.0, BlendCm, Offset.Size())));
}
}
