// Maps held keys to the existing vehicle controls and routes fire and restart to the trial.
#include "Gameplay/BTBPlayablePlayerController.h"

#include "Gameplay/BTBPlayableGameMode.h"
#include "InputCoreTypes.h"
#include "Sim/BTBVehicle.h"

void ABTBPlayablePlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ABTBPlayablePlayerController::ToggleHover);
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ABTBPlayablePlayerController::FireWeapon);
    InputComponent->BindKey(EKeys::R, IE_Pressed, this, &ABTBPlayablePlayerController::RestartMission);
}

void ABTBPlayablePlayerController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    const ABTBPlayableGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBPlayableGameMode>();
    ABTBVehicle* Vehicle = Mode ? Mode->GetPlayerVehicle() : nullptr;
    if (!Vehicle)
    {
        return;
    }

    if (IsInputKeyDown(EKeys::RightMouseButton))
    {
        float MouseX, MouseY;
        GetInputMouseDelta(MouseX, MouseY);
        CameraYaw = FMath::UnwindDegrees(CameraYaw + MouseX * 0.2f);
    }
    Vehicle->SetCameraYaw(CameraYaw);
    const FVector Move(IsInputKeyDown(EKeys::W) - IsInputKeyDown(EKeys::S),
        IsInputKeyDown(EKeys::D) - IsInputKeyDown(EKeys::A), 0.0);
    Vehicle->SetReferenceVelocityCmPerSec(FRotator(0.0, CameraYaw, 0.0).RotateVector(Move.GetClampedToMaxSize(1.0)) * 800.0);
    Vehicle->SetLiftHeld(IsInputKeyDown(EKeys::E), IsInputKeyDown(EKeys::Q));
    Vehicle->SetBrakeRequested(IsInputKeyDown(EKeys::LeftShift));
    if (IsInputKeyDown(EKeys::LeftMouseButton))
    {
        FireWeapon();
    }
}

void ABTBPlayablePlayerController::ToggleHover()
{
    if (const ABTBPlayableGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBPlayableGameMode>())
    {
        if (ABTBVehicle* Vehicle = Mode->GetPlayerVehicle())
        {
            Vehicle->SetHoverRequested(!Vehicle->IsHoverRequested());
        }
    }
}

void ABTBPlayablePlayerController::FireWeapon()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextShotTime)
    {
        return;
    }
    NextShotTime = Now + 0.35;
    if (ABTBPlayableGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBPlayableGameMode>())
    {
        Mode->FirePlayerShot();
    }
}

void ABTBPlayablePlayerController::RestartMission()
{
    if (ABTBPlayableGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBPlayableGameMode>())
    {
        CameraYaw = 0.0f;
        NextShotTime = 0.0;
        Mode->RestartMission();
    }
}
