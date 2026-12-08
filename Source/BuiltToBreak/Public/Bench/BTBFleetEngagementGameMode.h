// 20-ship full-engagement P2 benchmark: AI flies through the shared input frame while every turret
// searches, fires and damages a live enemy. Writes a reproducible JSON report and optional strict exit code.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BTBFleetEngagementGameMode.generated.h"

struct FFleetEngagementRun;
class ABTBVehicle;

UCLASS(NotBlueprintable)
class ABTBFleetEngagementGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ABTBFleetEngagementGameMode();
    ~ABTBFleetEngagementGameMode();
    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;

private:
    ABTBVehicle* SpawnShip(int32 Index, int32 Team, const FVector& Location, float Yaw);
    void UpdatePilot(int32 Index);
    void UpdateTurrets();
    void Finish(bool bPassed, const FString& Error = FString(), int32 ExitCode = -1);

    TSharedPtr<FFleetEngagementRun> Run;
};
