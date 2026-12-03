// P3 fracture burst: breaks a fixed number of hulls in one frame and records the cost/backlog.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BTBFractureBurstGameMode.generated.h"

class ABTBVehicle;

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBFractureBurstGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ABTBFractureBurstGameMode();
    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    UPROPERTY(EditAnywhere, Category = "Fracture")
    int32 ShipsToBreak = 16;

private:
    int32 FindArticulationPart(const ABTBVehicle& Vehicle) const;
    void Finish();

    UPROPERTY()
    TArray<TObjectPtr<ABTBVehicle>> Ships;

    FString OutputPath;
    bool bBurstDone = false;
    bool bFinished = false;
    double StartSeconds = 0.0;
    double BurstSeconds = 0.0;
    int32 Fractured = 0;
    int32 Fragments = 0;
    int32 Retained = 0;
    int32 ObjectsBefore = 0;
    int32 ObjectsAfterBurst = 0;
    int32 ObjectsAfterSettle = 0;
    double BurstMs = 0.0;
    double SettleSeconds = 2.0;
};
