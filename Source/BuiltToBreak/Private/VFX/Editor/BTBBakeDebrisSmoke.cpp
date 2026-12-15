// Bakes a two-triangle smoke card with procedural billows, per-instance fade and per-instance brightness.
#include "VFX/Editor/BTBBakeDebrisSmoke.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Misc/PackageName.h"
#include "StaticMeshAttributes.h"
#include "UObject/SavePackage.h"

namespace
{
constexpr const TCHAR* SmokeMaterialPackage = TEXT("/Game/BTB/Art/VFX/Destruction/Debris/M_DebrisSmoke");
constexpr const TCHAR* SmokeMaterialObject = TEXT("/Game/BTB/Art/VFX/Destruction/Debris/M_DebrisSmoke.M_DebrisSmoke");
constexpr const TCHAR* SmokeMeshPackage = TEXT("/Game/BTB/Art/VFX/Destruction/Debris/SM_DebrisSmoke");
constexpr const TCHAR* SmokeMeshObject = TEXT("/Game/BTB/Art/VFX/Destruction/Debris/SM_DebrisSmoke.SM_DebrisSmoke");

bool SaveSmokeAsset(UObject& Asset)
{
    FAssetRegistryModule::AssetCreated(&Asset);
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(Asset.GetPackage(), &Asset,
        *FPackageName::LongPackageNameToFilename(Asset.GetPackage()->GetName(), TEXT(".uasset")), Args);
}

UMaterialExpressionPerInstanceCustomData* FindCustomData(UMaterial& Material, int32 DataIndex)
{
    for (UMaterialExpression* Expression : Material.GetExpressionCollection().Expressions)
    {
        auto* CustomData = Cast<UMaterialExpressionPerInstanceCustomData>(Expression);
        if (CustomData && CustomData->DataIndex == DataIndex)
        {
            return CustomData;
        }
    }
    return nullptr;
}

// Multiplies the existing emissive color by per-instance custom data 1 (0.65..1.25 by default).
// The multiply is additive to the graph, so existing authored nodes and parameters remain editable.
void AddBrightnessShading(UMaterial& Material, UMaterialExpression& BaseColor)
{
    auto& Graph = Material.GetExpressionCollection();
    auto* Brightness = NewObject<UMaterialExpressionPerInstanceCustomData>(&Material);
    Brightness->DataIndex = 1;
    Brightness->ConstDefaultValue = 1.0f;
    Brightness->MaterialExpressionEditorX = 280;
    Brightness->MaterialExpressionEditorY = 260;
    auto* Shade = NewObject<UMaterialExpressionMultiply>(&Material);
    Shade->A.Connect(0, &BaseColor);
    Shade->B.Connect(0, Brightness);
    Shade->MaterialExpressionEditorX = 520;
    Shade->MaterialExpressionEditorY = 80;
    Graph.AddExpression(Brightness);
    Graph.AddExpression(Shade);
    Material.GetEditorOnlyData()->EmissiveColor.Connect(0, Shade);
}

UMaterial* NewSmokeMaterial()
{
    auto* Material = NewObject<UMaterial>(CreatePackage(SmokeMaterialPackage), TEXT("M_DebrisSmoke"),
        RF_Public | RF_Standalone);
    Material->BlendMode = BLEND_Translucent;
    Material->SetShadingModel(MSM_Unlit);
    Material->TwoSided = true;
    Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
    auto* UV = NewObject<UMaterialExpressionTextureCoordinate>(Material);
    auto* Fade = NewObject<UMaterialExpressionPerInstanceCustomData>(Material);
    Fade->DataIndex = 0;
    Fade->ConstDefaultValue = 1.0f;
    auto* Brightness = NewObject<UMaterialExpressionPerInstanceCustomData>(Material);
    Brightness->DataIndex = 1;
    Brightness->ConstDefaultValue = 1.0f;
    auto* Tint = NewObject<UMaterialExpressionVectorParameter>(Material);
    Tint->ParameterName = TEXT("SmokeColor");
    Tint->DefaultValue = FLinearColor(0.13f, 0.15f, 0.18f);
    auto* Shape = NewObject<UMaterialExpressionCustom>(Material);
    Shape->OutputType = CMOT_Float1;
    Shape->Description = TEXT("Soft turbulent smoke silhouette, independent of external textures");
    Shape->Inputs.SetNum(2);
    Shape->Inputs[0].InputName = TEXT("UV");
    Shape->Inputs[0].Input.Connect(0, UV);
    Shape->Inputs[1].InputName = TEXT("Fade");
    Shape->Inputs[1].Input.Connect(0, Fade);
    Shape->Code = TEXT("float2 p=UV*2-1;\n"
        "float billow=sin(p.x*9+sin(p.y*7))*sin(p.y*11+p.x*3);\n"
        "float detail=sin(p.x*23+p.y*13)*sin(p.y*29-p.x*7);\n"
        "float edge=1-smoothstep(0.18,0.98,length(p)+billow*0.09);\n"
        "return saturate(edge*(0.7+0.16*billow+0.07*detail)*Fade*0.85);");
    auto* Shade = NewObject<UMaterialExpressionMultiply>(Material);
    Shade->A.Connect(0, Tint);
    Shade->B.Connect(0, Brightness);
    UMaterialExpression* Nodes[] = {UV, Fade, Brightness, Tint, Shape, Shade};
    for (UMaterialExpression* Node : Nodes)
    {
        Material->GetExpressionCollection().AddExpression(Node);
    }
    Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Shade);
    Material->GetEditorOnlyData()->Opacity.Connect(0, Shape);
    Material->PostEditChange();
    return SaveSmokeAsset(*Material) ? Material : nullptr;
}

UMaterial* BakeMaterial()
{
    if (!FPackageName::DoesPackageExist(SmokeMaterialPackage))
    {
        return NewSmokeMaterial();
    }
    auto* Existing = LoadObject<UMaterial>(nullptr, SmokeMaterialObject);
    if (!Existing)
    {
        return nullptr;
    }
    // One-time upgrade for the V3 material, which only read custom data 0 (fade). An authored graph
    // already reading custom data 1 is preserved untouched.
    if (FindCustomData(*Existing, 1))
    {
        return Existing;
    }
    UMaterialExpression* Emissive = Existing->GetEditorOnlyData()->EmissiveColor.Expression;
    if (!Emissive)
    {
        UE_LOG(LogTemp, Warning, TEXT("M_DebrisSmoke has no emissive source; preserving the authored graph."));
        return Existing;
    }
    AddBrightnessShading(*Existing, *Emissive);
    Existing->PostEditChange();
    return SaveSmokeAsset(*Existing) ? Existing : nullptr;
}
}

UStaticMesh* BakeBTBDebrisSmoke()
{
    // Always ensure the material reads per-instance brightness, even when the smoke card already exists.
    UMaterial* Material = BakeMaterial();
    if (!Material)
    {
        return nullptr;
    }
    if (FPackageName::DoesPackageExist(SmokeMeshPackage))
    {
        return LoadObject<UStaticMesh>(nullptr, SmokeMeshObject);
    }
    FMeshDescription Data;
    FStaticMeshAttributes Attributes(Data);
    Attributes.Register();
    auto Positions = Attributes.GetVertexPositions();
    auto UVs = Attributes.GetVertexInstanceUVs();
    UVs.SetNumChannels(1);
    const auto Group = Data.CreatePolygonGroup();
    Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Smoke");
    TArray<FVertexInstanceID, TInlineAllocator<4>> Face;
    for (const FVector2f Coord : {FVector2f(0, 0), FVector2f(1, 0), FVector2f(1, 1), FVector2f(0, 1)})
    {
        const auto Vertex = Data.CreateVertex();
        Positions[Vertex] = FVector3f(0, (Coord.X - 0.5f) * 100, (Coord.Y - 0.5f) * 100);
        const auto Instance = Data.CreateVertexInstance(Vertex);
        UVs.Set(Instance, 0, Coord);
        Face.Add(Instance);
    }
    Data.CreatePolygon(Group, Face);
    auto* Mesh = NewObject<UStaticMesh>(CreatePackage(SmokeMeshPackage), TEXT("SM_DebrisSmoke"),
        RF_Public | RF_Standalone);
    Mesh->GetStaticMaterials().Add(FStaticMaterial(Material));
    const TArray<const FMeshDescription*> Lods{&Data};
    if (!Mesh->BuildFromMeshDescriptions(Lods, UStaticMesh::FBuildMeshDescriptionsParams{}))
    {
        return nullptr;
    }
    Mesh->PostEditChange();
    return SaveSmokeAsset(*Mesh) ? Mesh : nullptr;
}
#endif
