// Ports Unity's VoxelWorldData finite world: deterministic generation, sparse material edits and a baseline
// fingerprint used to reject stale session edits.
#pragma once

#include "CoreMinimal.h"

namespace BTB::World
{
enum class EVoxelMaterial : uint8
{
    Air = 0,
    Soil = 1,
    Rock = 2,
    Metal = 3
};

// Unity generates the same broad/fine height field with two hashed Perlin offsets. The offsets come from the
// seed; the shape is deterministic within UE even though it is not bit-identical to Unity's noise.
struct BTBRUNTIME_API FTerrainNoise
{
    float OffsetX = 0.0f;
    float OffsetZ = 0.0f;

    static FTerrainNoise FromSeed(int32 Seed);
    int32 SurfaceHeight(int32 X, int32 Z, int32 MaximumHeight) const;
};

struct BTBRUNTIME_API FVoxelWorldData
{
    FIntVector Size = FIntVector::ZeroValue;
    TArray<uint8> Cells;
    int32 Revision = 0;
    int32 SolidCount = 0;

    // Empty volumes are used by gameplay edits and tests; generation enforces the authored 16..128 ranges.
    bool InitializeEmpty(FIntVector Dimensions, FString& OutError);
    bool Generate(FIntVector Dimensions, int32 Seed, FString& OutError);
    bool IsValid() const;
    bool Contains(FIntVector Cell) const;
    uint8 Get(FIntVector Cell) const;
    // Returns false for out-of-range cells, materials above Metal, or a no-op write.
    bool Set(FIntVector Cell, uint8 Material);
    void Recount();
    // FNV-1a over the cell array, matching the role of Unity's Fingerprint() for edit compatibility.
    uint32 Fingerprint() const;

    int32 GetCellCount() const { return Cells.Num(); }
};
}
