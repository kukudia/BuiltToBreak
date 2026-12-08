// Saves real editable UE materials for the four source structural finishes.
#include "Build/Editor/BTBBakeStructuralMaterialsCommandlet.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

namespace
{
struct FSurface
{
    const TCHAR* Id;
    FLinearColor Color;
    float Roughness;
    float Metallic;
    float Opacity;
};

// Every finish renders through instanced static meshes for workshop blocks, hull parts and
// structures, so the usage flag is part of the asset contract rather than an editor preference.
void EnsureInstancedUsage(UMaterial& Material, bool& bOutChanged)
{
    if (!Material.GetUsageByFlag(MATUSAGE_InstancedStaticMeshes))
    {
        Material.SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
        bOutChanged = true;
    }
}

bool SaveStructuralSurface(const FSurface& Surface)
{
    const FString Name = FString(TEXT("M_Structure_")) + Surface.Id;
    const FString Path = TEXT("/Game/BTB/Art/Structure/") + Name;
    const FString ObjectPath = Path + TEXT(".") + Name;
    UMaterial* Material = nullptr;
    bool bChanged = false;
    if (FPackageName::DoesPackageExist(Path))
    {
        Material = LoadObject<UMaterial>(nullptr, *ObjectPath);
        if (!Material)
        {
            return false;
        }
        // An earlier bake could exist without the instancing flag; repairing it in place keeps
        // re-running the commandlet repeatable instead of leaving a silently broken surface.
        EnsureInstancedUsage(*Material, bChanged);
    }
    else
    {
        UPackage* NewPackage = CreatePackage(*Path);
        Material = NewObject<UMaterial>(NewPackage, *Name, RF_Public | RF_Standalone);
        auto* Color = NewObject<UMaterialExpressionVectorParameter>(Material);
        Color->ParameterName = TEXT("BaseColor");
        Color->DefaultValue = Surface.Color;
        Color->MaterialExpressionEditorX = -400;
        Material->GetExpressionCollection().AddExpression(Color);
        auto* Data = Material->GetEditorOnlyData();
        Data->BaseColor.Connect(0, Color);
        const auto MakeScalar = [Material](const TCHAR* ScalarName, float Value, int32 Row)
        {
            auto* Node = NewObject<UMaterialExpressionScalarParameter>(Material);
            Node->ParameterName = ScalarName;
            Node->DefaultValue = Value;
            Node->MaterialExpressionEditorX = -400;
            Node->MaterialExpressionEditorY = 170 * Row;
            Material->GetExpressionCollection().AddExpression(Node);
            return Node;
        };
        Data->Roughness.Connect(0, MakeScalar(TEXT("Roughness"), Surface.Roughness, 1));
        if (Surface.Opacity < 1.0f)
        {
            Material->BlendMode = BLEND_Translucent;
            Material->TranslucencyLightingMode = TLM_Surface;
            Material->TwoSided = true;
            Data->Opacity.Connect(0, MakeScalar(TEXT("Opacity"), Surface.Opacity, 2));
        }
        else
        {
            Data->Metallic.Connect(0, MakeScalar(TEXT("Metallic"), Surface.Metallic, 2));
        }
        EnsureInstancedUsage(*Material, bChanged);
        FAssetRegistryModule::AssetCreated(Material);
    }
    if (!bChanged)
    {
        return true;
    }
    Material->PostEditChange();
    Material->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(Material->GetPackage(), Material,
        *FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension()), Args);
}
}
#endif

int32 UBTBBakeStructuralMaterialsCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    const FSurface Surfaces[] = {
        {TEXT("metal"), {0.31f, 0.39f, 0.45f}, 0.35f, 0.75f, 1.0f},
        {TEXT("wood"), {0.35f, 0.16f, 0.065f}, 0.78f, 0.0f, 1.0f},
        {TEXT("stone"), {0.34f, 0.34f, 0.32f}, 0.87f, 0.0f, 1.0f},
        {TEXT("glass"), {0.12f, 0.55f, 0.65f}, 0.13f, 0.0f, 0.28f}
    };
    for (const auto& Surface : Surfaces)
    {
        if (!SaveStructuralSurface(Surface))
        {
            UE_LOG(LogTemp, Error, TEXT("Failed to save structural material %s"), Surface.Id);
            return 1;
        }
    }
    return 0;
#else
    return 1;
#endif
}
