// Sparse, owner-local wear instances. Gameplay IDs stay stable when ISM slots swap on removal.
#pragma once

#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;

class FBTBBlockWear
{
public:
    void Update(AActor& Owner, int32 Index, UStaticMesh* Mesh, FTransform Pose, float Current, float Maximum);
    void Remove(int32 Index);
    void Reset();
    int32 Num() const { return Slots.Num(); }

private:
    struct FBatch
    {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Layer;
        TArray<int32> Parts;
    };
    struct FSlot
    {
        int32 Batch;
        int32 Instance;
    };
    TArray<FBatch> Batches;
    TMap<int32, FSlot> Slots;
};
