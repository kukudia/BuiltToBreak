// One streamed terrain column rendered as a procedural heightfield mesh with complex collision.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BTBWorldColumnActor.generated.h"

class UMaterialInstanceDynamic;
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
    const FIntVector& GetCoordinate() const { return Coordinate; }
    // Rebuilds the surface mesh from the session's current cells, including one-cell seams with neighbors.
    void BuildMesh(BTB::World::FWorldSession& Session, const BTB::World::FWorldGenerationSettings& Settings);

private:
    UPROPERTY(VisibleAnywhere, Category = "World")
    TObjectPtr<UProceduralMeshComponent> Mesh;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> Material;

    FIntVector Coordinate = FIntVector::ZeroValue;
};
