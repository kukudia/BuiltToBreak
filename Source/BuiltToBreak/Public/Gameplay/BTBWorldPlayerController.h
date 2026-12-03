// Exploration controls: the same input frame as the trial plus Z/X terrain edits.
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

private:
    void DigTerrain();
    void BuildTerrain();
    void EditTerrain(bool bBuild);

    float CameraYaw = 0.0f;
};
