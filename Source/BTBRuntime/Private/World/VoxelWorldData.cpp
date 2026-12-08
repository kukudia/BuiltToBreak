// Deterministic finite voxel world generation and edits in UE axes (X/Y horizontal, Z height).
#include "World/VoxelWorldData.h"

namespace BTB::World
{
FTerrainNoise FTerrainNoise::FromSeed(int32 Seed)
{
    FRandomStream Random(Seed);
    FTerrainNoise Noise;
    Noise.OffsetX = static_cast<float>(Random.RandRange(100, 9999));
    Noise.OffsetY = static_cast<float>(Random.RandRange(100, 9999));
    return Noise;
}

int32 FTerrainNoise::SurfaceHeight(int32 X, int32 Y, int32 MaximumHeight) const
{
    // Unity's Mathf.PerlinNoise is 0..1; UE's PerlinNoise2D is approximately -1..1.
    const float Broad = 0.5f * (1.0f + FMath::PerlinNoise2D(FVector2D(OffsetX + X * 0.045f, OffsetY + Y * 0.045f)));
    const float Fine = 0.5f * (1.0f + FMath::PerlinNoise2D(FVector2D(OffsetX + X * 0.16f, OffsetY + Y * 0.16f)));
    const int32 Upper = FMath::Max(2, MaximumHeight - 7);
    return FMath::Clamp(3 + FMath::RoundToInt(Broad * 9.0f + Fine * 2.0f), 2, Upper);
}

bool FVoxelWorldData::InitializeEmpty(FIntVector Dimensions, FString& OutError)
{
    if (Dimensions.X < 1 || Dimensions.Y < 1 || Dimensions.Z < 1 || Dimensions.X > 128 || Dimensions.Y > 128 ||
        Dimensions.Z > 64)
    {
        OutError = TEXT("Voxel world dimensions must be 1..128 by 1..128 by 1..64 (X, Y, height)");
        return false;
    }

    Size = Dimensions;
    Cells.Reset();
    Cells.SetNumZeroed(Size.X * Size.Y * Size.Z);
    SolidCount = 0;
    ++Revision;
    OutError.Reset();
    return true;
}

bool FVoxelWorldData::Generate(FIntVector Dimensions, int32 Seed, FString& OutError)
{
    if (Dimensions.X < 16 || Dimensions.Y < 16 || Dimensions.Z < 16 || Dimensions.X > 128 ||
        Dimensions.Y > 128 || Dimensions.Z > 64)
    {
        OutError = TEXT("Voxel world dimensions must be 16..128 by 16..128 by 16..64 (X, Y, height)");
        return false;
    }

    InitializeEmpty(Dimensions, OutError);
    const FTerrainNoise Noise = FTerrainNoise::FromSeed(Seed);
    FRandomStream Random(Seed);
    for (int32 Y = 0; Y < Size.Y; ++Y)
    {
        for (int32 X = 0; X < Size.X; ++X)
        {
            const int32 Height = Noise.SurfaceHeight(X, Y, Size.Z);
            for (int32 Z = 0; Z <= Height; ++Z)
            {
                Set(FIntVector(X, Y, Z), static_cast<uint8>(Z >= Height - 1 ? EVoxelMaterial::Soil : EVoxelMaterial::Rock));
            }
        }
    }

    // Sparse ruins act as landmarks without one object per voxel.
    for (int32 Ruin = 0; Ruin < 6; ++Ruin)
    {
        const int32 CenterX = Random.RandRange(6, Size.X - 7);
        const int32 CenterY = Random.RandRange(6, Size.Y - 7);
        int32 Ground = Size.Z - 1;
        while (Ground > 0 && Get(FIntVector(CenterX, CenterY, Ground)) == 0)
        {
            --Ground;
        }

        const int32 Top = FMath::Min(Size.Z, Ground + 7);
        for (int32 Z = Ground + 1; Z < Top; ++Z)
        {
            for (int32 X = CenterX - 3; X <= CenterX + 3; ++X)
            {
                for (int32 Y = CenterY - 3; Y <= CenterY + 3; ++Y)
                {
                    const bool bWall = X == CenterX - 3 || X == CenterX + 3 || Y == CenterY - 3 || Y == CenterY + 3;
                    const bool bDoorway = Y == CenterY - 3 && FMath::Abs(X - CenterX) <= 1 && Z < Ground + 4;
                    if (bWall && !bDoorway && (Z < Ground + 5 || Random.FRand() > 0.4f))
                    {
                        Set(FIntVector(X, Y, Z), static_cast<uint8>(EVoxelMaterial::Metal));
                    }
                }
            }
        }
    }

    Recount();
    OutError.Reset();
    return true;
}

bool FVoxelWorldData::IsValid() const
{
    return Cells.Num() > 0 && Size.X > 0 && Size.Y > 0 && Size.Z > 0 &&
        Cells.Num() == Size.X * Size.Y * Size.Z;
}

bool FVoxelWorldData::Contains(FIntVector Cell) const
{
    return Cell.X >= 0 && Cell.Y >= 0 && Cell.Z >= 0 && Cell.X < Size.X && Cell.Y < Size.Y && Cell.Z < Size.Z;
}

uint8 FVoxelWorldData::Get(FIntVector Cell) const
{
    if (!Contains(Cell))
    {
        return 0;
    }
    return Cells[(Cell.Z * Size.Y + Cell.Y) * Size.X + Cell.X];
}

bool FVoxelWorldData::Set(FIntVector Cell, uint8 Material)
{
    if (!Contains(Cell) || Material > static_cast<uint8>(EVoxelMaterial::Metal))
    {
        return false;
    }

    const int32 Index = (Cell.Z * Size.Y + Cell.Y) * Size.X + Cell.X;
    const uint8 Previous = Cells[Index];
    if (Previous == Material)
    {
        return false;
    }

    Cells[Index] = Material;
    SolidCount += (Material == 0 ? 0 : 1) - (Previous == 0 ? 0 : 1);
    ++Revision;
    return true;
}

void FVoxelWorldData::Recount()
{
    SolidCount = 0;
    for (uint8 Value : Cells)
    {
        if (Value != 0)
        {
            ++SolidCount;
        }
    }
}

uint32 FVoxelWorldData::Fingerprint() const
{
    uint32 Hash = 2166136261u;
    for (uint8 Value : Cells)
    {
        Hash = (Hash ^ Value) * 16777619u;
    }
    return Hash;
}
}
