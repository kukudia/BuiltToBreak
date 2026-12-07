// Starts relative mouse input before the standalone Siege viewport processes capture.
#include "Siege/BTBSiegePlayerController.h"

#include "Gameplay/BTBGameSettings.h"
#include "InputCoreTypes.h"
#include "Siege/BTBSiegeGameMode.h"
#include "Siege/BTBSiegeInput.h"

void ABTBSiegePlayerController::BeginPlay()
{
    Super::BeginPlay();
    if (const auto* Settings = UBTBGameSettings::LoadOrCreate())
    {
        MouseSensitivity = Settings->MouseSensitivity;
    }
}

void ABTBSiegePlayerController::SetRightMouseLook(bool bHeld)
{
    if (const auto* Mode = GetWorld()->GetAuthGameMode<ABTBSiegeGameMode>(); Mode && Mode->GetStage())
    {
        bRightMouseLookHeld = SetBTBSiegeMouseLook(*this, *Mode->GetStage(), bHeld);
    }
}

bool ABTBSiegePlayerController::InputKey(const FInputKeyEventArgs& Params)
{
    if (Params.Key == EKeys::RightMouseButton)
    {
        if (Params.Event == IE_Pressed || Params.Event == IE_DoubleClick)
        {
            SetRightMouseLook(true);
        }
        else if (Params.Event == IE_Released)
        {
            SetRightMouseLook(false);
        }
    }
    return Super::InputKey(Params);
}

void ABTBSiegePlayerController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    if (bRightMouseLookHeld)
    {
        SetRightMouseLook(false);
    }
}
