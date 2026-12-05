// Resolves locally baked part visuals and batches copies of each mesh under the original visual root.
#include "Build/PartArt.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

namespace BTB::PartArt
{
namespace
{
template <typename T>
T* LoadOptional(const FString& Package)
{
    if (!FPackageName::DoesPackageExist(Package))
    {
        return nullptr;
    }
    return LoadObject<T>(nullptr, *(Package + TEXT(".") + FPackageName::GetLongPackageAssetName(Package)));
}
}

FString MeshPackage(const FString& UnityPath)
{
    return FString(ArtRoot) / TEXT("Parts/SM_") + FPaths::GetBaseFilename(UnityPath);
}

FString IconPackage(const FString& UnityPath)
{
    return FString(ArtRoot) / TEXT("Workshop/T_Part_") + FPaths::GetBaseFilename(UnityPath);
}

UStaticMesh* LoadMesh(const FString& UnityPath)
{
    return UnityPath.IsEmpty() ? nullptr : LoadOptional<UStaticMesh>(MeshPackage(UnityPath));
}

UTexture2D* LoadIcon(const FString& UnityPath)
{
    return LoadOptional<UTexture2D>(IconPackage(UnityPath));
}

FTransform FitMesh(const UStaticMesh& Mesh, const FTransform& GridPose)
{
    const FBoxSphereBounds Bounds = Mesh.GetBounds();
    const FVector Footprint = GridPose.GetScale3D() * 100.0;
    const FVector Size = Bounds.BoxExtent * 2.0;
    const double Scale = FMath::Min3(Footprint.X / FMath::Max(Size.X, 1.0),
        Footprint.Y / FMath::Max(Size.Y, 1.0), Footprint.Z / FMath::Max(Size.Z, 1.0));
    const FVector Center = Bounds.Origin * Scale;
    // Seat the mesh on the existing grid footprint even when the imported pivot is off-center.
    const FVector Adjustment = -Center + FVector(0, 0, Bounds.BoxExtent.Z * Scale - Footprint.Z * 0.5);
    return FTransform(GridPose.GetRotation(), GridPose.TransformPositionNoScale(Adjustment), FVector(Scale));
}

int32 CountInstances(const UInstancedStaticMeshComponent& Fallback)
{
    int32 Count = Fallback.GetInstanceCount();
    for (const USceneComponent* Child : Fallback.GetAttachChildren())
    {
        if (const auto* Batch = Cast<UInstancedStaticMeshComponent>(Child))
        {
            Count += Batch->GetInstanceCount();
        }
    }
    return Count;
}

void ClearBatches(TMap<UStaticMesh*, UInstancedStaticMeshComponent*>& Batches)
{
    for (const auto& Entry : Batches)
    {
        Entry.Value->ClearInstances();
    }
}

void AddInstance(UInstancedStaticMeshComponent& Fallback,
    TMap<UStaticMesh*, UInstancedStaticMeshComponent*>& Batches, UStaticMesh* Mesh,
    const FTransform& GridPose)
{
    if (!Mesh)
    {
        Fallback.AddInstance(GridPose);
        return;
    }
    auto*& Batch = Batches.FindOrAdd(Mesh);
    if (!Batch)
    {
        AActor* Owner = Fallback.GetOwner();
        Batch = NewObject<UInstancedStaticMeshComponent>(Owner);
        Owner->AddInstanceComponent(Batch);
        Batch->SetMobility(Fallback.Mobility);
        Batch->SetupAttachment(&Fallback);
        Batch->SetStaticMesh(Mesh);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetCanEverAffectNavigation(false);
        Batch->RegisterComponent();
    }
    Batch->AddInstance(FitMesh(*Mesh, GridPose));
}
}
