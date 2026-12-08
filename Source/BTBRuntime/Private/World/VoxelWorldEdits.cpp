// Voxel edit capture and validated restore.
#include "World/VoxelWorldEdits.h"

namespace BTB::World
{
namespace
{
FString FingerprintText(uint32 Fingerprint)
{
    return FString::Printf(TEXT("%08X"), Fingerprint);
}
}

bool FVoxelWorldEdits::Capture(const FVoxelWorldData& Current, int32 Seed, FVoxelWorldEdits& OutEdits,
    FString& OutError)
{
    if (!Current.IsValid())
    {
        OutError = TEXT("Cannot capture edits from an invalid voxel world");
        return false;
    }

    FVoxelWorldData Baseline;
    if (!Baseline.Generate(Current.Size, Seed, OutError))
    {
        return false;
    }

    FVoxelWorldEdits Candidate;
    Candidate.Seed = Seed;
    Candidate.Dimensions = Current.Size;
    Candidate.BaselineFingerprint = FingerprintText(Baseline.Fingerprint());
    for (int32 Z = 0; Z < Current.Size.Z; ++Z)
    {
        for (int32 Y = 0; Y < Current.Size.Y; ++Y)
        {
            for (int32 X = 0; X < Current.Size.X; ++X)
            {
                const FIntVector Cell(X, Y, Z);
                if (Current.Get(Cell) != Baseline.Get(Cell))
                {
                    Candidate.Edits.Add({Cell, Current.Get(Cell)});
                }
            }
        }
    }

    OutEdits = MoveTemp(Candidate);
    OutError.Reset();
    return true;
}

bool FVoxelWorldEdits::Restore(FVoxelWorldData& OutWorld, int32 ExpectedSeed, FIntVector ExpectedSize,
    FString& OutError) const
{
    if (Version != 1 || Seed != ExpectedSeed || Dimensions != ExpectedSize)
    {
        OutError = TEXT("World edit format or seed/dimensions do not match this world");
        return false;
    }

    FVoxelWorldData Restored;
    if (!Restored.Generate(Dimensions, Seed, OutError))
    {
        return false;
    }
    if (FingerprintText(Restored.Fingerprint()) != BaselineFingerprint ||
        Edits.Num() > Dimensions.X * Dimensions.Y * Dimensions.Z)
    {
        OutError = TEXT("World generator changed or the edit count is invalid");
        return false;
    }

    TSet<FIntVector> Visited;
    Visited.Reserve(Edits.Num());
    for (const FVoxelCellEdit& Edit : Edits)
    {
        if (!Restored.Contains(Edit.Cell) || Edit.Material > static_cast<uint8>(EVoxelMaterial::Metal) ||
            Visited.Contains(Edit.Cell))
        {
            OutError = TEXT("World edit contains an invalid or duplicate cell");
            return false;
        }
        Visited.Add(Edit.Cell);
        Restored.Set(Edit.Cell, Edit.Material);
    }

    OutWorld = MoveTemp(Restored);
    OutError.Reset();
    return true;
}
}
