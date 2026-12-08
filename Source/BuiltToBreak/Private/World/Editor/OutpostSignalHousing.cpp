// Defines the signal housing profile in centimeters and bakes an editable static mesh.
#include "World/Editor/OutpostSignalHousing.h"

#if WITH_EDITOR
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "StaticMeshAttributes.h"
#include "UObject/SavePackage.h"

UStaticMesh* BTB::Editor::LoadOrBakeOutpostSignalHousing(UMaterial& Material)
{
    static const TCHAR* Path = TEXT("/Game/BTB/World/Outpost/Meshes/SM_OutpostSignalHousing");
    static const FName Name(TEXT("SM_OutpostSignalHousing"));
    static const FName Slot(TEXT("Housing"));
    if (FPackageName::DoesPackageExist(Path))
    {
        return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), Path, *Name.ToString()));
    }

    FMeshDescription Description;
    FStaticMeshAttributes Attributes(Description);
    Attributes.Register();
    auto Positions = Attributes.GetVertexPositions();
    auto UVs = Attributes.GetVertexInstanceUVs();
    UVs.SetNumChannels(1);
    const FPolygonGroupID Group = Description.CreatePolygonGroup();
    Attributes.GetPolygonGroupMaterialSlotNames()[Group] = Slot;

    // Flat end caps meet the existing signal strips. The wider center forms the armored rim.
    static const FVector2f Profile[] = {
        {-1, -0.64f}, {-0.80f, -1}, {0.80f, -1}, {1, -0.64f},
        {1, 0.64f}, {0.80f, 1}, {-0.80f, 1}, {-1, 0.64f}
    };
    static constexpr float Depths[] = {-50, -35, 35, 50};
    static constexpr float Widths[] = {45, 50, 50, 45};
    static constexpr float Heights[] = {40, 50, 50, 40};
    FVertexID Rings[UE_ARRAY_COUNT(Depths)][UE_ARRAY_COUNT(Profile)];
    for (int32 Ring = 0; Ring < UE_ARRAY_COUNT(Depths); ++Ring)
    {
        for (int32 Point = 0; Point < UE_ARRAY_COUNT(Profile); ++Point)
        {
            const FVertexID Vertex = Description.CreateVertex();
            Positions[Vertex] = FVector3f(Depths[Ring], Profile[Point].X * Widths[Ring], Profile[Point].Y * Heights[Ring]);
            Rings[Ring][Point] = Vertex;
        }
    }

    const auto AddFace = [&](TArrayView<const FVertexID> Vertices, TArrayView<const FVector2f> Coordinates)
    {
        TArray<FVertexInstanceID, TInlineAllocator<8>> Instances;
        for (int32 Index = 0; Index < Vertices.Num(); ++Index)
        {
            const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertices[Index]);
            UVs.Set(Instance, 0, Coordinates[Index]);
            Instances.Add(Instance);
        }
        Description.CreatePolygon(Group, Instances);
    };

    for (int32 Ring = 0; Ring + 1 < UE_ARRAY_COUNT(Depths); ++Ring)
    {
        for (int32 Point = 0; Point < UE_ARRAY_COUNT(Profile); ++Point)
        {
            const int32 Next = (Point + 1) % UE_ARRAY_COUNT(Profile);
            const FVertexID Vertices[] = {Rings[Ring][Point], Rings[Ring][Next], Rings[Ring + 1][Next],
                Rings[Ring + 1][Point]};
            const float U0 = (Depths[Ring] + 50) / 100;
            const float U1 = (Depths[Ring + 1] + 50) / 100;
            const float V0 = static_cast<float>(Point) / UE_ARRAY_COUNT(Profile);
            const float V1 = static_cast<float>(Point + 1) / UE_ARRAY_COUNT(Profile);
            const FVector2f Coordinates[] = {{U0, V0}, {U0, V1}, {U1, V1}, {U1, V0}};
            AddFace(Vertices, Coordinates);
        }
    }
    for (const int32 Ring : {0, 3})
    {
        FVertexID Vertices[UE_ARRAY_COUNT(Profile)];
        FVector2f Coordinates[UE_ARRAY_COUNT(Profile)];
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Profile); ++Index)
        {
            const int32 Point = Ring == 0 ? UE_ARRAY_COUNT(Profile) - 1 - Index : Index;
            Vertices[Index] = Rings[Ring][Point];
            Coordinates[Index] = (Profile[Point] + FVector2f(1, 1)) * 0.5f;
        }
        AddFace(Vertices, Coordinates);
    }

    UPackage* Package = CreatePackage(Path);
    UStaticMesh* Mesh = NewObject<UStaticMesh>(Package, Name, RF_Public | RF_Standalone);
    Mesh->GetStaticMaterials().Add(FStaticMaterial(&Material, Slot, Slot));
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    const TArray<const FMeshDescription*> Lods{&Description};
    if (!Mesh->BuildFromMeshDescriptions(Lods, Build))
    {
        return nullptr;
    }
    Mesh->GetSourceModel(0).BuildSettings.bGenerateLightmapUVs = true;
    Mesh->PostEditChange();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString File = FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension());
    return UPackage::SavePackage(Package, Mesh, *File, Args) ? Mesh : nullptr;
}
#endif
