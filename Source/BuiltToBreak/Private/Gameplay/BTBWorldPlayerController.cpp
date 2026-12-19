// World input: routes each mode and translates exploration controls into camera and vehicle commands.
#include "Gameplay/BTBWorldPlayerController.h"
#include "Gameplay/Input/BTBShortcuts.h"
#include "Gameplay/Input/BTBInputProfile.h"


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
#include "UI/Settings/BTBSettingsWidget.h"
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
    UBTBInputProfile::Install(*this);
    if (UBTBGameSettings* Settings = UBTBGameSettings::LoadOrCreate())
    {
        MouseSensitivity = Settings->MouseSensitivity;
        Settings->Apply(GetWorld());
    }
}

void ABTBWorldPlayerController::OpenSettings()
{
    if (!bPauseMenuOpen || SettingsPage)
    {
        return;
    }
    SettingsPage = CreateWidget<UBTBSettingsWidget>(this);
    if (!SettingsPage)
    {
        return;
    }
    PauseWidget->SetVisibility(ESlateVisibility::Collapsed);
    SettingsPage->ShowModal([this]()
    {
        SettingsPage = nullptr;
        MouseSensitivity = UBTBGameSettings::LoadOrCreate()->MouseSensitivity;
        FocusPause();
    });
}

void ABTBWorldPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(BTB::Keys::Primary(TEXT("IA_Dig")), IE_Pressed, this, &ABTBWorldPlayerController::DigTerrain);
    InputComponent->BindKey(BTB::Keys::Primary(TEXT("IA_Build")), IE_Pressed, this, &ABTBWorldPlayerController::BuildTerrain);
    InputComponent->BindKey(BTB::Keys::Primary(TEXT("IA_Siege")), IE_Pressed, this, &ABTBWorldPlayerController::EnterSiegeMode);
    InputComponent->BindKey(EKeys::N, IE_Pressed, this, &ABTBWorldPlayerController::ExitSiegeMode);
    InputComponent->BindKey(BTB::Keys::Primary(TEXT("IA_Menu")), IE_Pressed, this, &ABTBWorldPlayerController::TogglePause);
    InputComponent->BindKey(BTB::Keys::Primary(TEXT("IA_Return")), IE_Pressed, this, &ABTBWorldPlayerController::ReturnExplorationCargo);
    InputComponent->BindAxisKey(BTB::Keys::Primary(TEXT("IA_Wheel")), this, &ABTBWorldPlayerController::ZoomOrbit);
}

void ABTBWorldPlayerController::TogglePause()
{
    if (SettingsPage)
    {
        SettingsPage->CancelChanges();
        return;
    }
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
            },
            [this]() { OpenSettings(); });
    }
    Camera.ReleaseLook(*this);
    PauseWidget->AddToViewport(200);
    bPauseMenuOpen = true;
    SetPause(true);
    FocusPause();
}

void ABTBWorldPlayerController::FocusPause()
{
    PauseWidget->SetVisibility(ESlateVisibility::Visible);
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
    if (SettingsPage)
    {
        SettingsPage->RemoveFromParent();
        SettingsPage = nullptr;
    }
    bPauseMenuOpen = false;
    SetPause(false);
    if (PauseWidget)
    {
        PauseWidget->RemoveFromParent();
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>();
    Camera.SetPointerAvailable(*this, (Mode && Mode->GetSiegeStage()) || IsExplorationPointerRequested(), true);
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
    if (!Mode || bPauseMenuOpen)
    {
        return;
    }
    if (Mode->IsExplorationLost())
    {
        if (WasInputKeyJustPressed(BTB::Keys::Primary(TEXT("IA_Restart"))))
        {
            Mode->RestartExploration();
        }
        return;
    }
    if (ABTBSiegeStage* Siege = Mode->GetSiegeStage(); Siege && Siege->IsStageReady())
    {
        if (Siege->GetMatch().GetPhase() == BTB::Siege::EPhase::Defeat)
        {
            if (WasInputKeyJustPressed(BTB::Keys::Primary(TEXT("IA_Restart"))))
            {
                Mode->RestartSiege();
            }
            return;
        }
        FString Status = Mode->GetCommandStatus();
        ReadBTBSiegeActions(*this, *Siege, Status, Camera, MouseSensitivity);
        Mode->SetCommandStatus(Status);
        return;
    }
    ABTBVehicle* Vehicle = Mode->GetPlayerVehicle();
    if (!IsValid(Vehicle))
    {
        return;
    }
    if (WasInputKeyJustPressed(BTB::Keys::Primary(TEXT("IA_Thrusters"))))
    {
        if (auto* HUD = GetHUD<ABTBSiegeHUD>())
        {
            HUD->TogglePropulsion();
        }
    }
    if (WasInputKeyJustPressed(BTB::Keys::Primary(TEXT("IA_Debug"))))
    {
        if (auto* HUD = GetHUD<ABTBSiegeHUD>())
        {
            HUD->ToggleExplorationStatus();
        }
    }

    const bool bReleasePointer = IsExplorationPointerRequested();
    Camera.SetPointerAvailable(*this, bReleasePointer);
    const float Yaw = Camera.UpdateOrbit(*Vehicle, Camera.ReadLook(*this, MouseSensitivity));
    Vehicle->ApplyInputFrame(ReadBTBFlightInput(*this), Yaw, BTB::Flight::EPropulsionSteering::InputHeading);
    const bool bFireHeld = IsInputKeyDown(BTB::Keys::Primary(TEXT("IA_Fire")));
    // A click begun with the pointer released must end before it can become a fire command.
    bFireRequiresRelease = bFireHeld && (bReleasePointer || bFireRequiresRelease);
    if (auto* Stage = Mode->GetStage())
    {
        FVector ViewOrigin;
        FRotator ViewRotation;
        GetPlayerViewPoint(ViewOrigin, ViewRotation);
        Stage->FireExplorationTurrets(*Vehicle, ViewOrigin, ViewRotation.Vector(),
            bFireHeld && !bReleasePointer && !bFireRequiresRelease);
    }
}

void ABTBWorldPlayerController::ResetExplorationPointer()
{
    bFireRequiresRelease = IsInputKeyDown(BTB::Keys::Primary(TEXT("IA_Fire")));
    Camera.ReleaseLook(*this);
    Camera.SetPointerAvailable(*this, false, true);
}

void ABTBWorldPlayerController::ResetSiegePointer()
{
    Camera.ReleaseLook(*this);
    Camera.SetPointerAvailable(*this, true, true);
}

void ABTBWorldPlayerController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    Camera.CancelLook(*this);
}

bool ABTBWorldPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
    if (Params.Key == BTB::Keys::Primary(TEXT("IA_Navigate")) && !bPauseMenuOpen)
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>();
        const auto* Siege = Mode ? Mode->GetSiegeStage() : nullptr;
        const bool bCanLook = Siege
            ? Siege->IsStageReady() && Siege->GetPreviewHangar() == INDEX_NONE &&
                Siege->GetMatch().GetPhase() != BTB::Siege::EPhase::Defeat
            : Mode && !Mode->IsExplorationLost() && IsValid(Mode->GetPlayerVehicle());
        Camera.HandleMouseButton(*this, Params, bCanLook);
    }
    return Super::InputKey(Params);
}

bool ABTBWorldPlayerController::IsExplorationPointerRequested() const
{
    const auto* HUD = GetHUD<ABTBSiegeHUD>();
    return (HUD && HUD->AreToolsOpen()) ||
        BTB::Keys::Held(*this, TEXT("IA_Alt"));
}

void ABTBWorldPlayerController::ZoomOrbit(float Scroll)
{
    if (!FMath::IsNearlyZero(Scroll))
    {
        Camera.ZoomOrbit(Scroll);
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
