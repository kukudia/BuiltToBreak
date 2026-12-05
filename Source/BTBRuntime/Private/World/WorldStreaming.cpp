// Streaming session, ring loader and player guard in UE axes (X/Y horizontal, Z height).
#include "World/WorldStreaming.h"

namespace BTB::World
{
namespace
{
int32 FloorDiv(int32 Value, int32 Divisor)
{
    return Value >= 0 ? Value / Divisor : -(((-Value) + Divisor - 1) / Divisor);
}

int32 PositiveModulo(int32 Value, int32 Divisor)
{
    const int32 Remainder = Value % Divisor;
    return Remainder < 0 ? Remainder + Divisor : Remainder;
}

int32 Chebyshev(FIntVector A, FIntVector B)
{
    return FMath::Max(FMath::Abs(A.X - B.X), FMath::Abs(A.Y - B.Y));
}
}

bool FWorldGenerationSettings::Validate(FString& OutError) const
{
    if (CellSizeCm <= 0.0f || !FMath::IsFinite(CellSizeCm))
    {
        OutError = TEXT("World cell size must be positive");
        return false;
    }
    if (ChunkSize < 4 || ChunkSize > 64 || WorldHeight < 16 || WorldHeight > 64)
    {
        OutError = TEXT("World chunk size must be 4..64 and height 16..64");
        return false;
    }
    if (WorldRadiusInChunks < 1 || LoadRadius < 0 || UnloadRadius < LoadRadius)
    {
        OutError = TEXT("World radius must be positive and the unload radius cannot be below the load radius");
        return false;
    }
    if (LoadRadius > WorldRadiusInChunks || UnloadRadius > WorldRadiusInChunks)
    {
        OutError = TEXT("Load/unload radii cannot exceed the world radius");
        return false;
    }
    if (SpawnClearRadius < 0 || SpawnClearanceCm < 0.0f)
    {
        OutError = TEXT("Spawn clearing values cannot be negative");
        return false;
    }
    OutError.Reset();
    return true;
}

FWorldSession::FWorldSession(const FWorldGenerationSettings& InSettings, int32 InSeed, FColumnProfile InProfile,
    FHeightSampler InHeightSampler)
    : Settings(InSettings)
    , Seed(InSeed)
    , Noise(FTerrainNoise::FromSeed(InSeed))
    , Profile(MoveTemp(InProfile))
    , HeightSampler(MoveTemp(InHeightSampler))
{
}

FIntVector FWorldSession::WorldToColumn(const FVector& WorldLocationCm) const
{
    const int32 Span = FMath::RoundToInt(Settings.GetColumnSpanCm());
    return FIntVector(FloorDiv(FMath::FloorToInt(WorldLocationCm.X), Span),
        FloorDiv(FMath::FloorToInt(WorldLocationCm.Y), Span), 0);
}

FVector FWorldSession::ColumnToWorldOriginCm(FIntVector Column) const
{
    const float Span = Settings.GetColumnSpanCm();
    return FVector(Column.X * Span, Column.Y * Span, 0.0f);
}

FIntVector FWorldSession::ColumnToWorldCell(FIntVector Column, FIntVector LocalCell) const
{
    return FIntVector(Column.X * Settings.ChunkSize + LocalCell.X,
        Column.Y * Settings.ChunkSize + LocalCell.Y, LocalCell.Z);
}

bool FWorldSession::IsColumnInBounds(FIntVector Column) const
{
    return FMath::Abs(Column.X) <= Settings.WorldRadiusInChunks && FMath::Abs(Column.Y) <= Settings.WorldRadiusInChunks;
}

FWorldColumn* FWorldSession::FindColumn(FIntVector Column)
{
    return Columns.Find(Column);
}

const FWorldColumn* FWorldSession::FindColumn(FIntVector Column) const
{
    return Columns.Find(Column);
}

FWorldColumn& FWorldSession::EnsureColumn(FIntVector Column)
{
    if (FWorldColumn* Existing = Columns.Find(Column))
    {
        if (Existing->IsGenerated())
        {
            return *Existing;
        }
    }

    FWorldColumn Generated;
    Generated.Coordinate = Column;
    Generated.GenerationSerial = ++NextGenerationSerial;
    FString Error;
    Generated.Data.InitializeEmpty(FIntVector(Settings.ChunkSize, Settings.ChunkSize, Settings.WorldHeight), Error);
    for (int32 LocalY = 0; LocalY < Settings.ChunkSize; ++LocalY)
    {
        for (int32 LocalX = 0; LocalX < Settings.ChunkSize; ++LocalX)
        {
            const int32 WorldX = Column.X * Settings.ChunkSize + LocalX;
            const int32 WorldY = Column.Y * Settings.ChunkSize + LocalY;
            int32 Bottom = 0;
            int32 Height;
            if (Profile)
            {
                if (!Profile(FIntPoint(WorldX, WorldY), Bottom, Height))
                {
                    continue;
                }
            }
            else
            {
                Height = SampleSurfaceCell(WorldX, WorldY);
            }
            for (int32 Z = FMath::Max(0, Bottom); Z <= FMath::Min(Height, Settings.WorldHeight - 1); ++Z)
            {
                Generated.Data.Set(FIntVector(LocalX, LocalY, Z),
                    static_cast<uint8>(Z >= Height - 1 ? EVoxelMaterial::Soil : EVoxelMaterial::Rock));
            }
        }
    }

    FWorldColumn& Result = Columns.Add(Column, MoveTemp(Generated));
    return Result;
}

bool FWorldSession::LoadColumn(FIntVector Column)
{
    if (!IsColumnInBounds(Column))
    {
        return false;
    }

    FWorldColumn& Stored = EnsureColumn(Column);
    if (Stored.bLoaded)
    {
        return false;
    }
    Stored.bLoaded = true;
    Stored.LoadSerial = ++LoadSerial;
    ++LoadedCount;
    ++ColumnVersion;
    return true;
}

bool FWorldSession::UnloadColumn(FIntVector Column)
{
    FWorldColumn* Stored = Columns.Find(Column);
    if (!Stored || !Stored->bLoaded)
    {
        return false;
    }
    Stored->bLoaded = false;
    --LoadedCount;
    ++ColumnVersion;
    return true;
}

bool FWorldSession::HasColumn(FIntVector Column) const
{
    const FWorldColumn* Stored = Columns.Find(Column);
    return Stored && Stored->bLoaded;
}

bool FWorldSession::SetCell(FIntVector WorldCell, uint8 Material)
{
    const FIntVector Column(FloorDiv(WorldCell.X, Settings.ChunkSize), FloorDiv(WorldCell.Y, Settings.ChunkSize), 0);
    if (!IsColumnInBounds(Column))
    {
        return false;
    }

    FWorldColumn& Stored = EnsureColumn(Column);
    const FIntVector Local(PositiveModulo(WorldCell.X, Settings.ChunkSize),
        PositiveModulo(WorldCell.Y, Settings.ChunkSize), WorldCell.Z);
    if (!Stored.Data.Set(Local, Material))
    {
        return false;
    }
    CellDamage.Remove(WorldCell);
    ++ColumnVersion;
    return true;
}

uint8 FWorldSession::GetCell(FIntVector WorldCell) const
{
    const FIntVector Column(FloorDiv(WorldCell.X, Settings.ChunkSize), FloorDiv(WorldCell.Y, Settings.ChunkSize), 0);
    const FWorldColumn* Stored = Columns.Find(Column);
    if (!Stored || !Stored->IsGenerated())
    {
        return 0;
    }
    const FIntVector Local(PositiveModulo(WorldCell.X, Settings.ChunkSize),
        PositiveModulo(WorldCell.Y, Settings.ChunkSize), WorldCell.Z);
    return Stored->Data.Get(Local);
}

TArray<FIntVector> FWorldSession::DamageSphere(const FVector& OriginCm, double RadiusCm, double Energy,
    TMap<FIntVector, uint8>* OutOriginalMaterials)
{
    TArray<FIntVector> Removed;
    if (OriginCm.ContainsNaN() || !FMath::IsFinite(RadiusCm) || !FMath::IsFinite(Energy) ||
        RadiusCm <= 0.0 || Energy <= 0.0)
    {
        return Removed;
    }

    const double CellSize = Settings.CellSizeCm;
    const int32 HalfWidth = Settings.WorldRadiusInChunks * Settings.ChunkSize;
    const FVector WorldMin(-HalfWidth, -HalfWidth, 0);
    const FVector WorldMax(HalfWidth, HalfWidth, Settings.WorldHeight);
    const FVector Min = ((OriginCm - FVector(RadiusCm)) / CellSize).ComponentMax(WorldMin);
    const FVector Max = ((OriginCm + FVector(RadiusCm)) / CellSize).ComponentMin(WorldMax);
    if (Min.X > Max.X || Min.Y > Max.Y || Min.Z > Max.Z)
    {
        return Removed;
    }

    // Sample cell centres in the fixed voxel grid. GetCell avoids generating terrain for an explosion.
    for (int32 Z = FMath::FloorToInt(Min.Z); Z < Settings.WorldHeight && Z <= FMath::FloorToInt(Max.Z); ++Z)
    {
        for (int32 Y = FMath::FloorToInt(Min.Y); Y < HalfWidth && Y <= FMath::FloorToInt(Max.Y); ++Y)
        {
            for (int32 X = FMath::FloorToInt(Min.X); X < HalfWidth && X <= FMath::FloorToInt(Max.X); ++X)
            {
                const FIntVector Cell(X, Y, Z);
                const EVoxelMaterial Material = static_cast<EVoxelMaterial>(GetCell(Cell));
                if (Material == EVoxelMaterial::Air)
                {
                    continue;
                }
                const FVector Center = (FVector(Cell) + FVector(0.5)) * CellSize;
                const double Distance = FVector::Distance(OriginCm, Center);
                if (Distance > RadiusCm)
                {
                    continue;
                }
                const double Hardness = Material == EVoxelMaterial::Soil ? 20.0 :
                    Material == EVoxelMaterial::Rock ? 60.0 : 100.0;
                const double Accumulated = (CellDamage.FindOrAdd(Cell) += Energy * FMath::Max(0.15, 1.0 - Distance / RadiusCm));
                if (Accumulated >= Hardness && SetCell(Cell, static_cast<uint8>(EVoxelMaterial::Air)))
                {
                    Removed.Add(Cell);
                    if (OutOriginalMaterials)
                    {
                        OutOriginalMaterials->Add(Cell, static_cast<uint8>(Material));
                    }
                }
            }
        }
    }
    return Removed;
}

int32 FWorldSession::FindSurface(int32 WorldX, int32 WorldY, uint8& OutMaterial) const
{
    OutMaterial = 0;
    const int32 ChunkSize = Settings.ChunkSize;
    const FWorldColumn* Column = Columns.Find(FIntVector(FloorDiv(WorldX, ChunkSize), FloorDiv(WorldY, ChunkSize), 0));
    if (!Column || !Column->IsGenerated())
    {
        return INDEX_NONE;
    }

    const FVoxelWorldData& Data = Column->Data;
    const int32 LayerSize = Data.Size.X * Data.Size.Y;
    const int32 LocalX = PositiveModulo(WorldX, ChunkSize);
    const int32 LocalY = PositiveModulo(WorldY, ChunkSize);
    int32 Index = (Data.Size.Z - 1) * LayerSize + LocalY * Data.Size.X + LocalX;
    for (int32 Z = Data.Size.Z - 1; Z >= 0; --Z, Index -= LayerSize)
    {
        OutMaterial = Data.Cells[Index];
        if (OutMaterial != 0)
        {
            return Z;
        }
    }
    return INDEX_NONE;
}

float FWorldSession::SampleBaseHeightCm(int32 WorldX, int32 WorldY) const
{
    return (SampleSurfaceCell(WorldX, WorldY) + 1) * Settings.CellSizeCm;
}

int32 FWorldSession::SampleSurfaceCell(int32 WorldX, int32 WorldY) const
{
    return HeightSampler ? HeightSampler(WorldX, WorldY) : Noise.SurfaceHeight(WorldX, WorldY, Settings.WorldHeight);
}

TArray<FIntVector> FWorldSession::GetLoadedColumns() const
{    TArray<FIntVector> Result;
    Result.Reserve(LoadedCount);
    for (const TPair<FIntVector, FWorldColumn>& Pair : Columns)
    {
        if (Pair.Value.bLoaded)
        {
            Result.Add(Pair.Key);
        }
    }
    return Result;
}

FVector FWorldSession::GetSpawnPositionCm() const
{
    const int32 Height = SampleSurfaceCell(0, 0);
    return FVector(0.0f, 0.0f, (Height + 1) * Settings.CellSizeCm + Settings.SpawnClearanceCm);
}

int32 FWorldSession::GetColumnGenerationSerial(FIntVector Column) const
{
    const FWorldColumn* Stored = Columns.Find(Column);
    return Stored ? Stored->GenerationSerial : 0;
}

FBox FWorldSession::GetWorldBoundsCm() const
{
    const float Extent = Settings.WorldRadiusInChunks * Settings.GetColumnSpanCm();
    return FBox(FVector(-Extent, -Extent, -1000000.0f), FVector(Extent, Extent, 1000000.0f));
}

FRegionStreaming::FRegionStreaming(FWorldSession& InSession, const FWorldGenerationSettings& InSettings)
    : Session(InSession)
    , Settings(InSettings)
{
}

bool FRegionStreaming::FindNextColumn(FIntVector FocusColumn, FIntVector& OutColumn) const
{
    for (int32 Ring = 0; Ring <= Settings.LoadRadius; ++Ring)
    {
        for (int32 Y = -Ring; Y <= Ring; ++Y)
        {
            for (int32 X = -Ring; X <= Ring; ++X)
            {
                if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring)
                {
                    continue;
                }

                const FIntVector Candidate = FocusColumn + FIntVector(X, Y, 0);
                if (Session.IsColumnInBounds(Candidate) && !Session.HasColumn(Candidate))
                {
                    OutColumn = Candidate;
                    return true;
                }
            }
        }
    }
    return false;
}

FStreamingStep FRegionStreaming::LoadNext(FIntVector FocusColumn, double NowSeconds)
{
    FStreamingStep Step;
    const int32 Version = Session.GetColumnVersion();
    // A stationary, fully loaded session does not rescan every column every frame.
    if (FocusColumn == LastFocus && ObservedVersion == Version && NowSeconds < NextMaintenanceAt)
    {
        Step.bSkipped = true;
        return Step;
    }
    LastFocus = FocusColumn;

    // Retire distant columns first so a large session never streams in before streaming out.
    for (const FIntVector& Column : Session.GetLoadedColumns())
    {
        if (Chebyshev(Column, FocusColumn) > Settings.UnloadRadius)
        {
            if (Session.UnloadColumn(Column))
            {
                Step.RetiredColumns.Add(Column);
                Step.bRetiredWork = true;
            }
        }
    }

    FIntVector Next;
    if (FindNextColumn(FocusColumn, Next) && Session.LoadColumn(Next))
    {
        Step.LoadedColumn = Next;
        Step.bLoadedWork = true;
    }

    bLoadedWork = Step.bLoadedWork;
    ObservedVersion = Session.GetColumnVersion();
    // Terrain nearest the player wins over restoring far structures in the same ring.
    if (Step.bLoadedWork && Chebyshev(Next, FocusColumn) <= 2)
    {
        NextMaintenanceAt = 0.0;
        return Step;
    }

    NextMaintenanceAt = Step.bLoadedWork ? 0.0 : NowSeconds + 0.2;
    return Step;
}

void FRegionStreaming::Reset()
{
    LastFocus = FIntVector(MAX_int32, MAX_int32, MAX_int32);
    NextMaintenanceAt = 0.0;
    ObservedVersion = -1;
    bLoadedWork = false;
}

FPlayerStreamingGuard::FPlayerStreamingGuard(const FWorldGenerationSettings& InSettings)
    : Settings(InSettings)
{
}

FStreamingGuardOutput FPlayerStreamingGuard::Tick(const FVector& Position, const FVector& Velocity,
    const FVector& LocalExtentsCm, float DeltaSeconds, TFunctionRef<float(const FBox&)> AreaReadiness)
{
    FStreamingGuardOutput Output;
    const FVector Target = bWaiting ? HeldTarget : Position;
    const FVector CurrentVelocity = bWaiting ? HeldVelocity : Velocity;

    const FVector Bounds = FVector(Settings.WorldRadiusInChunks * Settings.GetColumnSpanCm());
    FVector Clamped = Target;
    const float Radius = LocalExtentsCm.Size();
    Clamped.X = FMath::Clamp(Clamped.X, -Bounds.X + Radius, Bounds.X - Radius);
    Clamped.Y = FMath::Clamp(Clamped.Y, -Bounds.Y + Radius, Bounds.Y - Radius);

    // A single physics step must fit inside the bounded load window; only extreme speeds are clipped.
    const float Span = Settings.GetColumnSpanCm();
    const float MaximumStep = FMath::Max(100.0f, Span * (Settings.LoadRadius * 2 - 1) - Radius * 2.0f -
        Settings.CellSizeCm * 4.0f);
    FVector Horizontal(CurrentVelocity.X, CurrentVelocity.Y, 0.0f);
    Horizontal = Horizontal.GetClampedToMaxSize(MaximumStep / FMath::Max(DeltaSeconds, 0.001f));
    const FVector BoundedVelocity(Horizontal.X, Horizontal.Y, CurrentVelocity.Z);

    const FVector Prediction = BoundedVelocity * DeltaSeconds;
    Focus = Clamped + Prediction * 0.5f;

    FBox Predicted = FBox::BuildAABB(Clamped, LocalExtentsCm);
    Predicted += Clamped + Prediction;
    Predicted = Predicted.ExpandBy(Settings.CellSizeCm * 2.0f);
    const float Readiness = FMath::Clamp(AreaReadiness(Predicted), 0.0f, 1.0f);
    Output.Progress = Readiness;
    Output.Focus = Focus;

    if (Readiness < 1.0f)
    {
        if (!bWaiting)
        {
            bWaiting = true;
            HeldTarget = Clamped;
            HeldVelocity = BoundedVelocity;
        }
        Output.Position = LastSafePosition;
        Output.bHold = true;
        return Output;
    }

    if (bWaiting)
    {
        bWaiting = false;
        Output.Position = HeldTarget;
        Output.Velocity = HeldVelocity;
        Output.bTeleport = true;
        LastSafePosition = HeldTarget;
        return Output;
    }

    Output.Position = Clamped;
    Output.Velocity = BoundedVelocity;
    LastSafePosition = Clamped;
    return Output;
}

void FPlayerStreamingGuard::Release()
{
    bWaiting = false;
}
}
