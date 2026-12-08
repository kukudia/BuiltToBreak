// Draws essential mission status and controls for the temporary C++-owned vertical-slice UI.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "BTBPlayableHUD.generated.h"

UCLASS()
class BUILTTOBREAK_API ABTBPlayableHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
};
