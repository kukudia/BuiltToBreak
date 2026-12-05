// Ports Unity's streaming world session in UE axes: X/Y are horizontal and Z is height. The session keeps every
// generated column, so an edit survives an unload/reload inside the same run; leaving the session drops the map.
#pragma once

#include "CoreMinimal.h"
#include "World/VoxelWorldData.h"

namespace BTB::World
{
// Mirrors Assets/World/WorldGeneration.asset with meters converted to UE centimeters.
struct BTBRUNTIME_API FWorldGenerationSettings
{
    int32 Seed = 14721;
    bool bRandomizeSeed = true;
    float CellSizeCm = 200.0f;
    int32 ChunkSize = 16;
    int32 WorldHeight = 32;
    int32 WorldRadiusInChunks = 64;
    int32 LoadRadius = 6;
    int32 UnloadRadius = 8;
    float BuildingChance = 0.2f;
    int32 SpawnClearRadius = 1;
    float SpawnClearanceCm = 600.0f;
    float ViewDistanceCm = 60000.0f;
    float LoadingFrameBudgetMilliseconds = 2.0f;

    bool Validate(FString& OutError) const;
    float GetColumnSpanCm() const { return ChunkSize * CellSizeCm; }
};

struct BTBRUNTIME_API FWorldColumn
{
    FIntVector Coordinate = FIntVector::ZeroValue;
    FVoxelWorldData Data;
    bool bLoaded = false;
    int32 LoadSerial = 0;
    // Assigned once when the column is first generated; reused by every later load.
    int32 GenerationSerial = 0;

    bool IsGenerated() const { return Data.IsValid(); }
};

// Owns every generated column for the session, including unloaded ones. That retention is what makes an edit
// survive an unload/reload inside the same run; leaving the session drops the map.
class BTBRUNTIME_API FWorldSession
{
public:
    // Optional finite generator returns the first and last solid layers, or false for air.
    using FColumnProfile = TFunction<bool(FIntPoint, int32&, int32&)>;
    using FHeightSampler = TFunction<int32(int32, int32)>;
    FWorldSession(const FWorldGenerationSettings& InSettings, int32 InSeed, FColumnProfile InProfile = {},
        FHeightSampler InHeightSampler = {});

    const FWorldGenerationSettings& GetSettings() const { return Settings; }
    int32 GetSeed() const { return Seed; }

    FIntVector WorldToColumn(const FVector& WorldLocationCm) const;
    FVector ColumnToWorldOriginCm(FIntVector Column) const;
    FIntVector ColumnToWorldCell(FIntVector Column, FIntVector LocalCell) const;
    bool IsColumnInBounds(FIntVector Column) const;

    // Generates on first use. Loaded state is independent of generation.
    FWorldColumn* FindColumn(FIntVector Column);
    const FWorldColumn* FindColumn(FIntVector Column) const;
    FWorldColumn& EnsureColumn(FIntVector Column);

    bool LoadColumn(FIntVector Column);
    bool UnloadColumn(FIntVector Column);
    bool HasColumn(FIntVector Column) const;

    bool SetCell(FIntVector WorldCell, uint8 Material);
    uint8 GetCell(FIntVector WorldCell) const;
    // Accumulates source blast energy on generated terrain and returns the removed cells.
    TArray<FIntVector> DamageSphere(const FVector& OriginCm, double RadiusCm, double Energy,
        TMap<FIntVector, uint8>* OutOriginalMaterials = nullptr);
    // Resolves the owning column once for a vertical scan, including retained unloaded terrain.
    int32 FindSurface(int32 WorldX, int32 WorldY, uint8& OutMaterial) const;
    // Unedited terrain for the distant visual mesh. This query neither generates nor loads a column.
    float SampleBaseHeightCm(int32 WorldX, int32 WorldY) const;

    TArray<FIntVector> GetLoadedColumns() const;
    int32 GetLoadedColumnCount() const { return LoadedCount; }
    int32 GetGeneratedColumnCount() const { return Columns.Num(); }
    int32 GetColumnVersion() const { return ColumnVersion; }
    int32 GetLoadSerial() const { return LoadSerial; }
    // 0 when the column has never been generated, otherwise the one-time generation serial.
    int32 GetColumnGenerationSerial(FIntVector Column) const;

    FVector GetSpawnPositionCm() const;
    FBox GetWorldBoundsCm() const;

private:
    int32 SampleSurfaceCell(int32 WorldX, int32 WorldY) const;
    TMap<FIntVector, FWorldColumn> Columns;
    TMap<FIntVector, double> CellDamage;
    FWorldGenerationSettings Settings;
    int32 Seed = 0;
    FTerrainNoise Noise;
    FColumnProfile Profile;
    FHeightSampler HeightSampler;
    int32 LoadedCount = 0;
    int32 ColumnVersion = 0;
    int32 LoadSerial = 0;
    int32 NextGenerationSerial = 0;
};

// The per-frame streaming step. It retires distant columns first, then loads the next ring column nearest the
// focus, matching the source order (terrain before structures).
struct BTBRUNTIME_API FStreamingStep
{
    bool bSkipped = false;
    bool bRetiredWork = false;
    bool bLoadedWork = false;
    TArray<FIntVector> RetiredColumns;
    FIntVector LoadedColumn = FIntVector::ZeroValue;
};

class BTBRUNTIME_API FRegionStreaming
{
public:
    FRegionStreaming(FWorldSession& InSession, const FWorldGenerationSettings& InSettings);

    FStreamingStep LoadNext(FIntVector FocusColumn, double NowSeconds);
    bool GetLoadedWork() const { return bLoadedWork; }
    void Reset();

private:
    bool FindNextColumn(FIntVector FocusColumn, FIntVector& OutColumn) const;

    FWorldSession& Session;
    FWorldGenerationSettings Settings;
    FIntVector LastFocus = FIntVector(MAX_int32, MAX_int32, MAX_int32);
    double NextMaintenanceAt = 0.0;
    int32 ObservedVersion = -1;
    bool bLoadedWork = false;
};

// Ports WorldPlayerStreamingGuard: clamps the player footprint into the world and holds the body at the last
// safe pose until every column under its predicted bounds is loaded. Release restores the captured velocity.
struct BTBRUNTIME_API FStreamingGuardOutput
{
    FVector Position = FVector::ZeroVector;
    FVector Velocity = FVector::ZeroVector;
    bool bHold = false;
    bool bTeleport = false;
    FVector Focus = FVector::ZeroVector;
    float Progress = 1.0f;
};

class BTBRUNTIME_API FPlayerStreamingGuard
{
public:
    explicit FPlayerStreamingGuard(const FWorldGenerationSettings& InSettings);

    // AreaReadiness returns 0..1 for the fraction of columns loaded under the predicted bounds.
    FStreamingGuardOutput Tick(const FVector& Position, const FVector& Velocity, const FVector& LocalExtentsCm,
        float DeltaSeconds, TFunctionRef<float(const FBox&)> AreaReadiness);

    // Cancels a hold without teleporting; the held velocity is available for the caller to restore.
    void Release();
    bool IsWaiting() const { return bWaiting; }
    const FVector& GetHeldTarget() const { return HeldTarget; }
    const FVector& GetHeldVelocity() const { return HeldVelocity; }
    const FVector& GetLastSafePosition() const { return LastSafePosition; }

private:
    FWorldGenerationSettings Settings;
    bool bWaiting = false;
    FVector HeldTarget = FVector::ZeroVector;
    FVector HeldVelocity = FVector::ZeroVector;
    FVector LastSafePosition = FVector::ZeroVector;
    FVector Focus = FVector::ZeroVector;
};
}
