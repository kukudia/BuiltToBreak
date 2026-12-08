// Ports Unity's VoxelWorldEdits: capture the delta against the seed baseline and restore it only when the
// format, seed, dimensions and generator fingerprint still match.
#pragma once

#include "CoreMinimal.h"
#include "World/VoxelWorldData.h"

namespace BTB::World
{
struct BTBRUNTIME_API FVoxelCellEdit
{
    FIntVector Cell = FIntVector::ZeroValue;
    uint8 Material = 0;
};

struct BTBRUNTIME_API FVoxelWorldEdits
{
    int32 Version = 1;
    int32 Seed = 0;
    FIntVector Dimensions = FIntVector::ZeroValue;
    FString BaselineFingerprint;
    TArray<FVoxelCellEdit> Edits;

    // Compares the live world against a freshly generated baseline; zero-edit worlds are valid.
    static bool Capture(const FVoxelWorldData& Current, int32 Seed, FVoxelWorldEdits& OutEdits, FString& OutError);

    // Restores into an independent world and never mutates the caller's data on failure.
    bool Restore(FVoxelWorldData& OutWorld, int32 ExpectedSeed, FIntVector ExpectedSize, FString& OutError) const;
};
}
