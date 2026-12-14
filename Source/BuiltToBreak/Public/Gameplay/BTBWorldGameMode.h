// Hosts the playable exploration world and the automated `-BTBWorldSmoke` streaming/edit sequence.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Sim/GameModeFlow.h"
#include "Weather/WeatherDirector.h"
#include "Weather/WeatherPresentation.h"
#include "World/WorldStreaming.h"
#include "BTBWorldGameMode.generated.h"

class ABTBSiegeStage;
class ABTBMeteor;
class ABTBTornado;
class ABTBVehicle;
class ABTBWorldStage;
class ULevelStreamingDynamic;

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBWorldGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ABTBWorldGameMode();
    virtual void StartPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void Tick(float DeltaSeconds) override;
    static void OpenFromMenu(const UObject* WorldContext, const FString& DesignPath, BTB::Sim::EGameModeTarget Target,
        const FString& BasePath = FString());
    bool ReturnToMenu();
    bool ReturnToWorkshop();
    bool RestartExploration();
    // Pause-menu restart: settles the current run and reopens its mode, including a live exploration.
    bool RestartFromPause();
    bool IsExplorationLost() const { return bExplorationLost; }
    void RestartSiege();

    ABTBWorldStage* GetStage() const { return Stage; }
    ABTBVehicle* GetPlayerVehicle() const { return PlayerVehicle; }
    ABTBSiegeStage* GetSiegeStage() const { return SiegeStage.Get(); }
    const BTB::Sim::FGameModeFlow& GetModeFlow() const { return ModeFlow; }
    const FString& GetCommandStatus() const { return CommandStatus; }
    const FString& GetWeatherBanner() const { return WeatherView.GetBanner(); }
    void SetCommandStatus(const FString& Status) { CommandStatus = Status; }
    bool EditTerrainAtVehicle(bool bBuild);
    // Exploration -> build -> Siege additive level, releasing the exploration actors first.
    bool EnterSiege(FString& OutError);
    // Siege return -> unload the additive level -> recreate exploration and resume.
    bool ExitSiege(FString& OutError);

private:
    void StartSelectedMode(BTB::Sim::EGameModeTarget Target);
    bool PrepareSiegeDesign(FString& OutError);
    bool SettleSiegeCargo();
    bool SettleExplorationCargo(FString& OutError);
    bool PrepareWritableDesign(const FString& SourcePath, const FString& CopyLabel, FString& OutPath,
        FString& OutError) const;
    void FailSiegeLoad(const FString& Error);
    void SpawnPlayer();
    void FinishExplorationLoad();
    void FailExplorationLoad(const FString& Reason);
    bool CreateExplorationWorld(FString& OutError);
    void ReleaseExplorationWorld();
    void StartSiegeLoad();
    UFUNCTION()
    void HandleSiegeLevelLoaded();
    void HandleSiegeLevelUnloaded();
    void RunSmoke();
    void RunWeatherSmoke();
    void RunModeSmoke();
    void RunM9Smoke();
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
    TObjectPtr<ULevelStreamingDynamic> SiegeStreamingLevel;

    UPROPERTY()
    TObjectPtr<ULevelStreamingDynamic> ExplorationStreamingLevel;

    TWeakObjectPtr<ABTBSiegeStage> SiegeStage;
    TWeakObjectPtr<ABTBWorldStage> PreviousWorldStage;
    TWeakObjectPtr<ABTBVehicle> PreviousPlayerVehicle;
    BTB::Sim::FGameModeFlow ModeFlow;
    BTB::Weather::FWeatherDirector Weather;
    TUniquePtr<BTB::World::FPlayerStreamingGuard> Guard;

    bool bSmoke = false;
    bool bWeatherSmoke = false;
    bool bModeSmoke = false;
    bool bExplorationLost = false;
    bool bM9Smoke = false;
    bool bFinished = false;
    int32 Step = 0;
    int32 WeatherStep = 0;
    int32 ModeStep = 0;
    int32 M9Step = 0;
    float M9TravelCm = 0.0f;
    FVector M9StartPosition = FVector::ZeroVector;
    bool bM9AbstractedSeen = false;
    bool bM9Resumed = false;
    int32 ModeSerial = 0;
    double ModeLoadStartedAt = 0.0;
    int32 MeteorSpawnBaseline = 0;
    int32 MeteorPeak = 0;
    TWeakObjectPtr<ABTBMeteor> WeatherImpactProbe;
    FVector WeatherImpactSurface = FVector::ZeroVector;
    double WeatherImpactObservedAt = 0.0;
    BTB::Weather::FWeatherPresentation WeatherView;
    bool bWarningObserved = false;
    bool bTornadoSpawned = false;
    double StepStartedAt = 0.0;
    double SmokeStartedAt = 0.0;
    FString OutputPath;
    FString ScreenshotPath;
    FString OpeningScreenshotPath;
    FString CommandStatus;
    FString DesignPath = TEXT("Content/Demo/Vehicles/02 Vanguard.design.json");
    FString ExplorationReturnPath;
    FString SiegeDesignPath;
    FString SiegeBasePath;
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
