// Bakes the editable workshop map: world settings, stage actor, environment and a player start.
#include "Build/Editor/BTBBakeWorkshopCommandlet.h"

#if WITH_EDITOR
#include "Build/BTBBuildGameMode.h"
#include "Build/BTBBuildStage.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#endif

UBTBBakeWorkshopCommandlet::UBTBBakeWorkshopCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBTBBakeWorkshopCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    FString MapPath = TEXT("/Game/BTB/Maps/L_BuildWorkshop");
    FParse::Value(*Params, TEXT("Map="), MapPath);
    if (!FPackageName::IsValidLongPackageName(MapPath))
    {
        UE_LOG(LogTemp, Error, TEXT("Invalid workshop map package: %s"), *MapPath);
        return 1;
    }
    if (FPackageName::DoesPackageExist(MapPath))
    {
        UE_LOG(LogTemp, Error, TEXT("Choose an unused workshop map package: %s"), *MapPath);
        return 1;
    }

    UWorld* World = UEditorLoadingAndSavingUtils::NewBlankMap(false);
    if (!World)
    {
        UE_LOG(LogTemp, Error, TEXT("Could not create the workshop world."));
        return 1;
    }
    World->GetWorldSettings()->DefaultGameMode = ABTBBuildGameMode::StaticClass();

    ABTBBuildStage* Stage = World->SpawnActor<ABTBBuildStage>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!Stage)
    {
        UE_LOG(LogTemp, Error, TEXT("Could not spawn the build stage."));
        return 1;
    }
    Stage->SetActorLabel(TEXT("Build Workshop Stage"));
    Stage->SetFolderPath(TEXT("Workshop"));

    APlayerStart* Start = World->SpawnActor<APlayerStart>(FVector(0.0f, -2200.0f, 900.0f),
        FRotator(-18.0f, 0.0f, 0.0f));
    if (Start)
    {
        Start->SetActorLabel(TEXT("Workshop Camera Start"));
        Start->SetFolderPath(TEXT("Workshop"));
    }

    if (ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0.0f, 0.0f, 10000.0f),
        FRotator(-48.0f, -35.0f, 0.0f)))
    {
        Sun->SetActorLabel(TEXT("Workshop Sun"));
        Sun->SetFolderPath(TEXT("Workshop/Environment"));
        if (UDirectionalLightComponent* Light = Sun->GetComponent())
        {
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetIntensity(3.0f);
            Light->SetLightColor(FLinearColor(1.0f, 0.95f, 0.86f));
            Light->bAtmosphereSunLight = true;
        }
    }
    if (ASkyLight* Sky = World->SpawnActor<ASkyLight>(FVector(0.0f, 0.0f, 5000.0f), FRotator::ZeroRotator))
    {
        Sky->SetActorLabel(TEXT("Workshop Sky Light"));
        Sky->SetFolderPath(TEXT("Workshop/Environment"));
        if (USkyLightComponent* Light = Sky->GetLightComponent())
        {
            Light->SetMobility(EComponentMobility::Movable);
            Light->SourceType = ESkyLightSourceType::SLS_CapturedScene;
            Light->bRealTimeCapture = true;
            Light->SetIntensity(2.4f);
        }
    }
    if (ASkyAtmosphere* Atmosphere = World->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator))
    {
        Atmosphere->SetActorLabel(TEXT("Workshop Sky Atmosphere"));
        Atmosphere->SetFolderPath(TEXT("Workshop/Environment"));
    }

    if (!UEditorLoadingAndSavingUtils::SaveMap(World, MapPath))
    {
        UE_LOG(LogTemp, Error, TEXT("Could not save the workshop map: %s"), *MapPath);
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("BTBBakeWorkshop: saved %s"), *MapPath);
    return 0;
#else
    return 1;
#endif
}
