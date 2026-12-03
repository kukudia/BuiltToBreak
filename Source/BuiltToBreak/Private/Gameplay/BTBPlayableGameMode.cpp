// Spawns a single Finch player and a repeatable target so the migrated flight and damage have a playable path.
#include "Gameplay/BTBPlayableGameMode.h"

#include "GameFramework/PlayerController.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Gameplay/BTBPlayableHUD.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sim/BTBVehicle.h"
#include "Tests/TrialSmoke.h"

ABTBPlayableGameMode::ABTBPlayableGameMode()
{
    DefaultPawnClass = nullptr;
    PlayerControllerClass = ABTBPlayablePlayerController::StaticClass();
    HUDClass = ABTBPlayableHUD::StaticClass();
}

void ABTBPlayableGameMode::StartPlay()
{
    Super::StartPlay();
    // The preview level has no floor. Give ships somewhere to land when hover is off.
    if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
    {
        auto* Floor = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(0.0, 0.0, 400.0), FRotator::ZeroRotator);
        if (Floor)
        {
            Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
            Floor->GetStaticMeshComponent()->SetStaticMesh(Mesh);
            Floor->SetActorScale3D(FVector(240.0, 240.0, 1.0));
        }
    }
    SpawnMissionActors();
#if WITH_DEV_AUTOMATION_TESTS
    if (FParse::Param(FCommandLine::Get(), TEXT("BTBTrialSmoke")))
    {
        RunTrialSmoke(*this);
    }
#endif
}

ABTBVehicle* ABTBPlayableGameMode::SpawnVehicle(const FVector& Location)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Vehicle = GetWorld()->SpawnActor<ABTBVehicle>(Location, FRotator::ZeroRotator, Params);
    if (!Vehicle)
    {
        return nullptr;
    }

    Vehicle->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    Vehicle->PartCatalogFile.FilePath = TEXT("Config/DesignParts.json");
    FString Error;
    if (!Vehicle->InitializeVehicle(Error))
    {
        UE_LOG(LogTemp, Error, TEXT("BTB trial could not assemble Finch: %s"), *Error);
        Vehicle->Destroy();
        return nullptr;
    }
    Vehicle->SetHoverRequested(true);
    return Vehicle;
}

void ABTBPlayableGameMode::SpawnMissionActors()
{
    if (!GetWorld())
    {
        return;
    }

    MissionController = GetWorld()->GetFirstPlayerController();
    if (!MissionController)
    {
        return;
    }

    PlayerVehicle = SpawnVehicle(FVector(-4500.0, 0.0, 1800.0));
    if (!PlayerVehicle)
    {
        UE_LOG(LogTemp, Error, TEXT("BTB playable slice could not spawn the player vehicle"));
        return;
    }

    MissionController->SetViewTarget(PlayerVehicle);
    SpawnNextTarget();
    GetWorldTimerManager().SetTimer(ReturnFireTimer, this, &ABTBPlayableGameMode::ApplyReturnFire, 4.0f, true);
}

void ABTBPlayableGameMode::SpawnNextTarget()
{
    if (!GetWorld() || !PlayerVehicle)
    {
        return;
    }

    const FVector SpawnLocation = PlayerVehicle->GetActorLocation() + FVector(3200.0, 0.0, 0.0);
    TargetVehicle = SpawnVehicle(SpawnLocation);
    if (!TargetVehicle)
    {
        UE_LOG(LogTemp, Error, TEXT("BTB playable slice could not spawn the target vehicle"));
    }
}

bool ABTBPlayableGameMode::CanFire(const ABTBVehicle* Shooter, const ABTBVehicle* Target, FHitResult& OutHit) const
{
    if (!IsValid(Shooter) || !IsValid(Target))
    {
        return false;
    }
    const FVector Start = Shooter->GetCockpitLocation();
    const FVector End = Target->GetCockpitLocation();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BTBTrialShot), false, Shooter);
    return FVector::DistSquared(Start, End) <= FMath::Square(6500.0) &&
        GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, ECC_Visibility, Params) &&
        OutHit.GetActor() == Target;
}

void ABTBPlayableGameMode::FirePlayerShot()
{
    FHitResult Hit;
    if (!CanFire(PlayerVehicle, TargetVehicle, Hit))
    {
        return;
    }
    // The lock trace gates range and cover; damage resolves to the cockpit as the slice's weak point.
    TargetVehicle->ApplyWeaponHit(TargetVehicle->GetCockpitLocation(), 220.0f, GetWorld()->GetTimeSeconds());
    if (!TargetVehicle->IsCockpitDestroyed())
    {
        return;
    }
    TargetVehicle->Destroy();
    TargetVehicle = nullptr;
    ++TargetsDestroyed;
    if (IsMissionComplete())
    {
        GetWorldTimerManager().ClearTimer(ReturnFireTimer);
    }
    else
    {
        GetWorldTimerManager().SetTimer(TargetRespawnTimer, this, &ABTBPlayableGameMode::SpawnNextTarget, 1.25f, false);
    }
}

void ABTBPlayableGameMode::ApplyReturnFire()
{
    FHitResult Hit;
    if (!CanFire(TargetVehicle, PlayerVehicle, Hit))
    {
        return;
    }

    PlayerVehicle->ApplyWeaponHit(PlayerVehicle->GetCockpitLocation(), 160.0f, GetWorld()->GetTimeSeconds());
    if (PlayerVehicle->IsCockpitDestroyed())
    {
        GetWorldTimerManager().ClearTimer(ReturnFireTimer);
        TargetVehicle->Destroy();
        TargetVehicle = nullptr;
        PlayerVehicle->Destroy();
        PlayerVehicle = nullptr;
    }
}

void ABTBPlayableGameMode::RestartMission()
{
    GetWorldTimerManager().ClearTimer(TargetRespawnTimer);
    GetWorldTimerManager().ClearTimer(ReturnFireTimer);
    if (IsValid(TargetVehicle))
    {
        TargetVehicle->Destroy();
    }
    if (IsValid(PlayerVehicle))
    {
        PlayerVehicle->Destroy();
    }
    PlayerVehicle = nullptr;
    TargetVehicle = nullptr;
    TargetsDestroyed = 0;
    SpawnMissionActors();
}
