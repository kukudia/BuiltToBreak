// Heightfield meshing for one streamed column. Vertices are column-local; the actor sits at the column origin.
#include "World/BTBWorldColumnActor.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "World/WorldStreaming.h"

namespace
{
FLinearColor MaterialColor(uint8 Material)
{
    switch (static_cast<BTB::World::EVoxelMaterial>(Material))
    {
    case BTB::World::EVoxelMaterial::Soil:
        return FLinearColor(0.20f, 0.30f, 0.14f);
    case BTB::World::EVoxelMaterial::Rock:
        return FLinearColor(0.30f, 0.31f, 0.34f);
    case BTB::World::EVoxelMaterial::Metal:
        return FLinearColor(0.22f, 0.30f, 0.42f);
    default:
        return FLinearColor(0.1f, 0.1f, 0.1f);
    }
}
}

ABTBWorldColumnActor::ABTBWorldColumnActor()
{
    PrimaryActorTick.bCanEverTick = false;
    Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Terrain"));
    SetRootComponent(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Mesh->SetCollisionObjectType(ECC_WorldStatic);
    Mesh->SetCollisionResponseToAllChannels(ECR_Block);
    Mesh->bUseComplexAsSimpleCollision = true;
    Mesh->SetCastShadow(true);
    if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
    {
        Material = UMaterialInstanceDynamic::Create(Base, this);
        Mesh->SetMaterial(0, Material);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("BTBWorldColumn: BasicShapeMaterial failed to load"));
    }
}

void ABTBWorldColumnActor::BuildMesh(BTB::World::FWorldSession& Session,
    const BTB::World::FWorldGenerationSettings& Settings)
{
    const int32 Chunk = Settings.ChunkSize;
    const float Cell = Settings.CellSizeCm;
    const int32 Dim = Chunk + 2;

    // Cache surface heights and materials for the column plus a one-cell border so seams line up.
    TArray<int32> Heights;
    TArray<uint8> SurfaceMaterials;
    Heights.SetNumZeroed(Dim * Dim);
    SurfaceMaterials.SetNumZeroed(Dim * Dim);
    for (int32 BorderY = -1; BorderY <= Chunk; ++BorderY)
    {
        for (int32 BorderX = -1; BorderX <= Chunk; ++BorderX)
        {
            const FIntVector WorldCell = Session.ColumnToWorldCell(Coordinate, FIntVector(BorderX, BorderY, 0));
            int32 Height = INDEX_NONE;
            uint8 SurfaceMaterial = 0;
            for (int32 Z = Settings.WorldHeight - 1; Z >= 0; --Z)
            {
                const uint8 Value = Session.GetCell(FIntVector(WorldCell.X, WorldCell.Y, Z));
                if (Value != 0)
                {
                    Height = Z;
                    SurfaceMaterial = Value;
                    break;
                }
            }
            const int32 Index = (BorderY + 1) * Dim + (BorderX + 1);
            Heights[Index] = Height;
            SurfaceMaterials[Index] = SurfaceMaterial;
        }
    }

    TArray<FVector> Vertices;
    TArray<int32> Triangles;
    TArray<FVector> Normals;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Colors;
    TArray<FProcMeshTangent> Tangents;
    Vertices.Reserve(Chunk * Chunk * 20);
    Triangles.Reserve(Chunk * Chunk * 30);

    auto AddQuad = [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D,
        const FVector& Normal, const FLinearColor& Color, const FVector2D& UA, const FVector2D& UB,
        const FVector2D& UC, const FVector2D& UD)
    {
        const int32 Base = Vertices.Num();
        Vertices.Add(A);
        Vertices.Add(B);
        Vertices.Add(C);
        Vertices.Add(D);
        Normals.Add(Normal);
        Normals.Add(Normal);
        Normals.Add(Normal);
        Normals.Add(Normal);
        UVs.Add(UA);
        UVs.Add(UB);
        UVs.Add(UC);
        UVs.Add(UD);
        Colors.Add(Color);
        Colors.Add(Color);
        Colors.Add(Color);
        Colors.Add(Color);
        Tangents.Add(FProcMeshTangent(1.0f, 0.0f, 0.0f));
        Tangents.Add(FProcMeshTangent(1.0f, 0.0f, 0.0f));
        Tangents.Add(FProcMeshTangent(1.0f, 0.0f, 0.0f));
        Tangents.Add(FProcMeshTangent(1.0f, 0.0f, 0.0f));
        Triangles.Add(Base + 0);
        Triangles.Add(Base + 1);
        Triangles.Add(Base + 2);
        Triangles.Add(Base + 0);
        Triangles.Add(Base + 2);
        Triangles.Add(Base + 3);
    };

    auto AddSide = [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D,
        const FVector& Normal, const FLinearColor& Color)
    {
        // Voxel side faces can meet the camera from either side; emit both windings so backface culling never
        // reveals the sky through a wall. The visible copy still carries the authored outward normal.
        AddQuad(A, B, C, D, Normal, Color, FVector2D(0.0f, 0.0f), FVector2D(0.0f, 1.0f),
            FVector2D(1.0f, 1.0f), FVector2D(1.0f, 0.0f));
        AddQuad(A, D, C, B, Normal, Color, FVector2D(0.0f, 0.0f), FVector2D(0.0f, 1.0f),
            FVector2D(1.0f, 1.0f), FVector2D(1.0f, 0.0f));
    };

    auto HeightAt = [&](int32 BorderX, int32 BorderY)
    {
        return Heights[(BorderY + 1) * Dim + (BorderX + 1)];
    };
    auto MaterialAt = [&](int32 BorderX, int32 BorderY)
    {
        return SurfaceMaterials[(BorderY + 1) * Dim + (BorderX + 1)];
    };

    for (int32 Y = 0; Y < Chunk; ++Y)
    {
        for (int32 X = 0; X < Chunk; ++X)
        {
            const int32 Top = HeightAt(X, Y);
            if (Top < 0)
            {
                continue;
            }

            const float X0 = X * Cell;
            const float X1 = (X + 1) * Cell;
            const float Y0 = Y * Cell;
            const float Y1 = (Y + 1) * Cell;
            const float ZTop = (Top + 1) * Cell;
            const FLinearColor Color = MaterialColor(MaterialAt(X, Y));

            AddQuad(FVector(X0, Y0, ZTop), FVector(X0, Y1, ZTop), FVector(X1, Y1, ZTop), FVector(X1, Y0, ZTop),
                FVector(0.0f, 0.0f, 1.0f), Color, FVector2D(0.0f, 0.0f), FVector2D(0.0f, 1.0f),
                FVector2D(1.0f, 1.0f), FVector2D(1.0f, 0.0f));

            const float NeighborTopX0 = HeightAt(X - 1, Y);
            if (NeighborTopX0 < Top)
            {
                const float Bottom = (FMath::Max(0, NeighborTopX0) + 1) * Cell;
                AddSide(FVector(X0, Y0, ZTop), FVector(X0, Y0, Bottom), FVector(X0, Y1, Bottom),
                    FVector(X0, Y1, ZTop), FVector(-1.0f, 0.0f, 0.0f), Color);
            }
            const float NeighborTopX1 = HeightAt(X + 1, Y);
            if (NeighborTopX1 < Top)
            {
                const float Bottom = (FMath::Max(0, NeighborTopX1) + 1) * Cell;
                AddSide(FVector(X1, Y0, ZTop), FVector(X1, Y1, ZTop), FVector(X1, Y1, Bottom),
                    FVector(X1, Y0, Bottom), FVector(1.0f, 0.0f, 0.0f), Color);
            }
            const float NeighborTopY0 = HeightAt(X, Y - 1);
            if (NeighborTopY0 < Top)
            {
                const float Bottom = (FMath::Max(0, NeighborTopY0) + 1) * Cell;
                AddSide(FVector(X0, Y0, ZTop), FVector(X0, Y0, Bottom), FVector(X1, Y0, Bottom),
                    FVector(X1, Y0, ZTop), FVector(0.0f, -1.0f, 0.0f), Color);
            }
            const float NeighborTopY1 = HeightAt(X, Y + 1);
            if (NeighborTopY1 < Top)
            {
                const float Bottom = (FMath::Max(0, NeighborTopY1) + 1) * Cell;
                AddSide(FVector(X0, Y1, ZTop), FVector(X1, Y1, ZTop), FVector(X1, Y1, Bottom),
                    FVector(X0, Y1, Bottom), FVector(0.0f, 1.0f, 0.0f), Color);
            }
        }
    }

    Mesh->ClearAllMeshSections();
    if (Vertices.Num() > 0)
    {
        Mesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colors, Tangents, true);
    }

    FLinearColor Average = FLinearColor::Black;
    int32 ColorSamples = 0;
    for (int32 Y = 0; Y < Chunk; ++Y)
    {
        for (int32 X = 0; X < Chunk; ++X)
        {
            if (HeightAt(X, Y) >= 0)
            {
                Average += MaterialColor(MaterialAt(X, Y));
                ++ColorSamples;
            }
        }
    }
    if (ColorSamples > 0)
    {
        Average /= static_cast<float>(ColorSamples);
    }
    if (Material)
    {
        Material->SetVectorParameterValue(TEXT("Color"), Average);
    }
}
