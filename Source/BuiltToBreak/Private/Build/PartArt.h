// Resolves workshop and runtime visuals without changing a design's grid or collision.
#pragma once

#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;
class USkeletalMesh;
class UStaticMesh;
class UMaterialInterface;
class UTexture2D;

namespace BTB::Design { struct FDesignPartDefinition; }

namespace BTB::PartArt
{
inline constexpr TCHAR ArtRoot[] = TEXT("/Game/BTB/Art");
inline constexpr TCHAR UniversalThrusterRigPath[] = TEXT("Meshes/Weapons/SK_Prop_Turret_Base_Double_010");
inline constexpr TCHAR SpaceKitMaterialName[] = TEXT("MAT_PolygonSciFiSpace_01_A");
// Maps the pack's +Y horizontal reference to the game's +X reference.
FQuat SpaceKitToGameFrame();
FQuat StaticMeshArtRotation(const UStaticMesh& Mesh);
FString FeatureFolder(const FString& Name);
FString CopiedPackPackage(const FString& RelativePath);
FString MeshPackage(const FString& UnityPath);
FString IconPackage(const FString& UnityPath);
UMaterialInterface* LoadStructuralSurface(const FString& MaterialId);
void AddStructuralInstance(UInstancedStaticMeshComponent& Root, const FString& MaterialId, const FTransform& Pose);
void ClearStructuralInstances(UInstancedStaticMeshComponent& Root);
UStaticMesh* LoadMesh(const Design::FDesignPartDefinition& Part);
UTexture2D* LoadPartIcon(const Design::FDesignPartDefinition& Part);
USkeletalMesh* LoadArticulatedMesh(const Design::FDesignPartDefinition& Part);
#if WITH_EDITOR
UStaticMesh* LoadMesh(const FString& UnityPath);
USkeletalMesh* LoadUniversalThrusterRig();
UTexture2D* LoadPartIcon(const FString& UnityPath);
#endif
bool IsHoverMesh(const UStaticMesh& Mesh);
FVector HoverNozzleCenter(const UStaticMesh& Mesh);
FTransform FitMesh(const UStaticMesh& Mesh, const FTransform& GridPose);
int32 CountInstances(const UInstancedStaticMeshComponent& Fallback);
void ClearBatches(TMap<UStaticMesh*, UInstancedStaticMeshComponent*>& Batches);
void AddInstance(UInstancedStaticMeshComponent& Fallback,
    TMap<UStaticMesh*, UInstancedStaticMeshComponent*>& Batches, UStaticMesh* Mesh,
    const FTransform& GridPose);
}
