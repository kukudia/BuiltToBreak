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
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

namespace
{
UMaterialInterface* LoadMeridianHorizonMaterial()
{
    const TCHAR* PackagePath = TEXT("/Game/BTB/Maps/Materials/M_MeridianHorizon");
    const TCHAR* Name = TEXT("M_MeridianHorizon");
    const FString ObjectPath = FString::Printf(TEXT("%s.%s"), PackagePath, Name);
    if (FPackageName::DoesPackageExist(PackagePath))
    {
        return LoadObject<UMaterialInterface>(nullptr, *ObjectPath);
    }

    UPackage* Package = CreatePackage(PackagePath);
    UMaterial* Material = NewObject<UMaterial>(Package, Name, RF_Public | RF_Standalone);
    Material->SetShadingModel(MSM_Unlit);
    UMaterialExpressionConstant3Vector* Tint = NewObject<UMaterialExpressionConstant3Vector>(Material);
    Tint->Constant = FLinearColor(0.09f, 0.12f, 0.15f);
    Material->GetExpressionCollection().AddExpression(Tint);
    Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Tint);
    Material->PostEditChange();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(Package, Material, *Filename, Args))
    {
        UE_LOG(LogTemp, Error, TEXT("Could not save the Meridian horizon material."));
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
    Horizon.GetStaticMeshComponent()->SetMaterial(0, LoadMeridianHorizonMaterial());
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
#endif
