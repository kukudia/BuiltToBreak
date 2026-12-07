// World input: routes each mode and translates exploration controls into camera and vehicle commands.
#include "Gameplay/BTBWorldPlayerController.h"

#include "Blueprint/UserWidget.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Gameplay/BTBFlightInput.h"
#include "Gameplay/BTBGameSettings.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "InputCoreTypes.h"
#include "Siege/BTBSiegeInput.h"
#include "Siege/UI/BTBSiegeHUD.h"
#include "Sim/BTBVehicle.h"
#include "UI/BTBPauseWidget.h"
#include "World/BTBWorldStage.h"

ABTBWorldPlayerController::ABTBWorldPlayerController()
{
    // Keep processing the pause overlay and its Esc binding while the world is paused.
    bShouldPerformFullTickWhenPaused = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ABTBWorldPlayerController::BeginPlay()
{
    Super::BeginPlay();
    if (UBTBGameSettings* Settings = UBTBGameSettings::LoadOrCreate())
    {
        MouseSensitivity = Settings->MouseSensitivity;
        Settings->Apply(GetWorld());
    }
}

void ABTBWorldPlayerController::AdjustMasterVolume(float Delta)
{
    if (UBTBGameSettings* Settings = UBTBGameSettings::LoadOrCreate())
    {
        SetMasterVolume(Settings->MasterVolume + Delta);
    }
}

void ABTBWorldPlayerController::AdjustMouseSensitivity(float Delta)
{
    if (UBTBGameSettings* Settings = UBTBGameSettings::LoadOrCreate())
    {
        SetMouseSensitivity(Settings->MouseSensitivity + Delta);
    }
}

void ABTBWorldPlayerController::SetMasterVolume(float Value)
{
    if (UBTBGameSettings* Settings = UBTBGameSettings::LoadOrCreate())
    {
        Settings->MasterVolume = FMath::Clamp(Value, 0.0f, 1.0f);
        Settings->Save();
        Settings->Apply(GetWorld());
    }
}

void ABTBWorldPlayerController::SetMouseSensitivity(float Value)
{
    if (UBTBGameSettings* Settings = UBTBGameSettings::LoadOrCreate())
    {
        Settings->MouseSensitivity = FMath::Clamp(Value, 0.25f, 4.0f);
        MouseSensitivity = Settings->MouseSensitivity;
        Settings->Save();
    }
}

FString ABTBWorldPlayerController::GetSettingsReadout() const
{
    if (UBTBGameSettings* Settings = UBTBGameSettings::LoadOrCreate())
    {
        return FString::Printf(TEXT("VOL %d%%    LOOK %.2f"),
            FMath::RoundToInt(Settings->MasterVolume * 100.0f), Settings->MouseSensitivity);
    }
    return FString();
}

float ABTBWorldPlayerController::GetMasterVolume() const
{
    const UBTBGameSettings* Settings = UBTBGameSettings::LoadOrCreate();
    return Settings ? Settings->MasterVolume : 1.0f;
}

void ABTBWorldPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::Z, IE_Pressed, this, &ABTBWorldPlayerController::DigTerrain);
    InputComponent->BindKey(EKeys::X, IE_Pressed, this, &ABTBWorldPlayerController::BuildTerrain);
    InputComponent->BindKey(EKeys::M, IE_Pressed, this, &ABTBWorldPlayerController::EnterSiegeMode);
    InputComponent->BindKey(EKeys::N, IE_Pressed, this, &ABTBWorldPlayerController::ExitSiegeMode);
    InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ABTBWorldPlayerController::TogglePause);
    InputComponent->BindKey(EKeys::P, IE_Pressed, this, &ABTBWorldPlayerController::ReturnExplorationCargo);
    InputComponent->BindAxisKey(EKeys::MouseWheelAxis, this, &ABTBWorldPlayerController::ZoomOrbit);
}

void ABTBWorldPlayerController::TogglePause()
{
    if (bPauseMenuOpen)
    {
        ResumeGame();
        return;
    }
    ABTBWorldGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    if (!Mode || Mode->IsExplorationLost())
    {
        return;
    }
    if (!PauseWidget)
    {
        PauseWidget = CreateWidget<UBTBPauseWidget>(this, UBTBPauseWidget::StaticClass());
        if (!PauseWidget)
        {
            return;
        }
        PauseWidget->SetActions(
            [this]() { ResumeGame(); },
            [this]() { RestartFromPause(); },
            [this]()
            {
                ResumeGame();
                if (ABTBWorldGameMode* WorldMode = GetWorld() ? GetWorld()->GetAuthGameMode<ABTBWorldGameMode>() : nullptr)
                {
                    WorldMode->ReturnToMenu();
                }
            });
        PauseWidget->SetSettingsActions(
            [this](float Value) { SetMasterVolume(Value); },
            [this](float Value) { SetMouseSensitivity(Value); },
            [this]() { return GetSettingsReadout(); },
            [this]() { return GetMasterVolume(); },
            [this]() { return GetMouseSensitivity(); });
    }
    if (bRightMouseLookHeld)
    {
        SetSiegeRightMouseLook(false);
    }
    PauseWidget->AddToViewport(200);
    bPauseMenuOpen = true;
    SetPause(true);
    bShowMouseCursor = true;
    FInputModeUIOnly InputMode;
    InputMode.SetWidgetToFocus(PauseWidget->TakeWidget());
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    SetInputMode(InputMode);
    PauseWidget->SetKeyboardFocus();
}

void ABTBWorldPlayerController::ResumeGame()
{
    if (!bPauseMenuOpen)
    {
        return;
    }
    bPauseMenuOpen = false;
    SetPause(false);
    if (PauseWidget)
    {
        PauseWidget->RemoveFromParent();
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>();
    if (Mode && Mode->GetSiegeStage())
    {
        SetSiegeRightMouseLook(false);
        FInputModeGameAndUI InputMode;
        InputMode.SetHideCursorDuringCapture(false);
        SetInputMode(InputMode);
    }
    else
    {
        bShowMouseCursor = false;
        SetInputMode(FInputModeGameOnly());
    }
}

void ABTBWorldPlayerController::RestartFromPause()
{
    if (!bPauseMenuOpen)
    {
        return;
    }
    ABTBWorldGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    ResumeGame();
    if (Mode)
    {
        Mode->RestartFromPause();
    }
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
        ReadBTBSiegeActions(*this, *Siege, Status, MouseSensitivity, IsRightMouseLookHeld());
        Mode->SetCommandStatus(Status);
        return;
    }
    ABTBVehicle* Vehicle = Mode->GetPlayerVehicle();
    if (!IsValid(Vehicle))
    {
        return;
    }
    if (WasInputKeyJustPressed(EKeys::F1))
    {
        if (auto* HUD = GetHUD<ABTBSiegeHUD>())
        {
            HUD->TogglePropulsion();
        }
    }
    if (WasInputKeyJustPressed(EKeys::F2))
    {
        if (auto* HUD = GetHUD<ABTBSiegeHUD>())
        {
            HUD->ToggleExplorationStatus();
        }
    }

    const auto* HUD = GetHUD<ABTBSiegeHUD>();
    const bool bReleasePointer = (HUD && HUD->AreToolsOpen()) ||
        IsInputKeyDown(EKeys::LeftAlt) || IsInputKeyDown(EKeys::RightAlt);
    const bool bPointerChanged = bReleasePointer != bShowMouseCursor;
    if (bPointerChanged)
    {
        SetExplorationPointerReleased(bReleasePointer);
    }
    const bool bOrbitHeld = IsInputKeyDown(EKeys::RightMouseButton);
    if (!bReleasePointer && !bPointerChanged && bOrbitHeld)
    {
        float MouseX = 0.0f;
        float MouseY = 0.0f;
        GetInputMouseDelta(MouseX, MouseY);
        CameraYaw = FMath::UnwindDegrees(CameraYaw + MouseX * 0.2f * MouseSensitivity);
        CameraPitch = FMath::Clamp(CameraPitch - MouseY * 0.2f, -60.0f, 30.0f);
    }
    // The selected design can be far larger than Finch. Frame its horizontal extent at the default zoom.
    const FVector Extent = Vehicle->GetAssembly().BoundsCm.GetExtent();
    const float FrameDistance = FMath::Max(3200.0f, static_cast<float>(FMath::Max(Extent.X, Extent.Y) * 3.5));
    Vehicle->SetCameraOrbit(CameraYaw, CameraPitch, FrameDistance * OrbitScale);

    Vehicle->ApplyInputFrame(ReadBTBFlightInput(*this), CameraYaw, BTB::Flight::EPropulsionSteering::InputHeading);
    const bool bFireHeld = IsInputKeyDown(EKeys::LeftMouseButton);
    // A click begun with the pointer released must end before it can become a fire command.
    bFireRequiresRelease = bFireHeld && (bReleasePointer || bFireRequiresRelease);
    if (auto* Stage = Mode->GetStage())
    {
        FVector ViewOrigin;
        FRotator ViewRotation;
        GetPlayerViewPoint(ViewOrigin, ViewRotation);
        Stage->FireExplorationTurrets(*Vehicle, ViewOrigin, ViewRotation.Vector(),
            bFireHeld && !bReleasePointer && !bFireRequiresRelease && !bOrbitHeld);
    }
}

void ABTBWorldPlayerController::ResetExplorationPointer()
{
    bFireRequiresRelease = IsInputKeyDown(EKeys::LeftMouseButton);
    SetExplorationPointerReleased(false);
}

void ABTBWorldPlayerController::SetSiegeRightMouseLook(bool bHeld)
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>();
    const auto* Stage = Mode ? Mode->GetSiegeStage() : nullptr;
    bRightMouseLookHeld = Stage && SetBTBSiegeMouseLook(*this, *Stage, bHeld);
}

void ABTBWorldPlayerController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    if (bRightMouseLookHeld)
    {
        SetSiegeRightMouseLook(false);
    }
}

bool ABTBWorldPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
    if (Params.Key == EKeys::RightMouseButton)
    {
        if (Params.Event == IE_Pressed || Params.Event == IE_DoubleClick)
        {
            SetSiegeRightMouseLook(true);
        }
        else if (Params.Event == IE_Released)
        {
            SetSiegeRightMouseLook(false);
        }
    }
    return Super::InputKey(Params);
}

void ABTBWorldPlayerController::SetExplorationPointerReleased(bool bReleased)
{
    bShowMouseCursor = bReleased;
    bEnableClickEvents = bReleased;
    if (bReleased)
    {
        FInputModeGameAndUI InputMode;
        InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
        InputMode.SetHideCursorDuringCapture(false);
        SetInputMode(InputMode);
        // Temporary capture delivers the first press to the Canvas HUD and releases on mouse-up.
    }
    else
    {
        SetInputMode(FInputModeGameOnly());
    }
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
    // The siege input reader closes the drawer before Escape can change the scene.
    if (auto* SiegeHUD = GetHUD<ABTBSiegeHUD>(); SiegeHUD && SiegeHUD->AreToolsOpen())
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>();
        if (Mode && !Mode->GetSiegeStage())
        {
            SiegeHUD->CloseTools();
        }
        return;
    }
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
