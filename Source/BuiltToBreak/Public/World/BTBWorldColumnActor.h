// One streamed terrain column rendered as a procedural heightfield mesh with complex collision.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BTBWorldColumnActor.generated.h"

class UMaterialInterface;
class UProceduralMeshComponent;
namespace BTB::World
{
struct FWorldGenerationSettings;
class FWorldSession;
}

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBWorldColumnActor : public AActor
{
    GENERATED_BODY()

public:
    ABTBWorldColumnActor();

    void SetCoordinate(const FIntVector& InCoordinate) { Coordinate = InCoordinate; }
    void SetTerrainMaterial(UMaterialInterface* Material);
    const FIntVector& GetCoordinate() const { return Coordinate; }
    // Rebuilds the surface mesh from the session's current cells, including one-cell seams with neighbors.
    void BuildMesh(const BTB::World::FWorldSession& Session, const BTB::World::FWorldGenerationSettings& Settings);
    // Finite islands need actual side and bottom faces and preserve blast tunnels.
    void BuildVoxelMesh(const BTB::World::FWorldSession& Session);
    int32 GetMeshTriangleCount() const { return MeshTriangleCount; }
    int32 GetCellTriangleCount() const { return CellTriangleCount; }

private:
    UPROPERTY(VisibleAnywhere, Category = "World")
    TObjectPtr<UProceduralMeshComponent> Mesh;

    FIntVector Coordinate = FIntVector::ZeroValue;
    int32 MeshTriangleCount = 0;
    int32 CellTriangleCount = 0;
};
