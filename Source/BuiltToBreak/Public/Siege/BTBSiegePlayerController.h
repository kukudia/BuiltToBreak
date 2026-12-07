// Standalone siege controller: tracks the right mouse look gesture even when Slate owns the cursor.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "BTBSiegePlayerController.generated.h"

UCLASS()
class BUILTTOBREAK_API ABTBSiegePlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    virtual void FlushPressedKeys() override;
    bool IsRightMouseLookHeld() const { return bRightMouseLookHeld; }

private:
    void SetRightMouseLook(bool bHeld);

    bool bRightMouseLookHeld = false;
};
