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

private:
    void BuildEnvironment();
    void RunSmoke();
    void FinishSmoke(bool bPassed, const FString& Error);

    UPROPERTY()
    TObjectPtr<ABTBSiegeStage> Stage;

    bool bSmoke = false;
    bool bFinished = false;
    int32 Step = 0;
    double StepStartedAt = 0.0;
    double SmokeStartedAt = 0.0;
    int64 CoinsAfterDeploy = 0;
    int32 DestroyedAttackers = 0;
    int32 SpawnedBeforeKill = 0;
    FString OutputPath;
};
