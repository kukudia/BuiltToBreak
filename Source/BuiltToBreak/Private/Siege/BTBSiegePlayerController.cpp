// Starts relative mouse input before the standalone Siege viewport processes capture.
#include "Siege/BTBSiegePlayerController.h"
#include "Gameplay/Input/BTBShortcuts.h"
#include "Gameplay/Input/BTBInputProfile.h"

#include "Gameplay/BTBGameSettings.h"
#include "InputCoreTypes.h"
#include "Siege/BTBSiegeGameMode.h"
#include "Siege/BTBSiegeInput.h"

void ABTBSiegePlayerController::BeginPlay()
{
    Super::BeginPlay();
    UBTBInputProfile::Install(*this);
    if (const auto* Settings = UBTBGameSettings::LoadOrCreate())
    {
        MouseSensitivity = Settings->MouseSensitivity;
    }
}


bool ABTBSiegePlayerController::InputKey(const FInputKeyEventArgs& Params)
{
    if (Params.Key == BTB::Keys::Primary(TEXT("IA_Navigate")))
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ABTBSiegeGameMode>();
        const auto* Stage = Mode ? Mode->GetStage() : nullptr;
        Camera.HandleMouseButton(*this, Params, Stage && Stage->IsStageReady() &&
            Stage->GetPreviewHangar() == INDEX_NONE && Stage->GetMatch().GetPhase() != BTB::Siege::EPhase::Defeat);
    }
    return Super::InputKey(Params);
}

void ABTBSiegePlayerController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    Camera.CancelLook(*this);
}
