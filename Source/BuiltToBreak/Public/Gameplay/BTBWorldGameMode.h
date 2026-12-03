// Hosts the playable exploration world and the automated `-BTBWorldSmoke` streaming/edit sequence.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "World/WorldStreaming.h"
#include "BTBWorldGameMode.generated.h"

class ABTBVehicle;
class ABTBWorldStage;

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBWorldGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ABTBWorldGameMode();
    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    ABTBWorldStage* GetStage() const { return Stage; }
    ABTBVehicle* GetPlayerVehicle() const { return PlayerVehicle; }
    bool EditTerrainAtVehicle(bool bBuild);

private:
    void SpawnPlayer();
    void SpawnWorldLighting();
    void RunSmoke();
    void FinishSmoke(bool bPassed, const FString& Error);
    void TeleportPlayer(const FVector& Location);
    FIntVector ColumnOf(const FVector& Location) const;

    UPROPERTY()
    TObjectPtr<ABTBWorldStage> Stage;

    UPROPERTY()
    TObjectPtr<ABTBVehicle> PlayerVehicle;

    TUniquePtr<BTB::World::FPlayerStreamingGuard> Guard;

    bool bSmoke = false;
    bool bFinished = false;
    int32 Step = 0;
    double StepStartedAt = 0.0;
    double SmokeStartedAt = 0.0;
    FString OutputPath;
    FString ScreenshotPath;
    FString CommandStatus;
    FIntVector StartColumn = FIntVector::ZeroValue;
    FIntVector NewColumn = FIntVector::ZeroValue;
    FIntVector EditedColumn = FIntVector::ZeroValue;
    FVector EditPoint = FVector::ZeroVector;
    uint8 EditBefore = 0;
    uint8 EditAfter = 0;
    int32 GeneratedAtStart = 0;
    int32 GeneratedAtMove = 0;
    int32 GeneratedBeforeReturn = 0;
    int32 EditedColumnGeneration = 0;
};
