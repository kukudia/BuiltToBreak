// Creates the shared opaque hull finish used by the instanced vehicle renderer.
#include "Sim/Presentation/Editor/BTBBakeVehicleFinishCommandlet.h"

#if WITH_EDITOR
#include "Materials/Material.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "Materials/MaterialExpressionPreSkinnedNormal.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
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
    const bool bExisting = FPackageName::DoesPackageExist(Path);
    UPackage* Package = bExisting ? LoadPackage(nullptr, Path, LOAD_None) : CreatePackage(Path);
    if (!Package)
    {
        return 1;
    }
    UMaterial* Material = bExisting ? FindObject<UMaterial>(Package, TEXT("M_HullFinish")) :
        NewObject<UMaterial>(Package, TEXT("M_HullFinish"), RF_Public | RF_Standalone);
    if (!Material)
    {
        return 1;
    }
    auto& Expressions = Material->GetExpressionCollection();
    if (!bExisting)
    {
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
    }
    // Upgrade only the original panel UV input; keep authored shading and scalar adjustments.
    auto* Border = Cast<UMaterialExpressionCustom>(Material->GetEditorOnlyData()->BaseColor.Expression);
    if (!Border || Border->Inputs.Num() < 2 || Border->Inputs[1].InputName != TEXT("UV"))
    {
        UE_LOG(LogTemp, Error, TEXT("Unexpected hull panel graph"));
        return 1;
    }
    if (Cast<UMaterialExpressionVertexInterpolator>(Border->Inputs[1].Input.Expression))
    {
        return 0;
    }
    auto* Counts = NewObject<UMaterialExpressionPerInstanceCustomData3Vector>(Material);
    Counts->DataIndex = 3;
    Counts->ConstDefaultValue = FLinearColor::White;
    auto* Local = NewObject<UMaterialExpressionPreSkinnedPosition>(Material);
    auto* Normal = NewObject<UMaterialExpressionPreSkinnedNormal>(Material);
    auto* Mapping = NewObject<UMaterialExpressionCustom>(Material);
    Mapping->Description = TEXT("Brick face UV before panel shading");
    Mapping->OutputType = CMOT_Float2;
    Mapping->Inputs.SetNum(4);
    UMaterialExpression* Nodes[] = {Counts, Local, Normal, Border->Inputs[1].Input.Expression};
    const TCHAR* Names[] = {TEXT("Tiles"), TEXT("CubePos"), TEXT("FaceN"), TEXT("OriginalUV")};
    for (int32 I = 0; I < 4; ++I)
    {
        Mapping->Inputs[I].InputName = Names[I];
        Mapping->Inputs[I].Input.Connect(0, Nodes[I]);
        if (I < 3)
        {
            Expressions.AddExpression(Nodes[I]);
            Nodes[I]->MaterialExpressionEditorX = -1250;
            Nodes[I]->MaterialExpressionEditorY = 250 + 200 * I;
        }
    }
    // Project on the unscaled metre cube. Interpolate continuous coordinates before frac in the pixel shader.
    Mapping->Code = TEXT("if (all(Tiles < 1.5)) return OriginalUV.xy;\n"
        "float3 q = (CubePos.xyz * 0.01 + 0.5) * Tiles.xyz;\n"
        "return abs(FaceN.x) > 0.5 ? q.yz : (abs(FaceN.y) > 0.5 ? q.xz : q.xy);");
    auto* Varying = NewObject<UMaterialExpressionVertexInterpolator>(Material);
    Varying->Input.Connect(0, Mapping);
    Mapping->MaterialExpressionEditorX = -800;
    Mapping->MaterialExpressionEditorY = 300;
    Varying->MaterialExpressionEditorX = -400;
    Varying->MaterialExpressionEditorY = 300;
    Expressions.AddExpression(Mapping);
    Expressions.AddExpression(Varying);
    Border->Inputs[1].Input.Connect(0, Varying);
    Material->MarkPackageDirty();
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
