// Shares the instanced part layout and tint buffers between intact hulls and detached fragments.
#pragma once

#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;

namespace BTB::Assembly
{
struct FPartPhysics;
}

namespace BTB::Design
{
struct FDesignPart;
struct FDesignPartDefinition;
}

namespace BTB::Presentation
{
void ConfigureVehicleInstances(UInstancedStaticMeshComponent& Mesh);
// Common render policy for every host that submits authored part meshes as ISM batches.
// Keeping this in one place prevents structures and vehicles from silently diverging.
void ConfigureSharedMeshBatch(UInstancedStaticMeshComponent& Mesh, bool bCastShadow = true,
    bool bUseCustomData = false);
FLinearColor PartTint(const Design::FDesignPart& Part, const Design::FDesignPartDefinition* Definition, bool bPlayer);

class FVehicleVisualBatch
{
public:
    explicit FVehicleVisualBatch(int32 PartCount);
    void Add(const Assembly::FPartPhysics& Part, FLinearColor Tint,
        const Design::FDesignPart& DesignPart, UStaticMesh* ArtMesh);
    void Submit(UInstancedStaticMeshComponent& Mesh,
        TMap<UStaticMesh*, UInstancedStaticMeshComponent*>& ArtBatches);

private:
    TMap<FLinearColor, TArray<FTransform>> PaintedCubes;
    TMap<UStaticMesh*, TArray<FTransform>> ArtPoses;
    TMap<FString, TArray<FTransform>> StructuralPoses;
    TArray<FTransform> Transforms;
    TArray<float> InstanceColors;
};
}
