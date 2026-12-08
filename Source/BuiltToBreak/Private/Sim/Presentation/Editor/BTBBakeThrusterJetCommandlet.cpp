// Keeps the editable UE assets reproducible without imported textures or meshes.
#include "Sim/Presentation/Editor/BTBBakeThrusterJetCommandlet.h"

#if WITH_EDITOR
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "StaticMeshAttributes.h"
#include "UObject/SavePackage.h"

namespace
{
bool SaveJetAsset(UObject& Asset)
{
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    UPackage* Package = Asset.GetOutermost();
    const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(),
        FPackageName::GetAssetPackageExtension());
    return UPackage::SavePackage(Package, &Asset, *Filename, Args);
}

UMaterial* BakeJetMaterial()
{
    const TCHAR* Path = TEXT("/Game/BTB/Vehicles/FX/M_ThrusterJet");
    if (FPackageName::DoesPackageExist(Path))
    {
        return LoadObject<UMaterial>(nullptr, TEXT("/Game/BTB/Vehicles/FX/M_ThrusterJet.M_ThrusterJet"));
    }
    auto* Material = NewObject<UMaterial>(CreatePackage(Path), TEXT("M_ThrusterJet"), RF_Public | RF_Standalone);
    Material->BlendMode = BLEND_Additive;
    Material->SetShadingModel(MSM_Unlit);
    Material->TwoSided = true;
    auto& Graph = Material->GetExpressionCollection();
    auto* UV = NewObject<UMaterialExpressionTextureCoordinate>(Material);
    auto* Time = NewObject<UMaterialExpressionTime>(Material);
    auto* Tint = NewObject<UMaterialExpressionVectorParameter>(Material);
    Tint->ParameterName = TEXT("Plume color");
    Tint->DefaultValue = FLinearColor(0.12f, 0.56f, 1.0f);
    auto* Exposure = NewObject<UMaterialExpressionScalarParameter>(Material);
    Exposure->ParameterName = TEXT("Plume brightness");
    Exposure->DefaultValue = 4.0f;
    auto* Plume = NewObject<UMaterialExpressionCustom>(Material);
    Plume->Description = TEXT("Soft tapered ion plume and pulsing core");
    Plume->OutputType = CMOT_Float3;
    Plume->Inputs.SetNum(4);
    const FName Names[] = {TEXT("UV"), TEXT("TimeS"), TEXT("Tint"), TEXT("Exposure")};
    UMaterialExpression* Inputs[] = {UV, Time, Tint, Exposure};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Inputs); ++Index)
    {
        Plume->Inputs[Index].InputName = Names[Index];
        Plume->Inputs[Index].Input.Connect(0, Inputs[Index]);
        Inputs[Index]->MaterialExpressionEditorY = Index * 110;
        Graph.AddExpression(Inputs[Index]);
    }
    Plume->MaterialExpressionEditorX = 310;
    Plume->Code = TEXT(
        "float x = UV.x;\n"
        "float y = abs(UV.y * 2 - 1);\n"
        "float taper = lerp(0.92, 0.12, x);\n"
        "float falloff = (1 - smoothstep(0.14, 1.0, y / taper)) * (1 - smoothstep(0.16, 1.0, x));\n"
        "float pulse = 0.91 + 0.09 * sin(52 * x - 36 * TimeS);\n"
        "float core = (1 - smoothstep(0.05, 0.32, y)) * (1 - smoothstep(0, 0.33, x));\n"
        "return Exposure * pulse * (Tint * falloff + float3(0.56, 0.77, 1) * core);");
    Graph.AddExpression(Plume);
    Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Plume);
    Material->SetMaterialUsage(MATUSAGE_InstancedStaticMeshes);
    Material->PostEditChange();
    return SaveJetAsset(*Material) ? Material : nullptr;
}

bool BakeJetMesh(UMaterial& Material)
{
    const TCHAR* Path = TEXT("/Game/BTB/Vehicles/FX/SM_ThrusterJet");
    if (FPackageName::DoesPackageExist(Path))
    {
        return true;
    }
    FMeshDescription MeshData;
    FStaticMeshAttributes Attributes(MeshData);
    Attributes.Register();
    auto Positions = Attributes.GetVertexPositions();
    auto UVs = Attributes.GetVertexInstanceUVs();
    UVs.SetNumChannels(1);
    const FName Slot(TEXT("Plume"));
    const auto Group = MeshData.CreatePolygonGroup();
    Attributes.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
    const FVector2f Coordinates[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    // Three crossing cards retain coverage from an orbiting camera. +X is exhaust, the pivot is the nozzle.
    for (int32 Card = 0; Card < 3; ++Card)
    {
        const float Angle = Card * UE_PI / 3.0f;
        TArray<FVertexInstanceID, TInlineAllocator<4>> Face;
        for (const FVector2f& Coord : Coordinates)
        {
            const auto Vertex = MeshData.CreateVertex();
            const float Edge = (Coord.Y - 0.5f) * 100.0f;
            Positions[Vertex] = FVector3f(Coord.X * 100.0f, Edge * FMath::Cos(Angle), Edge * FMath::Sin(Angle));
            const auto Instance = MeshData.CreateVertexInstance(Vertex);
            UVs.Set(Instance, 0, Coord);
            Face.Add(Instance);
        }
        MeshData.CreatePolygon(Group, Face);
    }
    auto* Mesh = NewObject<UStaticMesh>(CreatePackage(Path), TEXT("SM_ThrusterJet"), RF_Public | RF_Standalone);
    Mesh->GetStaticMaterials().Add(FStaticMaterial(&Material, Slot, Slot));
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    const TArray<const FMeshDescription*> Lods{&MeshData};
    if (!Mesh->BuildFromMeshDescriptions(Lods, Build))
    {
        return false;
    }
    Mesh->GetSourceModel(0).BuildSettings.bGenerateLightmapUVs = false;
    Mesh->PostEditChange();
    return SaveJetAsset(*Mesh);
}
}
#endif

UBTBBakeThrusterJetCommandlet::UBTBBakeThrusterJetCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBTBBakeThrusterJetCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    if (auto* Material = BakeJetMaterial(); Material && BakeJetMesh(*Material))
    {
        UE_LOG(LogTemp, Display, TEXT("Thruster jet material and mesh are ready."));
        return 0;
    }
#endif
    return 1;
}
