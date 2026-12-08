// Caches a low-resolution view of unmodified terrain outside the active collision columns.
#pragma once

#include "CoreMinimal.h"

class UProceduralMeshComponent;

namespace BTB::World
{
class FWorldSession;

class FDistanceTerrain
{
public:
    void Refresh(UProceduralMeshComponent& Mesh, const FWorldSession& Session, FIntVector FocusColumn,
        float ViewDistanceCm, bool bLoadedColumnsChanged);

private:
    void SampleWindow(const FWorldSession& Session, FIntRect Window);

    FIntRect SampledWindow = FIntRect(0, 0, 0, 0);
    TArray<FVector> Positions;
    TArray<FVector> Normals;
    TArray<FLinearColor> Colors;
    TArray<FVector2D> UVs;
    TArray<int32> Indices;
};
}
