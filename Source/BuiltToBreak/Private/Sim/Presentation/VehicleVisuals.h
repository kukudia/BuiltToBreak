// Shares the instanced part layout and tint buffers between intact hulls and detached fragments.
#pragma once

#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;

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
FLinearColor PartTint(const Design::FDesignPart& Part, const Design::FDesignPartDefinition* Definition, bool bPlayer);

class FVehicleVisualBatch
{
public:
    explicit FVehicleVisualBatch(int32 PartCount);
    void Add(const Assembly::FPartPhysics& Part, FLinearColor Tint);
    void Submit(UInstancedStaticMeshComponent& Mesh) const;

private:
    TArray<FTransform> Transforms;
    TArray<float> InstanceColors;
};
}
