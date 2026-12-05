// Resolves workshop and runtime visuals without changing a design's grid or collision.
#pragma once

#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class UTexture2D;

namespace BTB::PartArt
{
inline constexpr TCHAR ArtRoot[] = TEXT("/Game/BTB/Art");
FString MeshPackage(const FString& UnityPath);
FString IconPackage(const FString& UnityPath);
UStaticMesh* LoadMesh(const FString& UnityPath);
UTexture2D* LoadIcon(const FString& UnityPath);
FTransform FitMesh(const UStaticMesh& Mesh, const FTransform& GridPose);
int32 CountInstances(const UInstancedStaticMeshComponent& Fallback);
void ClearBatches(TMap<UStaticMesh*, UInstancedStaticMeshComponent*>& Batches);
void AddInstance(UInstancedStaticMeshComponent& Fallback,
    TMap<UStaticMesh*, UInstancedStaticMeshComponent*>& Batches, UStaticMesh* Mesh,
    const FTransform& GridPose);
}
