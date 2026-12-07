// Shared keyboard, scene selection and flight actions for standalone and streamed Siege.
#pragma once

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/BTBFlightInput.h"
#include "InputCoreTypes.h"
#include "Siege/BTBSiegeStage.h"
#include "Siege/UI/BTBSiegeHUD.h"
#include "Sim/BTBVehicle.h"

inline void ReadBTBSiegeActions(APlayerController& Controller, ABTBSiegeStage& Stage, FString& Status,
    float LookSensitivity = 1.0f, bool bRightMouseHeld = false)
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
            return;
        }
        if (SiegeHUD->AreToolsOpen())
        {
            if (auto* Ship = Stage.GetPilotedShip())
            {
                // The vehicle retains the last frame until it receives another one.
                FVector ViewLocation;
                FRotator ViewRotation;
                Controller.GetPlayerViewPoint(ViewLocation, ViewRotation);
                Ship->ApplyInputFrame({}, ViewRotation.Yaw);
            }
            return;
        }
    }

    const bool bPiloting = Stage.GetPilotedShip() != nullptr;
    const bool bPreview = Stage.GetPreviewHangar() != INDEX_NONE;
    // Siege defaults to a free camera. Hangar preview replaces it while the Ship Actions card is up.
    if (!bPiloting && !bPreview && !Stage.IsFreeSpectator())
    {
        Stage.ToggleFreeSpectator(Controller);
    }
    const bool bLook = (bRightMouseHeld || Controller.IsInputKeyDown(EKeys::RightMouseButton)) && !bPreview;
    if (bLook && Controller.bShowMouseCursor)
    {
        Controller.bShowMouseCursor = false;
        Controller.bEnableClickEvents = false;
        FInputModeGameOnly GameOnly;
        Controller.SetInputMode(GameOnly);
        if (UGameViewportClient* Viewport = Controller.GetWorld()->GetGameViewport())
        {
            Viewport->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);
        }
    }
    else if (!bLook && !Controller.bShowMouseCursor && !bPiloting)
    {
        Controller.bShowMouseCursor = true;
        Controller.bEnableClickEvents = true;
        FInputModeGameAndUI GameAndUI;
        GameAndUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        GameAndUI.SetHideCursorDuringCapture(false);
        Controller.SetInputMode(GameAndUI);
        if (UGameViewportClient* Viewport = Controller.GetWorld()->GetGameViewport())
        {
            Viewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
        }
    }

    if (Controller.WasInputKeyJustPressed(EKeys::Tab))
    {
        Stage.CycleSpectatorTarget(Controller);
        return;
    }
    if (bPreview)
    {
        if (Controller.WasInputKeyJustPressed(EKeys::Enter))
        {
            Stage.ConfirmHangarPreview(Status);
        }
        else if (Controller.WasInputKeyJustPressed(EKeys::BackSpace))
        {
            Stage.CancelHangarPreview();
            Status.Reset();
        }
        return;
    }
    if (Controller.WasInputKeyJustPressed(EKeys::LeftMouseButton))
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
        FVector ViewLocation;
        FRotator ViewRotation;
        Controller.GetPlayerViewPoint(ViewLocation, ViewRotation);
        Ship->ApplyInputFrame(ReadBTBFlightInput(Controller), ViewRotation.Yaw,
            BTB::Flight::EPropulsionSteering::InputHeading);
        return;
    }
    const FKey SlotKeys[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six};
    for (int32 Slot = 0; Slot < Stage.GetHangarCount() && Slot < UE_ARRAY_COUNT(SlotKeys); ++Slot)
    {
        if (Controller.WasInputKeyJustPressed(SlotKeys[Slot]))
        {
            Stage.PreviewHangarDesign(Slot, Status);
            return;
        }
    }
    if (Controller.WasInputKeyJustPressed(EKeys::D))
    {
        Stage.DeployDefender(INDEX_NONE, Status);
    }
    else if (Controller.WasInputKeyJustPressed(EKeys::SpaceBar))
    {
        Stage.BeginWave(Status);
    }
    if (Stage.IsFreeSpectator())
    {
        const auto Axis = [&Controller](const FKey& Positive, const FKey& Negative)
        {
            return static_cast<float>(Controller.IsInputKeyDown(Positive)) - Controller.IsInputKeyDown(Negative);
        };
        float MouseX = 0.0f;
        float MouseY = 0.0f;
        if (Controller.IsInputKeyDown(EKeys::RightMouseButton) || bRightMouseHeld)
        {
            Controller.GetInputMouseDelta(MouseX, MouseY);
        }
        Stage.MoveFreeSpectator(FVector(Axis(EKeys::W, EKeys::S), Axis(EKeys::D, EKeys::A),
            Axis(EKeys::E, EKeys::Q)), FVector2D(MouseX, MouseY) * LookSensitivity,
            Controller.GetWorld()->GetDeltaSeconds());
    }
}
