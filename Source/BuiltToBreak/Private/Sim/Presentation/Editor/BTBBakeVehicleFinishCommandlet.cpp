// Creates the shared opaque hull finish used by the instanced vehicle renderer.
#include "Sim/Presentation/Editor/BTBBakeVehicleFinishCommandlet.h"

#if WITH_EDITOR
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#endif

UBTBBakeVehicleFinishCommandlet::UBTBBakeVehicleFinishCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBTBBakeVehicleFinishCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    const TCHAR* Path = TEXT("/Game/BTB/Vehicles/Materials/M_HullFinish");
    if (FPackageName::DoesPackageExist(Path))
    {
        return 0;
    }

    UPackage* Package = CreatePackage(Path);
    UMaterial* Material = NewObject<UMaterial>(Package, TEXT("M_HullFinish"), RF_Public | RF_Standalone);
    auto& Expressions = Material->GetExpressionCollection();
    auto* Tint = NewObject<UMaterialExpressionPerInstanceCustomData3Vector>(Material);
    Tint->DataIndex = 0;
    Tint->ConstDefaultValue = FLinearColor(0.33f, 0.38f, 0.39f);
    auto* UV = NewObject<UMaterialExpressionTextureCoordinate>(Material);
    auto* Panel = NewObject<UMaterialExpressionCustom>(Material);
    Panel->Description = TEXT("Recessed panel border");
    Panel->OutputType = CMOT_Float3;
    Panel->Inputs.SetNum(2);
    Panel->Inputs[0].InputName = TEXT("Tint");
    Panel->Inputs[0].Input.Connect(0, Tint);
    Panel->Inputs[1].InputName = TEXT("UV");
    Panel->Inputs[1].Input.Connect(0, UV);
    Panel->Code = TEXT("float2 p = abs(frac(UV) - 0.5);\n"
        "float edge = max(p.x, p.y);\n"
        "float seam = smoothstep(0.414, 0.428, edge) * (1 - smoothstep(0.446, 0.460, edge));\n"
        "return Tint * (1.0 - 0.33 * seam - 0.12 * smoothstep(0.465, 0.485, edge));");
    Expressions.AddExpression(Tint);
    Expressions.AddExpression(UV);
    Expressions.AddExpression(Panel);
    auto* Roughness = NewObject<UMaterialExpressionConstant>(Material);
    Roughness->R = 0.54f;
    auto* Metalness = NewObject<UMaterialExpressionConstant>(Material);
    Metalness->R = 0.24f;
    Expressions.AddExpression(Roughness);
    Expressions.AddExpression(Metalness);
    auto* Data = Material->GetEditorOnlyData();
    Data->BaseColor.Connect(0, Panel);
    Data->Roughness.Connect(0, Roughness);
    Data->Metallic.Connect(0, Metalness);
    Material->SetMaterialUsage(MATUSAGE_InstancedStaticMeshes);
    Material->PostEditChange();

    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString File = FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(Package, Material, *File, Args))
    {
        UE_LOG(LogTemp, Error, TEXT("Could not save the shared vehicle material."));
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("Saved %s"), Path);
    return 0;
#else
    return 1;
#endif
}
