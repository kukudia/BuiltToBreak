#include "Siege/BTBSiegePlayerController.h"

#include "InputCoreTypes.h"

void ABTBSiegePlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ABTBSiegePlayerController::BeginRightMouseLook);
    InputComponent->BindKey(EKeys::RightMouseButton, IE_Released, this, &ABTBSiegePlayerController::EndRightMouseLook);
}

void ABTBSiegePlayerController::BeginRightMouseLook()
{
    bRightMouseLookHeld = true;
}

void ABTBSiegePlayerController::EndRightMouseLook()
{
    bRightMouseLookHeld = false;
}

bool ABTBSiegePlayerController::InputKey(const FInputKeyEventArgs& Params)
{
    if (Params.Key == EKeys::RightMouseButton)
    {
        if (Params.Event == IE_Pressed)
        {
            BeginRightMouseLook();
        }
        else if (Params.Event == IE_Released)
        {
            EndRightMouseLook();
        }
    }
    return Super::InputKey(Params);
}
