// Starts the Finch combat slice and owns its repeatable target and player-death loop.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BTBPlayableGameMode.generated.h"

class ABTBVehicle;
class APlayerController;

UCLASS()
class BUILTTOBREAK_API ABTBPlayableGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ABTBPlayableGameMode();

    virtual void StartPlay() override;

    ABTBVehicle* GetPlayerVehicle() const { return PlayerVehicle; }
    ABTBVehicle* GetTargetVehicle() const { return TargetVehicle; }
    int32 GetTargetsDestroyed() const { return TargetsDestroyed; }
    bool IsMissionComplete() const { return TargetsDestroyed >= TargetsToWin; }
    bool CanFire(const ABTBVehicle* Shooter, const ABTBVehicle* Target, FHitResult& OutHit) const;
    void FirePlayerShot();
    void RestartMission();

    UPROPERTY(EditDefaultsOnly, Category = "Mission", meta = (ClampMin = "1"))
    int32 TargetsToWin = 3;

private:
    ABTBVehicle* SpawnVehicle(const FVector& Location);
    void SpawnMissionActors();
    void SpawnNextTarget();
    void ApplyReturnFire();

    UPROPERTY()
    TObjectPtr<ABTBVehicle> PlayerVehicle;

    UPROPERTY()
    TObjectPtr<ABTBVehicle> TargetVehicle;

    UPROPERTY()
    TObjectPtr<APlayerController> MissionController;

    FTimerHandle TargetRespawnTimer;
    FTimerHandle ReturnFireTimer;
    int32 TargetsDestroyed = 0;
};
