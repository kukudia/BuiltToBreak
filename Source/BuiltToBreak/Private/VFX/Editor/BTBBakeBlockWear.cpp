// Bake an editable, transparent char layer. UV distortion and crack growth share a stable part seed.
#include "VFX/Editor/BTBBakeBlockWear.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

bool BakeBTBBlockWear()
{
    const TCHAR* Path = TEXT("/Game/BTB/Art/VFX/Destruction/Debris/M_BlockWear");
    if (FPackageName::DoesPackageExist(Path))
    {
        return LoadObject<UMaterial>(nullptr, TEXT("/Game/BTB/Art/VFX/Destruction/Debris/M_BlockWear.M_BlockWear")) != nullptr;
    }
    auto* Material = NewObject<UMaterial>(CreatePackage(Path), TEXT("M_BlockWear"), RF_Public | RF_Standalone);
    Material->BlendMode = BLEND_Translucent;
    Material->SetShadingModel(MSM_Unlit);
    Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
    auto* UV = NewObject<UMaterialExpressionTextureCoordinate>(Material);
    auto* Wear = NewObject<UMaterialExpressionPerInstanceCustomData>(Material);
    Wear->ConstDefaultValue = 0.85f;
    Wear->DataIndex = 0;
    auto* Seed = NewObject<UMaterialExpressionPerInstanceCustomData>(Material);
    Seed->DataIndex = 1;
    auto* Pattern = NewObject<UMaterialExpressionCustom>(Material);
    Pattern->Description = TEXT("Scorched edges and incandescent fissures");
    Pattern->OutputType = CMOT_Float3;
    auto& Alpha = Pattern->AdditionalOutputs.AddDefaulted_GetRef();
    Alpha.OutputName = TEXT("Coverage");
    Alpha.OutputType = CMOT_Float1;
    UMaterialExpression* Inputs[] = {UV, Wear, Seed};
    const TCHAR* Names[] = {TEXT("Coord"), TEXT("Damage"), TEXT("OffsetSeed")};
    Pattern->Inputs.SetNum(3);
    for (int32 Index = 0; Index < 3; ++Index)
    {
        Inputs[Index]->MaterialExpressionEditorX = -720;
        Inputs[Index]->MaterialExpressionEditorY = Index * 170;
        Material->GetExpressionCollection().AddExpression(Inputs[Index]);
        Pattern->Inputs[Index].InputName = Names[Index];
        Pattern->Inputs[Index].Input.Connect(0, Inputs[Index]);
    }
    Pattern->MaterialExpressionEditorX = -370;
    Pattern->RebuildOutputs();
    Pattern->Code = TEXT(R"(
float2 p = Coord * 3.6 + OffsetSeed * float2(37,13);
p += 0.048*sin(p.yx*12 + sin(p*7)) + 0.014*sin(p.yx*43);
float2 cell = floor(p);
float2 f = frac(p);
float a = 8, b = 8;
[unroll] for(int y=-1;y<=1;y++)
[unroll] for(int x=-1;x<=1;x++){
    float2 g = float2(x,y);
    float2 q = cell+g;
    float2 h = frac(sin(float2(dot(q,float2(127.1,311.7)), dot(q,float2(269.5,183.3))))*43758.5453);
    float d = length(g+0.12+0.76*h-f);
    b = min(b,max(a,d));
    a = min(a,d);
}
float edge = b-a;
float growth = smoothstep(0.24,0.65,Damage+0.24*sin(p.x*2+p.y)*sin(p.y*2.4)+0.18*a);
float bevel = 1-smoothstep(0.01,0.036+0.09*Damage,edge);
float burn = 1-smoothstep(0.04,0.38,edge);
float core = 1-smoothstep(0.002,0.024+0.018*Damage,edge);
float heat = smoothstep(0.52,0.96,Damage) * (0.55+0.45*sin(4*p.y+p.x));
Coverage = saturate(0.36*Damage + growth*(bevel+burn*0.48));
return float3(0.009,0.006,0.005) + heat * (float3(6,0.72,0.025)*core+float3(0.52,0.033,0.001)*bevel);
)");
    Material->GetExpressionCollection().AddExpression(Pattern);
    Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Pattern);
    Material->GetEditorOnlyData()->Opacity.Connect(1, Pattern);
    Material->PostEditChange();
    FAssetRegistryModule::AssetCreated(Material);
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(Material->GetPackage(), Material,
        *FPackageName::LongPackageNameToFilename(Path, TEXT(".uasset")), Args);
}
#endif
