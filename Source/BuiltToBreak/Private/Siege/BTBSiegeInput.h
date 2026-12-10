// Shared keyboard, scene selection and flight actions for standalone and streamed Siege.
#pragma once

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/BTBFlightInput.h"
#include "Gameplay/Camera/BTBPlayerCamera.h"
#include "InputCoreTypes.h"
#include "Siege/BTBSiegeStage.h"
#include "Siege/UI/BTBSiegeHUD.h"
#include "Sim/BTBVehicle.h"

inline void ReadBTBSiegeActions(APlayerController& Controller, ABTBSiegeStage& Stage, FString& Status,
    FBTBPlayerCamera& Camera, float LookSensitivity)
{
    auto* SiegeHUD = Controller.GetHUD<ABTBSiegeHUD>();
    if (SiegeHUD)
    {
        if (Controller.WasInputKeyJustPressed(EKeys::F1))
        {
            SiegeHUD->TogglePropulsion();
        }
        else if (Controller.WasInputKeyJustPressed(EKeys::F2))
        {
            SiegeHUD->ToggleDiagnostics();
        }
        else if (SiegeHUD->AreToolsOpen() && Controller.WasInputKeyJustPressed(EKeys::Escape))
        {
            SiegeHUD->CloseTools();
        }
    }
    const bool bToolsOpen = SiegeHUD && SiegeHUD->AreToolsOpen();
    const bool bRightMouseHeld = Camera.IsLooking();
    const FVector2D Look = Camera.ReadLook(Controller, LookSensitivity);
    const bool bPiloting = Stage.GetPilotedShip() != nullptr;
    const bool bPreview = Stage.GetPreviewHangar() != INDEX_NONE;
    // Siege defaults to a free camera. Hangar preview replaces it while the Ship Actions card is up.
    if (!bPiloting && !bPreview && !Stage.IsFreeSpectator() && !Stage.GetSpectatorShip())
    {
        Stage.ToggleFreeSpectator(Controller);
    }
    if (!bToolsOpen && !bPreview && Controller.WasInputKeyJustPressed(EKeys::Tab))
    {
        Stage.CycleSpectatorTarget(Controller);
        return;
    }
    if (bPreview)
    {
        if (!bToolsOpen && Stage.IsReplacementPreview() && Stage.HasSelectedHangarPreview() &&
            Controller.WasInputKeyJustPressed(EKeys::Enter))
        {
            Stage.ConfirmHangarPreview(Status);
        }
        return;
    }
    if (!bToolsOpen && !bRightMouseHeld && Controller.WasInputKeyJustPressed(EKeys::LeftMouseButton))
    {
        ABTBVehicle* Ship = nullptr;
        float X = 0.0f;
        float Y = 0.0f;
        const AHUD* HUD = Controller.GetHUD();
        if (Controller.GetMousePosition(X, Y) &&
            (!HUD || !HUD->GetHitBoxAtCoordinates(FVector2D(X, Y), true)))
        {
            FHitResult Hit;
            if (Controller.GetHitResultUnderCursorByChannel(
                UEngineTypes::ConvertToTraceType(ECC_Visibility), false, Hit))
            {
                const int32 Bay = Controller.bShowMouseCursor ? Stage.FindSceneHangar(Hit.GetActor()) : INDEX_NONE;
                if (Bay != INDEX_NONE)
                {
                    Stage.PreviewHangarDesign(Bay, Status);
                    return;
                }
                Ship = Cast<ABTBVehicle>(Hit.GetActor());
            }
        }
        Stage.RegisterHullClick(Controller, Ship, FPlatformTime::Seconds());
    }
    if (auto* Ship = Stage.GetPilotedShip())
    {
        const float Yaw = Camera.UpdateOrbit(*Ship, Look);
        Ship->ApplyInputFrame(bToolsOpen ? BTB::Input::FInputFrame{} : ReadBTBFlightInput(Controller),
            Yaw, BTB::Flight::EPropulsionSteering::InputHeading);
        return;
    }
    if (bToolsOpen && !bRightMouseHeld)
    {
        return;
    }
    const FKey SlotKeys[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six};
    for (int32 Slot = 0; Slot < Stage.GetHangarCount() && Slot < UE_ARRAY_COUNT(SlotKeys); ++Slot)
    {
        if (!bToolsOpen && Controller.WasInputKeyJustPressed(SlotKeys[Slot]))
        {
            Stage.PreviewHangarDesign(Slot, Status);
            return;
        }
    }
    if (!bRightMouseHeld && Controller.WasInputKeyJustPressed(EKeys::D))
    {
        Stage.DeployDefender(INDEX_NONE, Status);
    }
    else if (!bToolsOpen && Controller.WasInputKeyJustPressed(EKeys::SpaceBar))
    {
        Stage.BeginWave(Status);
    }
    if (Stage.IsFreeSpectator())
    {
        const auto Axis = [&Controller](const FKey& Positive, const FKey& Negative)
        {
            return static_cast<float>(Controller.IsInputKeyDown(Positive)) - Controller.IsInputKeyDown(Negative);
        };
        Stage.MoveFreeSpectator(FVector(Axis(EKeys::W, EKeys::S), Axis(EKeys::D, EKeys::A),
            Axis(EKeys::E, EKeys::Q)), Look,
            Controller.GetWorld()->GetDeltaSeconds());
    }
}
