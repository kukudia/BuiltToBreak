// Authors the ambient lighting, horizon and post process for the Meridian overview.
#include "Siege/Editor/MeridianEnvironment.h"

#if WITH_EDITOR
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Siege/Hangars/BTBSiegeHangar.h"
#include "UObject/SavePackage.h"

namespace
{
UMaterialInterface* LoadMeridianMaterial(const TCHAR* Name, const FLinearColor& Color, float Roughness,
    float Metallic, bool bUnlit = false)
{
    const FString PackagePath = FString(TEXT("/Game/BTB/Maps/Materials/")) + Name;
    const FString ObjectPath = FString::Printf(TEXT("%s.%s"), *PackagePath, Name);
    if (FPackageName::DoesPackageExist(PackagePath))
    {
        UMaterialInterface* Existing = LoadObject<UMaterialInterface>(nullptr, *ObjectPath);
        if (auto* Material = Cast<UMaterial>(Existing);
            Material && !Material->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes))
        {
            // The modular hangar shell renders through an instanced mesh; older bakes missed the flag.
            Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
            Material->PostEditChange();
            FSavePackageArgs Args;
            Args.TopLevelFlags = RF_Public | RF_Standalone;
            const FString Filename = FPackageName::LongPackageNameToFilename(PackagePath,
                FPackageName::GetAssetPackageExtension());
            UPackage::SavePackage(Material->GetPackage(), Material, *Filename, Args);
        }
        return Existing;
    }

    UPackage* Package = CreatePackage(*PackagePath);
    UMaterial* Material = NewObject<UMaterial>(Package, Name, RF_Public | RF_Standalone);
    Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
    UMaterialExpressionConstant3Vector* Tint = NewObject<UMaterialExpressionConstant3Vector>(Material);
    Tint->Constant = Color;
    Material->GetExpressionCollection().AddExpression(Tint);
    if (bUnlit)
    {
        Material->SetShadingModel(MSM_Unlit);
        Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Tint);
    }
    else
    {
        Material->GetEditorOnlyData()->BaseColor.Connect(0, Tint);
        auto* RoughnessNode = NewObject<UMaterialExpressionConstant>(Material);
        RoughnessNode->R = Roughness;
        RoughnessNode->MaterialExpressionEditorY = 160;
        Material->GetExpressionCollection().AddExpression(RoughnessNode);
        Material->GetEditorOnlyData()->Roughness.Connect(0, RoughnessNode);
        auto* MetallicNode = NewObject<UMaterialExpressionConstant>(Material);
        MetallicNode->R = Metallic;
        MetallicNode->MaterialExpressionEditorY = 320;
        Material->GetExpressionCollection().AddExpression(MetallicNode);
        Material->GetEditorOnlyData()->Metallic.Connect(0, MetallicNode);
    }
    Material->PostEditChange();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(Package, Material, *Filename, Args))
    {
        UE_LOG(LogTemp, Error, TEXT("Could not save Meridian material %s."), Name);
        return nullptr;
    }
    return Material;
}

template <typename T>
T& MeridianEnvironmentActor(UWorld& World, const FName Id, const TCHAR* Label)
{
    for (TActorIterator<T> It(&World); It; ++It)
    {
        if (It->ActorHasTag(Id))
        {
            return **It;
        }
    }
    T* Actor = World.SpawnActor<T>();
    Actor->Tags.Add(Id);
    Actor->SetActorLabel(Label);
    Actor->SetFolderPath(TEXT("Environment"));
    return *Actor;
}
}

void BTB::Editor::ApplyMeridianEnvironment(UWorld& World)
{
    ADirectionalLight& Sun = MeridianEnvironmentActor<ADirectionalLight>(World, TEXT("MeridianSun"), TEXT("Sun · Morning"));
    Sun.SetActorRotation(FRotator(-22.0, 148.0, 0.0));
    UDirectionalLightComponent* SunLight = Sun.GetComponent();
    SunLight->SetMobility(EComponentMobility::Movable);
    SunLight->SetIntensity(10.0f);
    SunLight->SetLightColor(FLinearColor(1.0f, 0.86f, 0.72f));
    SunLight->SetAtmosphereSunLight(true);
    SunLight->SetAtmosphereSunLightIndex(0);
    SunLight->SetForwardShadingPriority(10);
    SunLight->SetVolumetricScatteringIntensity(0.4f);

    ADirectionalLight& Fill = MeridianEnvironmentActor<ADirectionalLight>(World, TEXT("MeridianFill"), TEXT("Fill · Cool Bounce"));
    Fill.SetActorRotation(FRotator(-36.0, 55.0, 0.0));
    UDirectionalLightComponent* FillLight = Fill.GetComponent();
    FillLight->SetMobility(EComponentMobility::Movable);
    FillLight->SetIntensity(2.8f);
    FillLight->SetLightColor(FLinearColor(0.66f, 0.79f, 1.0f));
    FillLight->SetCastShadows(false);
    FillLight->SetAtmosphereSunLight(false);
    FillLight->SetForwardShadingPriority(-1);
    FillLight->SetVolumetricScatteringIntensity(0.0f);

    MeridianEnvironmentActor<ASkyAtmosphere>(World, TEXT("MeridianAtmosphere"), TEXT("Sky Atmosphere"));
    ASkyLight& Sky = MeridianEnvironmentActor<ASkyLight>(World, TEXT("MeridianSkyLight"), TEXT("Skylight · Ambient Fill"));
    Sky.GetLightComponent()->SetMobility(EComponentMobility::Movable);
    Sky.GetLightComponent()->SetRealTimeCapture(true);
    Sky.GetLightComponent()->SetIntensity(0.9f);

    AVolumetricCloud& Clouds = MeridianEnvironmentActor<AVolumetricCloud>(World, TEXT("MeridianClouds"), TEXT("Volumetric Clouds"));
    if (UVolumetricCloudComponent* CloudLayer = Clouds.FindComponentByClass<UVolumetricCloudComponent>())
    {
        CloudLayer->SetLayerBottomAltitude(1.3f);
        CloudLayer->SetLayerHeight(2.0f);
        if (UMaterialInterface* CloudMaterial = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")))
        {
            CloudLayer->SetMaterial(CloudMaterial);
        }
    }

    AExponentialHeightFog& Fog = MeridianEnvironmentActor<AExponentialHeightFog>(World, TEXT("MeridianFog"), TEXT("Height Fog"));
    Fog.GetComponent()->SetFogDensity(0.015f);
    Fog.GetComponent()->SetFogHeightFalloff(0.25f);
    Fog.GetComponent()->SetFogInscatteringColor(FLinearColor(0.38f, 0.52f, 0.64f));
    Fog.GetComponent()->SetStartDistance(5000.0f);
    Fog.GetComponent()->SetVolumetricFog(true);
    Fog.GetComponent()->SetVolumetricFogDistance(32000.0f);
    Fog.GetComponent()->SetVolumetricFogExtinctionScale(0.45f);

    APostProcessVolume& Post = MeridianEnvironmentActor<APostProcessVolume>(World, TEXT("MeridianPost"), TEXT("Post Process · Industrial Morning"));
    Post.bUnbound = true;
    FPostProcessSettings& Grade = Post.Settings;
    Grade.bOverride_AutoExposureMinBrightness = true;
    Grade.bOverride_AutoExposureMaxBrightness = true;
    Grade.AutoExposureMinBrightness = 0.0f;
    Grade.AutoExposureMaxBrightness = 0.0f;
    Grade.bOverride_AutoExposureBias = true;
    Grade.AutoExposureBias = 0.5f;
    Grade.bOverride_ColorSaturation = true;
    Grade.ColorSaturation = FVector4(0.92, 0.96, 1.0, 0.92);
    Grade.bOverride_ColorGainShadows = true;
    Grade.ColorGainShadows = FVector4(0.91, 0.99, 1.06, 1.0);
    Grade.bOverride_BloomIntensity = true;
    Grade.BloomIntensity = 0.28f;
    Grade.bOverride_VignetteIntensity = true;
    Grade.VignetteIntensity = 0.13f;
    Grade.bOverride_MotionBlurAmount = true;
    Grade.MotionBlurAmount = 0.0f;

    // The distant ground fills the horizon but can't change gameplay collision or turret sight.
    AStaticMeshActor& Horizon = MeridianEnvironmentActor<AStaticMeshActor>(World, TEXT("MeridianHorizon"), TEXT("Horizon Ground"));
    Horizon.GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
    Horizon.GetStaticMeshComponent()->SetMaterial(0, LoadMeridianMaterial(TEXT("M_MeridianHorizon"),
        FLinearColor(0.09f, 0.12f, 0.15f), 1.0f, 0.0f, true));
    Horizon.GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Horizon.GetStaticMeshComponent()->SetCastShadow(false);
    Horizon.GetStaticMeshComponent()->SetAffectDistanceFieldLighting(false);
    Horizon.SetActorLocation(FVector(0.0, 0.0, -95.0));
    Horizon.SetActorScale3D(FVector(12000.0, 12000.0, 1.0));

    for (TActorIterator<ACameraActor> It(&World); It; ++It)
    {
        if (It->ActorHasTag(TEXT("SiegeOverview")))
        {
            const FVector ViewLocation(-13000.0, -18500.0, 8800.0);
            const FVector ViewTarget(0.0, 0.0, 1950.0);
            It->SetActorLocationAndRotation(ViewLocation, (ViewTarget - ViewLocation).Rotation());
            It->GetCameraComponent()->SetFieldOfView(68.0f);
            break;
        }
    }
}

UMaterialInterface* BTB::Editor::BakeMeridianRoofMaterial()
{
    constexpr TCHAR Path[] = TEXT("/Game/BTB/Maps/Materials/M_MeridianHangarRoof");
    constexpr TCHAR Name[] = TEXT("M_MeridianHangarRoof");
    if (FPackageName::DoesPackageExist(Path))
    {
        return LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/BTB/Maps/Materials/M_MeridianHangarRoof.M_MeridianHangarRoof"));
    }
    auto* Material = NewObject<UMaterial>(CreatePackage(Path), Name, RF_Public | RF_Standalone);
    Material->BlendMode = BLEND_Translucent;
    Material->SetShadingModel(MSM_Unlit);
    auto* Tint = NewObject<UMaterialExpressionConstant3Vector>(Material);
    Tint->Constant = FLinearColor(0.07f, 0.19f, 0.25f);
    auto* Opacity = NewObject<UMaterialExpressionScalarParameter>(Material);
    Opacity->ParameterName = TEXT("Roof Opacity");
    Opacity->DefaultValue = 0.045f;
    Opacity->MaterialExpressionEditorY = 160;
    Material->GetExpressionCollection().AddExpression(Tint);
    Material->GetExpressionCollection().AddExpression(Opacity);
    Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Tint);
    Material->GetEditorOnlyData()->Opacity.Connect(0, Opacity);
    Material->PostEditChange();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension());
    return UPackage::SavePackage(Material->GetOutermost(), Material, *Filename, Args) ? Material : nullptr;
}

int32 BTB::Editor::ApplyMeridianFinishes(UWorld& World)
{
    UMaterialInterface* Ground = LoadMeridianMaterial(TEXT("M_MeridianApron"),
        FLinearColor(0.065f, 0.08f, 0.095f), 0.92f, 0.0f);
    UMaterialInterface* Structure = LoadMeridianMaterial(TEXT("M_MeridianStructure"),
        FLinearColor(0.22f, 0.28f, 0.31f), 0.78f, 0.15f);
    UMaterialInterface* Shell = LoadMeridianMaterial(TEXT("M_MeridianHangarShell"),
        FLinearColor(0.07f, 0.19f, 0.25f), 0.62f, 0.20f);
    UMaterialInterface* Doors = LoadMeridianMaterial(TEXT("M_MeridianServiceDoors"),
        FLinearColor(0.05f, 0.47f, 0.51f), 0.61f, 0.20f);
    UMaterialInterface* Core = LoadMeridianMaterial(TEXT("M_MeridianCore"),
        FLinearColor(0.83f, 0.23f, 0.035f), 0.54f, 0.25f);
    if (!Ground || !Structure || !Shell || !Doors || !Core)
    {
        return INDEX_NONE;
    }

    int32 Changed = 0;
    auto Assign = [&Changed](UStaticMeshComponent& Mesh, UMaterialInterface* Material,
        UMaterialInterface* Replace = nullptr)
    {
        if (Mesh.GetNumOverrideMaterials() == 0 || (Replace && Mesh.GetMaterial(0) == Replace))
        {
            Mesh.Modify();
            Mesh.SetMaterial(0, Material);
            ++Changed;
        }
    };
    const AStaticMeshActor* CoreActor = nullptr;
    for (TActorIterator<AStaticMeshActor> It(&World); It; ++It)
    {
        if (It->ActorHasTag(TEXT("SiegeCore")))
        {
            CoreActor = *It;
            break;
        }
    }
    for (TActorIterator<AStaticMeshActor> It(&World); It; ++It)
    {
        // The actual core is under the service deck. Tint its overhead tiles at the overview scale.
        const FVector OffsetFromCore = CoreActor ? It->GetActorLocation() - CoreActor->GetActorLocation()
            : FVector::ZeroVector;
        const bool bCoreCanopy = CoreActor && It->GetActorLabel().StartsWith(TEXT("deck-2/")) &&
            FMath::Abs(OffsetFromCore.X) <= 210.0 && FMath::Abs(OffsetFromCore.Y) <= 210.0;
        if (*It == CoreActor || bCoreCanopy)
        {
            Assign(*It->GetStaticMeshComponent(), Core, Structure);
        }
        else if (It->GetFolderPath() == TEXT("Meridian/Modules"))
        {
            Assign(*It->GetStaticMeshComponent(), Structure);
        }
        else if (It->GetFolderPath() == TEXT("Arena") && It->GetActorLabel() == TEXT("Arena Ground"))
        {
            Assign(*It->GetStaticMeshComponent(), Ground);
        }
    }
    for (TActorIterator<ABTBSiegeHangar> It(&World); It; ++It)
    {
        TInlineComponentArray<UStaticMeshComponent*> Panels(*It);
        for (UStaticMeshComponent* Panel : Panels)
        {
            Assign(*Panel, Panel->GetName().EndsWith(TEXT("Door")) ? Doors : Shell);
        }
    }
    return Changed;
}
#endif
