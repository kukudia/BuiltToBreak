// Hosts the playable exploration world and the automated `-BTBWorldSmoke` streaming/edit sequence.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Weather/WeatherDirector.h"
#include "World/WorldStreaming.h"
#include "BTBWorldGameMode.generated.h"

class ABTBMeteor;
class ABTBTornado;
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
    void RunWeatherSmoke();
    void TickWeather(double NowSeconds);
    void ProcessWeatherFrame(const BTB::Weather::FWeatherFrame& Frame);
    int32 GetMeteorCount() const;
    void FinishSmoke(bool bPassed, const FString& Error);
    void TeleportPlayer(const FVector& Location);
    FIntVector ColumnOf(const FVector& Location) const;

    UPROPERTY()
    TObjectPtr<ABTBWorldStage> Stage;

    UPROPERTY()
    TObjectPtr<ABTBVehicle> PlayerVehicle;

    UPROPERTY()
    TArray<TObjectPtr<ABTBMeteor>> Meteors;

    UPROPERTY()
    TObjectPtr<ABTBTornado> Tornado;

    BTB::Weather::FWeatherDirector Weather;
    TUniquePtr<BTB::World::FPlayerStreamingGuard> Guard;

    bool bSmoke = false;
    bool bWeatherSmoke = false;
    bool bFinished = false;
    int32 Step = 0;
    int32 WeatherStep = 0;
    int32 MeteorSpawnTotal = 0;
    int32 MeteorPeak = 0;
    int32 LastWarningSeconds = INDEX_NONE;
    bool bWarningObserved = false;
    bool bTornadoSpawned = false;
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
