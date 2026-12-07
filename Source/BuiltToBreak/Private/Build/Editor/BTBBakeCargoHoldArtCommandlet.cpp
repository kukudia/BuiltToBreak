// Rebuilds the HY-Sandbox storage silhouettes from centimeter recipes: rails, base, panes and ticks.
#include "Build/Editor/BTBBakeCargoHoldArtCommandlet.h"

#if WITH_EDITOR
#include "Build/PartArt.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "StaticMeshAttributes.h"
#include "UObject/SavePackage.h"

namespace
{
bool SaveCargoArtAsset(UObject& Asset)
{
    FAssetRegistryModule::AssetCreated(&Asset);
    const FString Filename = FPackageName::LongPackageNameToFilename(
        Asset.GetPackage()->GetName(), FPackageName::GetAssetPackageExtension());
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(Asset.GetPackage(), &Asset, *Filename, Args);
}

UMaterial* LoadOrBakeFinish(const TCHAR* Name, const FLinearColor& Color, float Opacity, bool bVerify)
{
    const FString Path = FString(TEXT("/Game/BTB/Art/Cargo/")) + Name;
    if (FPackageName::DoesPackageExist(Path))
    {
        return LoadObject<UMaterial>(nullptr, *(Path + TEXT(".") + Name));
    }
    if (bVerify)
    {
        return nullptr;
    }
    auto* Material = NewObject<UMaterial>(CreatePackage(*Path), Name, RF_Public | RF_Standalone);
    auto* Tint = NewObject<UMaterialExpressionConstant3Vector>(Material);
    Tint->Constant = Color;
    Material->GetExpressionCollection().AddExpression(Tint);
    auto* Data = Material->GetEditorOnlyData();
    Data->BaseColor.Connect(0, Tint);
    if (Opacity < 1.0f)
    {
        Material->BlendMode = BLEND_Translucent;
        Material->TranslucencyLightingMode = TLM_Surface;
        Material->TwoSided = true;
        auto* Alpha = NewObject<UMaterialExpressionConstant>(Material);
        Alpha->R = Opacity;
        Material->GetExpressionCollection().AddExpression(Alpha);
        Data->Opacity.Connect(0, Alpha);
    }
    Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
    Material->PostEditChange();
    return SaveCargoArtAsset(*Material) ? Material : nullptr;
}

void AddBox(FMeshDescription& Description, FStaticMeshAttributes& Attributes, FPolygonGroupID Group,
    const FVector3f& Center, const FVector3f& Size)
{
    auto Positions = Attributes.GetVertexPositions();
    auto UV = Attributes.GetVertexInstanceUVs();
    auto Normals = Attributes.GetVertexInstanceNormals();
    auto Tangents = Attributes.GetVertexInstanceTangents();
    auto Signs = Attributes.GetVertexInstanceBinormalSigns();
    const FVector3f Half = Size * 0.5f;
    constexpr float SignsU[] = {-1, -1, 1, 1};
    constexpr float SignsV[] = {-1, 1, 1, -1};
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        const int32 U = (Axis + 1) % 3;
        const int32 V = (Axis + 2) % 3;
        for (const float FaceSign : {-1.0f, 1.0f})
        {
            FVector3f Normal = FVector3f::ZeroVector;
            FVector3f Tangent = FVector3f::ZeroVector;
            Normal[Axis] = FaceSign;
            Tangent[U] = FaceSign;
            FVertexInstanceID Corners[4];
            for (int32 Index = 0; Index < 4; ++Index)
            {
                FVector3f Point = Center;
                Point[Axis] += FaceSign * Half[Axis];
                Point[U] += FaceSign * SignsU[Index] * Half[U];
                Point[V] += SignsV[Index] * Half[V];
                const FVertexID Vertex = Description.CreateVertex();
                Positions[Vertex] = Point;
                Corners[Index] = Description.CreateVertexInstance(Vertex);
                Normals[Corners[Index]] = Normal;
                Tangents[Corners[Index]] = Tangent;
                Signs[Corners[Index]] = 1.0f;
                UV.Set(Corners[Index], 0, FVector2f(SignsU[Index], SignsV[Index]) * 0.5f + FVector2f(0.5f));
            }
            Description.CreatePolygon(Group, MakeArrayView(Corners));
        }
    }
}

bool BakeHold(const TCHAR* Part, float Cells, UMaterial& Frame, UMaterial& Glass, UMaterial& Accent, bool bVerify)
{
    const FString Prefab = FString(Part) + TEXT(".prefab");
    const FString Path = BTB::PartArt::MeshPackage(Prefab);
    if (FPackageName::DoesPackageExist(Path) || bVerify)
    {
        const auto* Mesh = BTB::PartArt::LoadMesh(Prefab);
        return Mesh && Mesh->GetStaticMaterials().Num() == 3 &&
            Mesh->GetMaterial(0) == &Frame && Mesh->GetMaterial(1) == &Glass && Mesh->GetMaterial(2) == &Accent &&
            Mesh->GetBounds().BoxExtent.Equals(FVector(48.0 * Cells), 0.01);
    }

    FMeshDescription Description;
    FStaticMeshAttributes Attributes(Description);
    Attributes.Register();
    Attributes.GetVertexInstanceUVs().SetNumChannels(1);
    const FName Slots[] = {TEXT("Frame"), TEXT("Glass"), TEXT("Markings")};
    FPolygonGroupID Groups[3];
    for (int32 Slot = 0; Slot < UE_ARRAY_COUNT(Slots); ++Slot)
    {
        Groups[Slot] = Description.CreatePolygonGroup();
        Attributes.GetPolygonGroupMaterialSlotNames()[Groups[Slot]] = Slots[Slot];
    }

    const float Rail = 6.5f * Cells;
    const float RailCenter = 48.0f * Cells - Rail * 0.5f;
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        FVector3f Size(Rail);
        Size[Axis] = 96.0f * Cells;
        for (const float U : {-RailCenter, RailCenter})
        {
            for (const float V : {-RailCenter, RailCenter})
            {
                FVector3f Center = FVector3f::ZeroVector;
                Center[(Axis + 1) % 3] = U;
                Center[(Axis + 2) % 3] = V;
                AddBox(Description, Attributes, Groups[0], Center, Size);
            }
        }
    }
    AddBox(Description, Attributes, Groups[0], FVector3f(0, 0, -RailCenter),
        FVector3f(89.0f * Cells, 89.0f * Cells, Rail));
    for (int32 Axis = 0; Axis < 2; ++Axis)
    {
        FVector3f Size(87.0f * Cells);
        Size[Axis] = 1.8f;
        for (const float Direction : {-1.0f, 1.0f})
        {
            FVector3f Center = FVector3f::ZeroVector;
            Center[Axis] = Direction * (RailCenter - 1.0f);
            AddBox(Description, Attributes, Groups[1], Center, Size);
        }
    }
    AddBox(Description, Attributes, Groups[2], FVector3f(46.5f * Cells, 0, RailCenter - 4.0f * Cells),
        FVector3f(2.0f, 50.0f * Cells, 3.5f * Cells));
    if (Cells == 1.0f)
    {
        for (const float Height : {-25.0f, -9.0f, 7.0f, 23.0f})
        {
            AddBox(Description, Attributes, Groups[2], FVector3f(46.5f, 29.0f, Height),
                FVector3f(2.0f, 13.0f, 1.8f));
        }
    }

    auto* Mesh = NewObject<UStaticMesh>(CreatePackage(*Path), *FPackageName::GetLongPackageAssetName(Path),
        RF_Public | RF_Standalone);
    UMaterial* Materials[] = {&Frame, &Glass, &Accent};
    for (int32 Slot = 0; Slot < UE_ARRAY_COUNT(Slots); ++Slot)
    {
        Mesh->GetStaticMaterials().Add(FStaticMaterial(Materials[Slot], Slots[Slot], Slots[Slot]));
    }
    const TArray<const FMeshDescription*> Lods{&Description};
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    if (!Mesh->BuildFromMeshDescriptions(Lods, Build))
    {
        return false;
    }
    Mesh->PostEditChange();
    return SaveCargoArtAsset(*Mesh);
}
}
#endif

int32 UBTBBakeCargoHoldArtCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    const bool bVerify = FParse::Param(*Params, TEXT("VerifyOnly"));
    auto* Frame = LoadOrBakeFinish(TEXT("M_CargoFrame"), {0.08f, 0.15f, 0.19f}, 1.0f, bVerify);
    auto* Glass = LoadOrBakeFinish(TEXT("M_CargoGlass"), {0.15f, 0.45f, 0.55f}, 0.23f, bVerify);
    auto* Cyan = LoadOrBakeFinish(TEXT("M_CargoMarkings"), {0.08f, 0.70f, 0.86f}, 1.0f, bVerify);
    auto* Gold = LoadOrBakeFinish(TEXT("M_CoinMarkings"), {0.85f, 0.48f, 0.08f}, 1.0f, bVerify);
    auto* Violet = LoadOrBakeFinish(TEXT("M_TechnologyMarkings"), {0.54f, 0.20f, 0.86f}, 1.0f, bVerify);
    if (Frame && Glass && Cyan && Gold && Violet &&
        BakeHold(TEXT("CargoHold"), 2.0f, *Frame, *Glass, *Cyan, bVerify) &&
        BakeHold(TEXT("CoinHold"), 1.0f, *Frame, *Glass, *Gold, bVerify) &&
        BakeHold(TEXT("TechnologyHold"), 1.0f, *Frame, *Glass, *Violet, bVerify))
    {
        UE_LOG(LogTemp, Display, TEXT("Cargo hold Art assets %s."), bVerify ? TEXT("verified") : TEXT("baked"));
        return 0;
    }
    UE_LOG(LogTemp, Error, TEXT("Cargo hold Art assets could not be baked or verified."));
#endif
    return 1;
}
