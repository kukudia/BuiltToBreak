// Publishes one mesh batch per hull and ships RGB data in the same order as its transforms.
#include "Sim/Presentation/VehicleVisuals.h"

#include "Assembly/ShipAssembly.h"
#include "Build/BrickPacking.h"
#include "Build/PartArt.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Design/DesignStore.h"
#include "Design/StructuralMaterials.h"
#include "Engine/StaticMesh.h"
#include "Misc/Crc.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace BTB::Presentation
{
UMaterialInterface* HullFinish()
{
    static TWeakObjectPtr<UMaterialInterface> Finish;
    if (!Finish.IsValid())
    {
        Finish = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/BTB/Vehicles/Materials/M_HullFinish.M_HullFinish"));
    }
    return Finish.Get();
}

bool IsBasicBrick(const Design::FDesignPart& Part)
{
    return Design::IsBasicBrickPath(Part.ResourcePath);
}

void ConfigureVehicleInstances(UInstancedStaticMeshComponent& Mesh)
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Mesh.SetStaticMesh(Cube.Object);
    ConfigureSharedMeshBatch(Mesh, true, true);
}

void ConfigureSharedMeshBatch(UInstancedStaticMeshComponent& Mesh, bool bCastShadow,
    bool bUseCustomData)
{
    Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh.SetGenerateOverlapEvents(false);
    Mesh.SetCanEverAffectNavigation(false);
    Mesh.SetCastShadow(bCastShadow);
    if (bUseCustomData)
    {
        Mesh.SetNumCustomDataFloats(6);
    }
}

FLinearColor PartTint(const Design::FDesignPart& Part, const Design::FDesignPartDefinition* Definition, bool bPlayer)
{
    if (Definition)
    {
        if (Definition->bCockpit)
        {
            return {0.06f, 0.33f, 0.43f};
        }
        if (Definition->Thrust.IsSet())
        {
            return {0.44f, 0.19f, 0.034f};
        }
        if (Definition->bTurret)
        {
            return {0.11f, 0.14f, 0.16f};
        }
        if (Definition->Power.IsSet() && Definition->Power->Role == Power::EPowerRole::Generator)
        {
            return {0.32f, 0.43f, 0.23f};
        }
    }
    if (IsBasicBrick(Part))
    {
        return BrickTint;
    }
    // Stable preferences follow the saved identity after instance slots are rebuilt by a fracture.
    const uint32 PaintVariant = FCrc::StrCrc32(*Part.Id) % 7u;
    const FLinearColor Shell = bPlayer ? FLinearColor(0.32f, 0.46f, 0.48f) : FLinearColor(0.33f, 0.31f, 0.29f);
    return Shell * (0.74f + 0.07f * PaintVariant);
}

FVehicleVisualBatch::FVehicleVisualBatch(int32 PartCount)
{
    Transforms.Reserve(PartCount);
    InstanceColors.Reserve(6 * PartCount);
}

void FVehicleVisualBatch::Add(const Assembly::FPartPhysics& Part, FLinearColor Tint,
    const Design::FDesignPart& DesignPart, UStaticMesh* ArtMesh)
{
    if (!DesignPart.MaterialId.IsEmpty())
    {
        StructuralPoses.FindOrAdd(DesignPart.MaterialId).Add(DesignPart.LocalTransform);
        return;
    }
    if (ArtMesh)
    {
        ArtPoses.FindOrAdd(ArtMesh).Add(DesignPart.LocalTransform);
        return;
    }
    if (IsBasicBrick(DesignPart))
    {
        PaintedCubes.FindOrAdd(Tint).Add(DesignPart.LocalTransform);
        return;
    }
    Transforms.Emplace(Part.Box.Rotation, Part.Box.CenterCm, Part.Box.SizeCm / 100.0);
    InstanceColors.Add(Tint.R);
    InstanceColors.Add(Tint.G);
    InstanceColors.Add(Tint.B);
    InstanceColors.Append({1.f, 1.f, 1.f});
}

void FVehicleVisualBatch::Submit(UInstancedStaticMeshComponent& Mesh,
    TMap<UStaticMesh*, UInstancedStaticMeshComponent*>& ArtBatches)
{
    // Custom data is per instance. Never average two different saved paint variants.
    for (const auto& [Tint, Poses] : PaintedCubes)
    {
        TArray<Bricks::FBrickRun> Runs;
        for (int32 Index = 0; Index < Poses.Num(); ++Index)
        {
            if (!Bricks::AddCube(Runs, Poses[Index], Index))
            {
                Transforms.Add(Poses[Index]);
                InstanceColors.Append({Tint.R, Tint.G, Tint.B, 1.f, 1.f, 1.f});
            }
        }
        Bricks::Pack(Runs);
        for (const auto& Run : Runs)
        {
            Transforms.Add(Bricks::CubePose(Run));
            const FVector3f Tiles(Run.Tiles());
            InstanceColors.Append({Tint.R, Tint.G, Tint.B, Tiles.X, Tiles.Y, Tiles.Z});
        }
    }
    PaintedCubes.Reset();
    PartArt::ClearBatches(ArtBatches);
    for (const auto& Entry : ArtPoses)
    {
        for (const FTransform& Pose : Entry.Value)
        {
            PartArt::AddInstance(Mesh, ArtBatches, Entry.Key, Pose);
        }
    }
    Mesh.ClearInstances();
    Mesh.SetNumCustomDataFloats(6);
    PartArt::ClearStructuralInstances(Mesh);
    if (!Transforms.IsEmpty())
    {
        Mesh.AddInstances(Transforms, false, false, false);
        Mesh.SetCustomData(0, Transforms.Num() - 1, InstanceColors);
    }
    for (const auto& [Id, Poses] : StructuralPoses)
    {
        TArray<BTB::Bricks::FBrickRun> Runs;
        const bool bPack = Id != TEXT("glass") && Bricks::IsCube(Mesh.GetStaticMesh()) &&
            PartArt::LoadStructuralSurface(Id);
        for (int32 Index = 0; Index < Poses.Num(); ++Index)
        {
            if (!bPack || !Bricks::AddCube(Runs, Poses[Index], Index))
            {
                PartArt::AddStructuralInstance(Mesh, Id, Poses[Index]);
            }
        }
        Bricks::Pack(Runs);
        for (const auto& Run : Runs)
        {
            PartArt::AddStructuralInstance(Mesh, Id, Bricks::CubePose(Run));
        }
    }
}
}
