// Heightfield meshing for one streamed column. Vertices are column-local; the actor sits at the column origin.
#include "World/BTBWorldColumnActor.h"

#include "Materials/MaterialInterface.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProceduralMeshComponent.h"
#include "World/WorldStreaming.h"

namespace
{
FLinearColor MaterialColor(uint8 Material)
{
    switch (static_cast<BTB::World::EVoxelMaterial>(Material))
    {
    case BTB::World::EVoxelMaterial::Soil:
        return FLinearColor(0.21f, 0.16f, 0.104f);
    case BTB::World::EVoxelMaterial::Rock:
        return FLinearColor(0.17f, 0.13f, 0.113f);
    case BTB::World::EVoxelMaterial::Metal:
        return FLinearColor(0.14f, 0.20f, 0.23f);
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
}

void ABTBWorldColumnActor::SetTerrainMaterial(UMaterialInterface* Material)
{
    Mesh->SetMaterial(0, Material);
}

void ABTBWorldColumnActor::BuildMesh(const BTB::World::FWorldSession& Session,
    const BTB::World::FWorldGenerationSettings& Settings)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_BuildTerrainColumn);
    const int32 Chunk = Settings.ChunkSize;
    const float Cell = Settings.CellSizeCm;
    const int32 WidthWithBorder = Chunk + 2;

    struct FSurface
    {
        int32 Height = INDEX_NONE;
        uint8 Material = 0;

        bool operator==(const FSurface& Other) const = default;
    };

    // Load the halo from the same session used by collision and edits, including retained unloaded columns.
    TArray<FSurface> Surfaces;
    Surfaces.SetNumUninitialized(WidthWithBorder * WidthWithBorder);
    auto SurfaceAt = [&](int32 X, int32 Y) -> FSurface&
    {
        return Surfaces[(Y + 1) * WidthWithBorder + X + 1];
    };
    for (int32 Y = -1; Y <= Chunk; ++Y)
    {
        for (int32 X = -1; X <= Chunk; ++X)
        {
            const FIntVector WorldCell = Session.ColumnToWorldCell(Coordinate, FIntVector(X, Y, 0));
            FSurface& Surface = SurfaceAt(X, Y);
            Surface.Height = Session.FindSurface(WorldCell.X, WorldCell.Y, Surface.Material);
        }
    }

    TArray<FVector> Vertices;
    TArray<int32> Indices;
    TArray<FVector> Normals;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Colors;
    TArray<FProcMeshTangent> Tangents;
    Vertices.Reserve(Chunk * Chunk * 4);
    Indices.Reserve(Chunk * Chunk * 6);
    int32 UnmergedQuads = 0;

    auto AddQuad = [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D,
        FVector Normal, FLinearColor Color)
    {
        const int32 Base = Vertices.Num();
        const FVector Tangent = FMath::Abs(Normal.X) > 0.5 ? FVector::RightVector : FVector::ForwardVector;
        const FVector Bitangent = FVector::CrossProduct(Normal, Tangent);
        for (const FVector& Position : {A, B, C, D})
        {
            Vertices.Add(Position);
            Normals.Add(Normal);
            Colors.Add(Color);
            Tangents.Emplace(Tangent, false);
            UVs.Emplace(FVector::DotProduct(Position, Tangent) / Cell, FVector::DotProduct(Position, Bitangent) / Cell);
        }
        for (int32 Corner : {0, 1, 2, 0, 2, 3})
        {
            Indices.Add(Base + Corner);
        }
    };

    // Coalesce top rectangles without crossing a height or material boundary.
    TBitArray<> Covered(false, Chunk * Chunk);
    auto Available = [&](int32 X, int32 Y, FSurface Surface)
    {
        return !Covered[Y * Chunk + X] && SurfaceAt(X, Y) == Surface;
    };
    for (int32 Y = 0; Y < Chunk; ++Y)
    {
        for (int32 X = 0; X < Chunk; ++X)
        {
            const FSurface Surface = SurfaceAt(X, Y);
            if (Surface.Height < 0 || Covered[Y * Chunk + X])
            {
                continue;
            }
            int32 EndX = X + 1;
            while (EndX < Chunk && Available(EndX, Y, Surface))
            {
                ++EndX;
            }

            int32 EndY = Y + 1;
            for (; EndY < Chunk; ++EndY)
            {
                int32 TestX = X;
                while (TestX < EndX && Available(TestX, EndY, Surface))
                {
                    ++TestX;
                }
                if (TestX < EndX)
                {
                    break;
                }
            }
            for (int32 Row = Y; Row < EndY; ++Row)
            {
                Covered.SetRange(Row * Chunk + X, EndX - X, true);
            }
            const double Z = (Surface.Height + 1) * Cell;
            AddQuad({X * Cell, Y * Cell, Z}, {X * Cell, EndY * Cell, Z},
                {EndX * Cell, EndY * Cell, Z}, {EndX * Cell, Y * Cell, Z},
                FVector::UpVector, MaterialColor(Surface.Material));
            UnmergedQuads += (EndX - X) * (EndY - Y);
        }
    }

    for (const FIntPoint Normal : {FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1)})
    {
        const bool bFixedX = Normal.X != 0;
        const FIntPoint Edge(FMath::Max(0, Normal.X), FMath::Max(0, Normal.Y));
        const FIntPoint Along(FMath::Abs(Normal.Y), FMath::Abs(Normal.X));
        const FVector FaceNormal(Normal.X, Normal.Y, 0.0);
        for (int32 Slice = 0; Slice < Chunk; ++Slice)
        {
            const FIntPoint Start = bFixedX ? FIntPoint(Slice, 0) : FIntPoint(0, Slice);
            for (int32 Slot = 0; Slot < Chunk;)
            {
                const FIntPoint Point = Start + Along * Slot;
                const FSurface Surface = SurfaceAt(Point.X, Point.Y);
                const int32 Neighbor = SurfaceAt(Point.X + Normal.X, Point.Y + Normal.Y).Height;
                const int32 Bottom = FMath::Max(0, Neighbor);
                if (Surface.Height <= Bottom)
                {
                    ++Slot;
                    continue;
                }

                // Match the actual lower wall edge. An absent neighbor closes the face down to the first layer.
                int32 EndSlot = Slot + 1;
                for (; EndSlot < Chunk; ++EndSlot)
                {
                    const FIntPoint Next = Start + Along * EndSlot;
                    const int32 NextNeighbor = SurfaceAt(Next.X + Normal.X, Next.Y + Normal.Y).Height;
                    if (SurfaceAt(Next.X, Next.Y) != Surface || FMath::Max(0, NextNeighbor) != Bottom)
                    {
                        break;
                    }
                }

                const FIntPoint A = Point + Edge;
                const FIntPoint B = Start + Along * EndSlot + Edge;
                const double HighZ = (Surface.Height + 1) * Cell;
                const double LowZ = (Bottom + 1) * Cell;
                const FVector StartTop(A.X * Cell, A.Y * Cell, HighZ);
                const FVector EndTop(B.X * Cell, B.Y * Cell, HighZ);
                const FVector StartBottom(A.X * Cell, A.Y * Cell, LowZ);
                const FVector EndBottom(B.X * Cell, B.Y * Cell, LowZ);
                const FLinearColor Color = MaterialColor(Surface.Material) * 0.72f;
                AddQuad(StartTop, StartBottom, EndBottom, EndTop, FaceNormal, Color);
                AddQuad(StartTop, EndTop, EndBottom, StartBottom, FaceNormal, Color);
                UnmergedQuads += 2 * (EndSlot - Slot);
                Slot = EndSlot;
            }
        }
    }

    MeshTriangleCount = Indices.Num() / 3;
    CellTriangleCount = UnmergedQuads * 2;
    if (Vertices.IsEmpty())
    {
        Mesh->ClearMeshSection(0);
    }
    else
    {
        Mesh->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, UVs, Colors, Tangents, true);
    }
}
