// Standalone siege controller: tracks the right mouse look gesture even when Slate owns the cursor.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Camera/BTBPlayerCamera.h"
#include "BTBSiegePlayerController.generated.h"

UCLASS()
class BUILTTOBREAK_API ABTBSiegePlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    virtual void FlushPressedKeys() override;
    FBTBPlayerCamera& GetPlayerCamera() { return Camera; }
    float GetMouseSensitivity() const { return MouseSensitivity; }

private:
    virtual void BeginPlay() override;

    float MouseSensitivity = 1.0f;
    FBTBPlayerCamera Camera;
};
