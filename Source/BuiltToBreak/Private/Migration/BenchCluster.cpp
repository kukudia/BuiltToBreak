#include "Migration/BenchCluster.h"

#include "Design/DesignStore.h"
#include "Dom/JsonObject.h"
#include "Render/ClusterBuilder.h"

namespace BTB::Migration
{
namespace
{
FIntVector PartCells(const Design::FDesignPartDefinition* Definition, const Design::FDesignPart& Part)
{
    FIntVector Size(1, 1, 1);
    if (Definition)
    {
        Size = Definition->GridSizeCells;
    }
    else
    {
        Size = FIntVector(FMath::Max(1, FMath::RoundToInt(Part.LocalTransform.GetScale3D().X)),
            FMath::Max(1, FMath::RoundToInt(Part.LocalTransform.GetScale3D().Y)),
            FMath::Max(1, FMath::RoundToInt(Part.LocalTransform.GetScale3D().Z)));
    }
    Size.X = FMath::Max(1, Size.X);
    Size.Y = FMath::Max(1, Size.Y);
    Size.Z = FMath::Max(1, Size.Z);
    return Size;
}
}

bool RunClusterProbe(const FString& DesignPath, const FString& CatalogPath, FJsonObject& Report)
{
    Design::FDesignCatalog Catalog;
    Design::FDesignDocument Design;
    FString Error;
    if (!Design::FDesignStore::LoadCatalog(CatalogPath, Catalog, Error) ||
        !Design::FDesignStore::Load(DesignPath, Catalog, Design, Error))
    {
        UE_LOG(LogTemp, Error, TEXT("BTB cluster probe could not load %s / %s: %s"), *DesignPath, *CatalogPath, *Error);
        Report.SetStringField(TEXT("error"), Error);
        return false;
    }

    TMap<FString, uint16> MaterialIds;
    TArray<Render::FClusterCell> Cells;
    for (const Design::FDesignPart& Part : Design.Parts)
    {
        const Design::FDesignPartDefinition* Definition = Catalog.FindByPredicate([&Part](const auto& Entry)
        {
            return Entry.Id.Equals(Part.TypeId, ESearchCase::CaseSensitive);
        });
        const FIntVector Size = PartCells(Definition, Part);
        uint16* Material = MaterialIds.Find(Part.TypeId);
        if (!Material)
        {
            Material = &MaterialIds.Add(Part.TypeId, static_cast<uint16>(MaterialIds.Num()));
        }
        const FVector Center = Part.LocalTransform.GetLocation();
        const FIntVector Base(
            FMath::FloorToInt(Center.X / 100.0 - Size.X * 0.5 + 0.5),
            FMath::FloorToInt(Center.Y / 100.0 - Size.Y * 0.5 + 0.5),
            FMath::FloorToInt(Center.Z / 100.0 - Size.Z * 0.5 + 0.5));
        for (int32 Z = 0; Z < Size.Z; ++Z)
        {
            for (int32 Y = 0; Y < Size.Y; ++Y)
            {
                for (int32 X = 0; X < Size.X; ++X)
                {
                    Render::FClusterCell& Cell = Cells.AddDefaulted_GetRef();
                    Cell.Cell = Base + FIntVector(X, Y, Z);
                    Cell.MaterialId = *Material;
                }
            }
        }
    }

    const double Start = FPlatformTime::Seconds();
    const Render::FClusterBuildResult Result = Render::FClusterBuilder::Build(Cells, 8, 100.0f);
    const double BuildMs = (FPlatformTime::Seconds() - Start) * 1000.0;
    const int32 NaiveTriangles = Result.CellCount * 12;
    const int32 FleetShips = 20;
    Report.SetNumberField(TEXT("partsPerShip"), Design.Parts.Num());
    Report.SetNumberField(TEXT("cellsPerShip"), Result.CellCount);
    Report.SetNumberField(TEXT("clustersPerShip"), Result.Clusters.Num());
    Report.SetNumberField(TEXT("exposedFacesPerShip"), Result.ExposedFaces);
    Report.SetNumberField(TEXT("quadsPerShip"), Result.Quads);
    Report.SetNumberField(TEXT("trianglesPerShip"), Result.Triangles);
    Report.SetNumberField(TEXT("naiveTrianglesPerShip"), NaiveTriangles);
    Report.SetNumberField(TEXT("triangleReduction"), Result.TriangleReduction);
    Report.SetNumberField(TEXT("buildMs"), BuildMs);
    Report.SetNumberField(TEXT("clustersAt20Ships"), Result.Clusters.Num() * FleetShips);
    Report.SetNumberField(TEXT("trianglesAt20Ships"), Result.Triangles * FleetShips);
    Report.SetNumberField(TEXT("naiveTrianglesAt20Ships"), NaiveTriangles * FleetShips);
    Report.SetNumberField(TEXT("nativeInstancesAt20Ships"), Design.Parts.Num() * FleetShips);
    Report.SetBoolField(TEXT("m10TargetMet"), Result.TriangleReduction >= 0.70f &&
        Result.Clusters.Num() * 5 <= Result.CellCount);
    Report.SetStringField(TEXT("decision"), TEXT("native-ism-retained"));
    Report.SetStringField(TEXT("decisionReason"),
        TEXT("P2 20-ship engagement is inside the 12.00 ms P95 and 14 ms GPU budgets with native ISM; "
             "cluster meshes remain a data-side probe until a bound ship count exceeds the budget."));
    Report.SetStringField(TEXT("revisitTrigger"),
        TEXT("P95 > 12.00 ms at 20 ships, > 16.67 ms at 40 ships, draw calls > 400, or cluster rebuild below 70% triangles."));
    UE_LOG(LogTemp, Display, TEXT("BTB cluster probe: parts=%d cells=%d clusters=%d triangles=%d reduction=%.3f"),
        Design.Parts.Num(), Result.CellCount, Result.Clusters.Num(), Result.Triangles, Result.TriangleReduction);
    return Result.CellCount > 0 && Result.Clusters.Num() > 0;
}
}
