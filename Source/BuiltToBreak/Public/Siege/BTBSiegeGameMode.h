// Hosts the P3 siege stage in a real game world and drives the automated `-BTBSiegeSmoke` sequence.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BTBSiegeGameMode.generated.h"

class ABTBSiegeStage;

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBSiegeGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ABTBSiegeGameMode();
    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    ABTBSiegeStage* GetStage() const { return Stage; }
    const FString& GetCommandStatus() const { return CommandStatus; }
    void SetCommandStatus(const FString& Status) { CommandStatus = Status; }

private:
    void ReadPlayerCommands();
    void RunSmoke();
    void RunSalvageSmoke();
    void FinishSmoke(bool bPassed, const FString& Error);

    UPROPERTY()
    TObjectPtr<ABTBSiegeStage> Stage;

    bool bSmoke = false;
    bool bLiveCombatSmoke = false;
    bool bSalvageSmoke = false;
    bool bFinished = false;
    int32 Step = 0;
    double StepStartedAt = 0.0;
    double SmokeStartedAt = 0.0;
    double LaunchSettledAt = -1.0;
    double CombatScreenshotAt = -1.0;
    double StructureScreenshotAt = -1.0;
    int64 CoinsAfterDeploy = 0;
    int32 DestroyedAttackers = 0;
    int32 SpawnedBeforeKill = 0;
    int32 UsableHangarsBeforeDeploy = 0;
    int32 StoredSpecialAtReturn = 0;
    FVector SalvageDropOrigin = FVector::ZeroVector;
    FString OutputPath;
    FString ScreenshotPath;
    FString CombatScreenshotPath;
    FString FocusScreenshotPath;
    FString ClearScreenshotPath;
    FString DefeatScreenshotPath;
    double FocusScreenshotAt = -1.0;
    TWeakObjectPtr<class ABTBVehicle> DiagnosticCaptureShip;
    TArray<int32> DiagnosticCaptureGenerators;
    FString ReturnDesignPath;
    FString CommandStatus;
};
