// Routes exploration and siege controls and manages the exploration pointer.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "BTBWorldPlayerController.generated.h"

UCLASS()
class BUILTTOBREAK_API ABTBWorldPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void SetupInputComponent() override;
    void ResetExplorationPointer();

private:
    void DigTerrain();
    void BuildTerrain();
    void EditTerrain(bool bBuild);
    void EnterSiegeMode();
    void ExitSiegeMode();
    void ReturnToMenu();
    void ReturnExplorationCargo();
    void ZoomOrbit(float Scroll);
    void SetExplorationPointerReleased(bool bReleased);

    float CameraYaw = 0.0f;
    float CameraPitch = -14.0f;
    float OrbitScale = 1.0f;
    bool bFireRequiresRelease = false;
};
