// Resolves locally baked part visuals and batches copies of each mesh under the original visual root.
#include "Build/PartArt.h"

#include "Design/DesignStore.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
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

FString FeatureFolder(const FString& Name)
{
    if (Name.Contains(TEXT("Thruster")) || Name.Contains(TEXT("HoverFlight")))
    {
        return TEXT("Propulsion");
    }
    if (Name.Contains(TEXT("Turret")))
    {
        return TEXT("Weapons");
    }
    if (Name.Contains(TEXT("Hold")))
    {
        return TEXT("Cargo");
    }
    if (Name.Contains(TEXT("Bot")))
    {
        return TEXT("Bots");
    }
    if (Name.Contains(TEXT("Power")))
    {
        return TEXT("Power");
    }
    if (Name.StartsWith(TEXT("Wing")) || Name.Contains(TEXT("Cockpit")))
    {
        return TEXT("FlightControl");
    }
    return TEXT("Structure");
}

FString CopiedPackPackage(const FString& RelativePath)
{
    if (RelativePath.Contains(TEXT("SM_Veh_Drone_Repair_01")))
    {
        return FString(ArtRoot) / TEXT("Bots/SM_Veh_Drone_Repair_01");
    }
    return FString(ArtRoot) / TEXT("Shared/SpaceKit") / RelativePath;
}

FString MeshPackage(const FString& UnityPath)
{
    const FString Name = FPaths::GetBaseFilename(UnityPath);
    return FString(ArtRoot) / FeatureFolder(Name) / TEXT("SM_") + (Name == TEXT("HoverThruster") ? TEXT("HoverThrusterBig") : Name);
}

FString IconPackage(const FString& UnityPath)
{
    const FString Name = FPaths::GetBaseFilename(UnityPath);
    return FString(ArtRoot) / FeatureFolder(Name) / TEXT("Icons/T_Part_") + Name;
}

UMaterialInterface* LoadStructuralSurface(const FString& MaterialId)
{
    return MaterialId.IsEmpty() ? nullptr : LoadOptional<UMaterialInterface>(
        FString(ArtRoot) / TEXT("Structure/M_Structure_") + MaterialId);
}

void ClearStructuralInstances(UInstancedStaticMeshComponent& Root)
{
    for (USceneComponent* Child : Root.GetAttachChildren())
    {
        if (auto* Batch = Cast<UInstancedStaticMeshComponent>(Child); Batch && Batch->ComponentHasTag(TEXT("StructuralSurface")))
        {
            Batch->ClearInstances();
        }
    }
}

void AddStructuralInstance(UInstancedStaticMeshComponent& Root, const FString& MaterialId, const FTransform& Pose)
{
    const FName MaterialTag(*MaterialId);
    for (USceneComponent* Child : Root.GetAttachChildren())
    {
        if (auto* Batch = Cast<UInstancedStaticMeshComponent>(Child); Batch && Batch->ComponentHasTag(MaterialTag))
        {
            Batch->AddInstance(Pose);
            return;
        }
    }
    auto* Surface = LoadStructuralSurface(MaterialId);
    if (!Surface)
    {
        Root.AddInstance(Pose);
        return;
    }
    auto* Owner = Root.GetOwner();
    auto* Batch = NewObject<UInstancedStaticMeshComponent>(Owner);
    Owner->AddInstanceComponent(Batch);
    Batch->ComponentTags = {TEXT("StructuralSurface"), MaterialTag};
    Batch->SetMobility(Root.Mobility);
    Batch->SetupAttachment(&Root);
    Batch->SetStaticMesh(Root.GetStaticMesh());
    Batch->SetMaterial(0, Surface);
    Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Batch->SetCanEverAffectNavigation(false);
    Batch->SetCastShadow(MaterialId != TEXT("glass"));
    Batch->RegisterComponent();
    Batch->AddInstance(Pose);
}

template <typename T>
T* LoadPartReference(const TSoftObjectPtr<T>& Reference)
{
    // Local art packs are optional; a missing package uses the same graybox fallback as an empty slot.
    if (T* Object = Reference.Get())
    {
        return Object;
    }
    return !Reference.IsNull() && FPackageName::DoesPackageExist(Reference.ToSoftObjectPath().GetLongPackageName())
        ? Reference.LoadSynchronous() : nullptr;
}

UStaticMesh* LoadMesh(const Design::FDesignPartDefinition& Part)
{
    return LoadPartReference(Part.Mesh);
}

UTexture2D* LoadPartIcon(const Design::FDesignPartDefinition& Part)
{
    return LoadPartReference(Part.Icon);
}

USkeletalMesh* LoadArticulatedMesh(const Design::FDesignPartDefinition& Part)
{
    return LoadPartReference(Part.ArticulatedMesh);
}

#if WITH_EDITOR
UStaticMesh* LoadMesh(const FString& UnityPath)
{
    return UnityPath.IsEmpty() ? nullptr : LoadOptional<UStaticMesh>(MeshPackage(UnityPath));
}

USkeletalMesh* LoadUniversalThrusterRig()
{
    return LoadOptional<USkeletalMesh>(CopiedPackPackage(UniversalThrusterRigPath));
}

UTexture2D* LoadPartIcon(const FString& UnityPath)
{
    return LoadOptional<UTexture2D>(IconPackage(UnityPath));
}

#endif

bool IsHoverMesh(const UStaticMesh& Mesh)
{
    return Mesh.GetFName() == TEXT("SM_HoverThrusterBig");
}

FQuat SpaceKitToGameFrame()
{
    return FRotator(0, -90, 0).Quaternion();
}

FQuat StaticMeshArtRotation(const UStaticMesh& Mesh)
{
    // Both static copies and static bakes of SpaceKit rigs retain the source atlas.
    const auto* Material = Mesh.GetMaterial(0);
    return Material && Material->GetFName() == SpaceKitMaterialName ? SpaceKitToGameFrame() : FQuat::Identity;
}

FVector HoverNozzleCenter(const UStaticMesh& Mesh)
{
    const FBox Bounds = Mesh.GetBounds().GetBox();
    const FVector Center = Bounds.GetCenter();
    return FVector(Center.X, Bounds.Max.Y, Center.Z);
}

FTransform FitMesh(const UStaticMesh& Mesh, const FTransform& GridPose)
{
    const FQuat ArtRotation = StaticMeshArtRotation(Mesh);
    const FBoxSphereBounds Bounds = Mesh.GetBounds().TransformBy(FTransform(ArtRotation));
    const FVector Footprint = GridPose.GetScale3D() * 100.0;
    if (IsHoverMesh(Mesh))
    {
        // The imported vent opens along +Y. Mount that face down, with the back toward the top connector.
        const FQuat Down = FQuat::FindBetweenNormals(ArtRotation.RotateVector(FVector::RightVector), -FVector::UpVector);
        const double Scale = 0.4 * GridPose.GetScale3D().X;
        const FVector Offset(0.0, 0.0, Footprint.Z * 0.25);
        return FTransform(Down * ArtRotation, Offset, FVector(Scale)) *
            FTransform(GridPose.GetRotation(), GridPose.GetTranslation());
    }
    const FVector Size = Bounds.BoxExtent * 2.0;
    const double Scale = FMath::Min3(Footprint.X / FMath::Max(Size.X, 1.0),
        Footprint.Y / FMath::Max(Size.Y, 1.0), Footprint.Z / FMath::Max(Size.Z, 1.0));
    const FVector Center = Bounds.Origin * Scale;
    // Seat the mesh on the existing grid footprint even when the imported pivot is off-center.
    const FVector Adjustment = Mesh.GetFName() == TEXT("SM_Wing") ? -Center : -Center + FVector(0, 0, Bounds.BoxExtent.Z * Scale - Footprint.Z * 0.5);
    return FTransform(GridPose.GetRotation() * ArtRotation, GridPose.TransformPositionNoScale(Adjustment), FVector(Scale));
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
