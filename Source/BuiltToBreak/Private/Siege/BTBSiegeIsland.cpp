// Builds a bounded, flat-centred floating island from the selected base foundation.
#include "Siege/BTBSiegeIsland.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "World/BTBWorldColumnActor.h"

ABTBSiegeIsland::ABTBSiegeIsland()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("VoxelOrigin")));
}

bool ABTBSiegeIsland::Initialize(const FBox& Bounds, int32 Seed, float MinimumWidthCm,
    float EdgeMarginCm, float PreferredCellCm, float DepthCm, UMaterialInterface* Material, float VoidDistanceCm)
{
    constexpr int32 Surface = 28;
    const FVector Size = Bounds.GetSize();
    const FVector2D Span(FMath::Max<double>(MinimumWidthCm, Size.X + EdgeMarginCm * 2.0),
        FMath::Max<double>(MinimumWidthCm, Size.Y + EdgeMarginCm * 2.0));
    BTB::World::FWorldGenerationSettings Settings;
    Settings.CellSizeCm = FMath::Max(PreferredCellCm, FMath::CeilToFloat(FMath::Max(Span.X, Span.Y) / 128.0));
    if (!FMath::IsFinite(Settings.CellSizeCm) || Settings.CellSizeCm <= 0.0f)
    {
        return false;
    }
    Settings.WorldRadiusInChunks = 8;
    const double Cell = Settings.CellSizeCm;
    const FIntPoint HalfCells(FMath::Clamp(FMath::CeilToInt(Span.X / Cell * 0.5), 8, 64),
        FMath::Clamp(FMath::CeilToInt(Span.Y / Cell * 0.5), 8, 64));
    const FVector2D Half(HalfCells.X - 2.0, HalfCells.Y - 2.0);
    // Keep the apron flat well beyond the base foundation: V4 front bays place their approach point
    // 16 m outside the hangar mouth, up to ~10 m past the foundation edge. With only 8 m of flat
    // margin the 2 m rim cells rose under large hulls (Finch/SalvageFinch/Atlas) at the approach,
    // blocking launch and return. 24 m of flat margin covers every approach footprint and leaves a
    // short 4 m ramp before the island edge.
    const FVector2D Plateau(FMath::Min(Half.X - 1.0, (Size.X * 0.5 + 2400.0) / Cell),
        FMath::Min(Half.Y - 1.0, (Size.Y * 0.5 + 2400.0) / Cell));
    const int32 Depth = FMath::Clamp(FMath::RoundToInt(DepthCm / Cell), 2, Surface - 2);
    const BTB::World::FTerrainNoise Noise = BTB::World::FTerrainNoise::FromSeed(Seed);
    Session = MakeUnique<BTB::World::FWorldSession>(Settings, Seed,
        [Half, Plateau, Depth, Noise](FIntPoint Point, int32& Bottom, int32& Top)
        {
            const double X = FMath::Abs(Point.X + 0.5);
            const double Y = FMath::Abs(Point.Y + 0.5);
            const double Edge = FMath::Max((X - Plateau.X) / (Half.X - Plateau.X),
                (Y - Plateau.Y) / (Half.Y - Plateau.Y));
            const double Sample = 0.5 + 0.5 * FMath::PerlinNoise2D(
                FVector2D(Noise.OffsetX + Point.X * 0.13, Noise.OffsetY + Point.Y * 0.13));
            if (Edge > 0.88 + Sample * 0.12)
            {
                return false;
            }
            const double Radial = FMath::Max(X / Half.X, Y / Half.Y);
            const int32 Thickness = FMath::Max(2, FMath::RoundToInt(Depth *
                FMath::Sqrt(FMath::Max(0.0, 1.0 - Radial * Radial)) + Sample * 2.0 - 1.0));
            Top = Surface - 1;
            if (Edge > 0.0)
            {
                Top += FMath::RoundToInt((Sample - 0.5) * FMath::Min(1.0, Edge * 2.0) * 4.0);
            }
            Bottom = FMath::Max(1, Top - Thickness + 1);
            return true;
        });
    FoundationBounds = Bounds;
    const FVector Origin(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z - Surface * Cell);
    SetActorLocation(Origin);
    // The playable surface sits at the base footprint's top, matching the source island bounds.
    Playable.CenterCm = FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z);
    Playable.HalfCm = FVector2D(HalfCells.X * Cell, HalfCells.Y * Cell);
    Playable.VoidDistanceCm = FMath::Max(100.0f, VoidDistanceCm);
    const auto Minimum = Session->WorldToColumn(FVector(-HalfCells.X * Cell, -HalfCells.Y * Cell, 0));
    const auto Maximum = Session->WorldToColumn(FVector(HalfCells.X * Cell - 1, HalfCells.Y * Cell - 1, 0));
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.OverrideLevel = GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for (int32 Y = Minimum.Y; Y <= Maximum.Y; ++Y)
    {
        for (int32 X = Minimum.X; X <= Maximum.X; ++X)
        {
            const FIntVector Coordinate(X, Y, 0);
            const auto& Column = Session->EnsureColumn(Coordinate);
            if (Column.Data.SolidCount == 0)
            {
                continue;
            }
            auto* Actor = GetWorld()->SpawnActor<ABTBWorldColumnActor>(
                Origin + Session->ColumnToWorldOriginCm(Coordinate), FRotator::ZeroRotator, Params);
            if (!Actor)
            {
                return false;
            }
            Actor->SetCoordinate(Coordinate);
            Actor->SetTerrainMaterial(Material);
            Columns.Add(Coordinate, Actor);
        }
    }
    // All neighbors must exist in the data before we build any seam collision.
    for (const auto& Entry : Columns)
    {
        Entry.Value->BuildVoxelMesh(*Session);
    }
    return !Columns.IsEmpty();
}

void ABTBSiegeIsland::EndPlay(EEndPlayReason::Type Reason)
{
    for (const auto& Entry : Columns)
    {
        if (IsValid(Entry.Value))
        {
            Entry.Value->Destroy();
        }
    }
    Columns.Reset();
    Super::EndPlay(Reason);
}

bool ABTBSiegeIsland::SupportsAnchor(const FVector& WorldPoint) const
{
    // The whole flat playable island anchors structures on its surface; the authored base still only
    // occupies its foundation footprint, while detached fixtures/columns can stand on the apron.
    if (!Session || !Playable.IsValid() ||
        FMath::Abs(WorldPoint.X - Playable.CenterCm.X) > Playable.HalfCm.X ||
        FMath::Abs(WorldPoint.Y - Playable.CenterCm.Y) > Playable.HalfCm.Y ||
        !FMath::IsNearlyEqual(WorldPoint.Z, Playable.CenterCm.Z, 25.0))
    {
        return false;
    }
    return Session->GetCell(AnchorCell(WorldPoint)) != 0;
}

FIntVector ABTBSiegeIsland::AnchorCell(const FVector& WorldPoint) const
{
    const FVector Cell = (FVector(WorldPoint.X, WorldPoint.Y, Playable.CenterCm.Z - 5.0) -
        GetActorLocation()) / GetCellSizeCm();
    return FIntVector(FMath::FloorToInt(Cell.X), FMath::FloorToInt(Cell.Y),
        FMath::FloorToInt(Cell.Z));
}

int32 ABTBSiegeIsland::DamageSphere(const FVector& WorldPoint, double RadiusCm, double Energy,
    TArray<FIntVector>* OutRemoved)
{
    if (OutRemoved)
    {
        OutRemoved->Reset();
    }
    if (!Session)
    {
        return 0;
    }
    const FVector Origin = GetActorLocation();
    const double CellSize = GetCellSizeCm();
    TMap<FIntVector, uint8> Previous;
    const auto Removed = Session->DamageSphere(WorldPoint - Origin, RadiusCm, Energy, &Previous);
    TSet<FIntVector> Dirty;
    // Track every crater on the playable island, not only inside the base foundation: meteor or
    // cockpit blasts on the apron must also report NeedsGroundRepair and be restorable. Base support
    // (SupportsAnchor) still only reads the foundation footprint.
    for (const FIntVector& Cell : Removed)
    {
        if (OutRemoved)
        {
            OutRemoved->Add(Cell);
        }
        Dirty.Add(Cell);
        const FVector Center = Origin + (FVector(Cell) + FVector(0.5)) * CellSize;
        if (FMath::Abs(Center.X - Playable.CenterCm.X) <= Playable.HalfCm.X &&
            FMath::Abs(Center.Y - Playable.CenterCm.Y) <= Playable.HalfCm.Y &&
            Center.Z < FoundationBounds.Max.Z)
        {
            DamagedFoundation.Add(Cell, Previous.FindChecked(Cell));
        }
    }
    Rebuild(Dirty);
    return Removed.Num();
}

void ABTBSiegeIsland::RepairGround()
{
    TSet<FIntVector> Restored;
    for (const auto& Entry : DamagedFoundation)
    {
        if (Session->SetCell(Entry.Key, Entry.Value))
        {
            Restored.Add(Entry.Key);
        }
    }
    DamagedFoundation.Reset();
    Rebuild(Restored);
}

void ABTBSiegeIsland::Rebuild(const TSet<FIntVector>& Cells)
{
    TSet<FIntVector> DirtyColumns;
    for (const FIntVector& Cell : Cells)
    {
        for (const FIntVector& Offset : {FIntVector(0, 0, 0), FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
            FIntVector(0, 1, 0), FIntVector(0, -1, 0)})
        {
            DirtyColumns.Add(Session->WorldToColumn((FVector(Cell + Offset) + FVector(0.5)) * GetCellSizeCm()));
        }
    }
    for (const FIntVector& Coordinate : DirtyColumns)
    {
        if (auto* Column = Columns.Find(Coordinate); Column && IsValid(*Column))
        {
            (*Column)->BuildVoxelMesh(*Session);
        }
    }
}
