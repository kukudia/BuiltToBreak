// Converts keyboard and mouse input into Finch flight and trial commands.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "BTBPlayablePlayerController.generated.h"

UCLASS()
class BUILTTOBREAK_API ABTBPlayablePlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void SetupInputComponent() override;

private:
    void ToggleHover();
    void FireWeapon();
    void RestartMission();

    float CameraYaw = 0.0f;
    double NextShotTime = 0.0;
};
