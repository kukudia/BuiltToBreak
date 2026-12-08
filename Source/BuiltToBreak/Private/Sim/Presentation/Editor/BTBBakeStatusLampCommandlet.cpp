// Bakes the editable lens material without overwriting manual changes.
#include "BTBBakeStatusLampCommandlet.h"

#if WITH_EDITOR
#include "Materials/Material.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#endif

UBTBBakeStatusLampCommandlet::UBTBBakeStatusLampCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBTBBakeStatusLampCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    const TCHAR* Path = TEXT("/Game/BTB/Vehicles/FX/M_StatusLamp");
    if (FPackageName::DoesPackageExist(Path))
    {
        return 0;
    }
    UPackage* Package = CreatePackage(Path);
    auto* Material = NewObject<UMaterial>(Package, TEXT("M_StatusLamp"), RF_Public | RF_Standalone);
    Material->SetShadingModel(MSM_Unlit);
    auto& Graph = Material->GetExpressionCollection();
    auto* Tint = NewObject<UMaterialExpressionVectorParameter>(Material);
    Tint->ParameterName = TEXT("Tint");
    Tint->DefaultValue = FLinearColor(0.12f, 0.8f, 1.0f);
    Graph.AddExpression(Tint);
    auto* Strength = NewObject<UMaterialExpressionScalarParameter>(Material);
    Strength->ParameterName = TEXT("Strength");
    Strength->DefaultValue = 2.8f;
    Strength->MaterialExpressionEditorY = 150;
    Graph.AddExpression(Strength);
    auto* Emission = NewObject<UMaterialExpressionMultiply>(Material);
    Emission->A.Connect(0, Tint);
    Emission->B.Connect(0, Strength);
    Emission->MaterialExpressionEditorX = 280;
    Graph.AddExpression(Emission);
    Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Emission);
    Material->PostEditChange();

    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString File = FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension());
    return UPackage::SavePackage(Package, Material, *File, Args) ? 0 : 1;
#else
    return 1;
#endif
}
