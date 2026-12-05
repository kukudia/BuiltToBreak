// Exploration input: frame generation for the vehicle and terrain editing under the crosshair.
#include "Gameplay/BTBWorldPlayerController.h"

#include "Engine/World.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Input/InputFrame.h"
#include "InputCoreTypes.h"
#include "Siege/BTBSiegeInput.h"
#include "Sim/BTBVehicle.h"
#include "World/BTBWorldStage.h"

void ABTBWorldPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::Z, IE_Pressed, this, &ABTBWorldPlayerController::DigTerrain);
    InputComponent->BindKey(EKeys::X, IE_Pressed, this, &ABTBWorldPlayerController::BuildTerrain);
    InputComponent->BindKey(EKeys::M, IE_Pressed, this, &ABTBWorldPlayerController::EnterSiegeMode);
    InputComponent->BindKey(EKeys::N, IE_Pressed, this, &ABTBWorldPlayerController::ExitSiegeMode);
    InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ABTBWorldPlayerController::ReturnToMenu);
    InputComponent->BindKey(EKeys::P, IE_Pressed, this, &ABTBWorldPlayerController::ReturnExplorationCargo);
    InputComponent->BindAxisKey(EKeys::MouseWheelAxis, this, &ABTBWorldPlayerController::ZoomOrbit);
}

void ABTBWorldPlayerController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    ABTBWorldGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>();
    if (!Mode)
    {
        return;
    }
    if (Mode->IsExplorationLost())
    {
        if (WasInputKeyJustPressed(EKeys::R))
        {
            Mode->RestartExploration();
        }
        return;
    }
    if (ABTBSiegeStage* Siege = Mode->GetSiegeStage(); Siege && Siege->IsStageReady())
    {
        if (Siege->GetMatch().GetPhase() == BTB::Siege::EPhase::Defeat)
        {
            if (WasInputKeyJustPressed(EKeys::R))
            {
                Mode->RestartSiege();
            }
            return;
        }
        FString Status = Mode->GetCommandStatus();
        ReadBTBSiegeActions(*this, *Siege, Status);
        Mode->SetCommandStatus(Status);
        return;
    }
    ABTBVehicle* Vehicle = Mode->GetPlayerVehicle();
    if (!IsValid(Vehicle))
    {
        return;
    }

    if (IsInputKeyDown(EKeys::RightMouseButton))
    {
        float MouseX = 0.0f;
        float MouseY = 0.0f;
        GetInputMouseDelta(MouseX, MouseY);
        CameraYaw = FMath::UnwindDegrees(CameraYaw + MouseX * 0.2f);
        CameraPitch = FMath::Clamp(CameraPitch - MouseY * 0.2f, -60.0f, 30.0f);
    }
    // The selected design can be far larger than Finch. Frame its horizontal extent at the default zoom.
    const FVector Extent = Vehicle->GetAssembly().BoundsCm.GetExtent();
    const float FrameDistance = FMath::Max(3200.0f, static_cast<float>(FMath::Max(Extent.X, Extent.Y) * 3.5));
    Vehicle->SetCameraOrbit(CameraYaw, CameraPitch, FrameDistance * OrbitScale);

    BTB::Input::FInputFrame Frame;
    Frame.MoveX = BTB::Input::FInputFrame::Quantize(
        static_cast<float>(IsInputKeyDown(EKeys::W)) - static_cast<float>(IsInputKeyDown(EKeys::S)));
    Frame.MoveY = BTB::Input::FInputFrame::Quantize(
        static_cast<float>(IsInputKeyDown(EKeys::D)) - static_cast<float>(IsInputKeyDown(EKeys::A)));
    Frame.Throttle = 255;
    Frame.Mode = static_cast<uint8>(BTB::Input::EInputMode::Gameplay);
    Frame.SetButton(BTB::Input::EInputButton::Hover, IsInputKeyDown(EKeys::SpaceBar));
    Frame.SetButton(BTB::Input::EInputButton::LiftUp, IsInputKeyDown(EKeys::Q));
    Frame.SetButton(BTB::Input::EInputButton::LiftDown, IsInputKeyDown(EKeys::E));
    Frame.SetButton(BTB::Input::EInputButton::Brake, IsInputKeyDown(EKeys::LeftShift));
    Vehicle->ApplyInputFrame(Frame, CameraYaw);
}

void ABTBWorldPlayerController::ZoomOrbit(float Scroll)
{
    if (!FMath::IsNearlyZero(Scroll))
    {
        OrbitScale = FMath::Clamp(OrbitScale * FMath::Pow(0.86f, Scroll), 0.45f, 2.2f);
    }
}

void ABTBWorldPlayerController::DigTerrain()
{
    EditTerrain(false);
}
void ABTBWorldPlayerController::BuildTerrain()
{
    EditTerrain(true);
}

void ABTBWorldPlayerController::EditTerrain(bool bBuild)
{
    ABTBWorldGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>();
    ABTBVehicle* Vehicle = Mode ? Mode->GetPlayerVehicle() : nullptr;
    ABTBWorldStage* Stage = Mode ? Mode->GetStage() : nullptr;
    if (!IsValid(Vehicle) || !IsValid(Stage))
    {
        return;
    }

    const FVector Aim = Vehicle->GetActorLocation() + Vehicle->GetActorForwardVector() * 1400.0f;
    const FVector Start = Aim + FVector(0.0f, 0.0f, 3000.0f);
    const FVector End = Aim - FVector(0.0f, 0.0f, 6000.0f);
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BTBWorldEdit), false, Vehicle);
    if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
    {
        Stage->EditTerrainAt(Hit.ImpactPoint, 1, bBuild ? 1 : -1);
        return;
    }
    Stage->EditTerrainAt(Aim, 1, bBuild ? 1 : -1);
}

void ABTBWorldPlayerController::EnterSiegeMode()
{
    if (ABTBWorldGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>())
    {
        FString Error;
        if (!Mode->EnterSiege(Error))
        {
            Mode->SetCommandStatus(Error);
        }
    }
}

void ABTBWorldPlayerController::ExitSiegeMode()
{
    if (ABTBWorldGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>())
    {
        FString Error;
        if (!Mode->ExitSiege(Error))
        {
            Mode->SetCommandStatus(Error);
        }
    }
}

void ABTBWorldPlayerController::ReturnToMenu()
{
    if (ABTBWorldGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>())
    {
        if (IsValid(Mode->GetPlayerVehicle()))
        {
            Mode->ReturnToWorkshop();
        }
        else
        {
            Mode->ReturnToMenu();
        }
    }
}

void ABTBWorldPlayerController::ReturnExplorationCargo()
{
    if (auto* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>(); Mode && IsValid(Mode->GetPlayerVehicle()))
    {
        Mode->ReturnToWorkshop();
    }
}
