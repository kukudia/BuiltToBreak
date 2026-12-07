// Maps held keys to a quantized input frame and owns the UMG HUD/menu presentation.
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Gameplay/BTBMouseLook.h"

#include "BTBAudioSubsystem.h"
#include "Engine/GameViewportClient.h"
#include "Engine/GameInstance.h"
#include "Gameplay/BTBGameSettings.h"
#include "Gameplay/BTBPlayableGameMode.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Input/InputFrame.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Sim/BTBVehicle.h"
#include "UI/BTBHudViewModel.h"
#include "UI/BTBHudWidget.h"
#include "UI/BTBMainMenuWidget.h"
#include "UI/BTBScreenRouter.h"

void ABTBPlayablePlayerController::BeginPlay()
{
    Super::BeginPlay();
    if (UBTBGameSettings* Settings = UBTBGameSettings::LoadOrCreate())
    {
        MouseSensitivity = Settings->MouseSensitivity;
    }
    EnsureWidgets();
}

void ABTBPlayablePlayerController::EnsureWidgets()
{
    if (!HudViewModel)
    {
        HudViewModel = NewObject<UBTBHudViewModel>(this);
    }
    if (!HudWidget)
    {
        HudWidget = CreateWidget<UBTBHudWidget>(this, UBTBHudWidget::StaticClass());
        if (HudWidget)
        {
            HudWidget->SetViewModel(HudViewModel);
        }
    }
    if (!MenuWidget)
    {
        MenuWidget = CreateWidget<UBTBMainMenuWidget>(this, UBTBMainMenuWidget::StaticClass());
        if (MenuWidget)
        {
            MenuWidget->OnLaunchRequested.AddDynamic(this, &ABTBPlayablePlayerController::HandleLaunchRequested);
            MenuWidget->OnSiegeRequested.AddDynamic(this, &ABTBPlayablePlayerController::HandleSiegeRequested);
            MenuWidget->OnTrialRequested.AddDynamic(this, &ABTBPlayablePlayerController::HandleTrialRequested);
            MenuWidget->OnResumeRequested.AddDynamic(this, &ABTBPlayablePlayerController::HandleResumeRequested);
            MenuWidget->OnWorkshopRequested.AddDynamic(this, &ABTBPlayablePlayerController::HandleWorkshopRequested);
        }
    }
}

void ABTBPlayablePlayerController::ShowGameplayUI()
{
    EnsureWidgets();
    HideMenu();
    if (HudWidget)
    {
        if (!HudWidget->IsInViewport())
        {
            HudWidget->AddToViewport(0);
        }
        HudWidget->SetViewModel(HudViewModel);
        HudWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
    bShowMouseCursor = false;
    SetInputMode(FInputModeGameOnly());
    if (UGameInstance* GameInstance = GetGameInstance())
    {
        if (UBTBRouterSubsystem* Router = GameInstance->GetSubsystem<UBTBRouterSubsystem>())
        {
            Router->PushScreen(TEXT("Gameplay"));
        }
    }
}

void ABTBPlayablePlayerController::ShowMenu(bool bPaused)
{
    EnsureWidgets();
    if (HudWidget)
    {
        HudWidget->RemoveFromParent();
    }
    if (MenuWidget)
    {
        if (!bMenuLibraryInitialized)
        {
            TArray<FString> EmptyLibrary;
            MenuWidget->SetDesignLibrary(EmptyLibrary);
            bMenuLibraryInitialized = true;
        }
        MenuWidget->SetPaused(bPaused);
        if (!MenuWidget->IsInViewport())
        {
            MenuWidget->AddToViewport(10);
        }
        MenuWidget->SetVisibility(ESlateVisibility::Visible);
    }
    bShowMouseCursor = true;
    FInputModeGameAndUI InputMode;
    if (MenuWidget)
    {
        InputMode.SetWidgetToFocus(MenuWidget->TakeWidget());
    }
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    InputMode.SetHideCursorDuringCapture(false);
    SetInputMode(InputMode);
    // GameAndUI captures the first mouse-down by default, which makes every UI button need a second
    // click. Menu buttons are single-click targets, so leave capture to Slate.
    if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
    {
        Viewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
    }
    if (UGameInstance* GameInstance = GetGameInstance())
    {
        if (UBTBRouterSubsystem* Router = GameInstance->GetSubsystem<UBTBRouterSubsystem>())
        {
            Router->PushScreen(bPaused ? TEXT("Pause") : TEXT("MainMenu"));
        }
    }
}

void ABTBPlayablePlayerController::HideMenu()
{
    if (MenuWidget && MenuWidget->IsInViewport())
    {
        MenuWidget->RemoveFromParent();
    }
    if (UGameInstance* GameInstance = GetGameInstance())
    {
        if (UBTBRouterSubsystem* Router = GameInstance->GetSubsystem<UBTBRouterSubsystem>())
        {
            if (Router->IsScreenActive(TEXT("Pause")) || Router->IsScreenActive(TEXT("MainMenu")))
            {
                Router->PopScreen();
            }
        }
    }
}

void ABTBPlayablePlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ABTBPlayablePlayerController::FireWeapon);
    InputComponent->BindKey(EKeys::R, IE_Pressed, this, &ABTBPlayablePlayerController::RestartMission);
    InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ABTBPlayablePlayerController::ToggleMenu);
}

void ABTBPlayablePlayerController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    ABTBPlayableGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBPlayableGameMode>();
    if (!Mode)
    {
        return;
    }
    ABTBVehicle* Vehicle = Mode->GetPlayerVehicle();
    if (Mode->IsDemoMode())
    {
        // The demo director owns the input; the controller only refreshes presentation.
        UpdateHud();
        return;
    }

    if (Mode->IsMenuOpen())
    {
        // A neutral frame stops residual cruise motion while the menu is open.
        BTB::Input::FInputFrame Neutral;
        if (IsValid(Vehicle))
        {
            Vehicle->ApplyInputFrame(Neutral, CameraYaw);
        }
        return;
    }
    if (!IsValid(Vehicle) || Mode->GetFlow() != EBTBGameFlow::Playing)
    {
        UpdateHud();
        return;
    }

    if (IsInputKeyDown(EKeys::RightMouseButton))
    {
        const FVector2D Look = ReadBTBMouseLook(*this, MouseSensitivity);
        CameraYaw = FMath::UnwindDegrees(CameraYaw + Look.X);
        CameraPitch = FMath::Clamp(CameraPitch + Look.Y, -60.0f, 30.0f);
    }
    Vehicle->SetCameraYaw(CameraYaw, CameraPitch);

    // Every gameplay action enters the vehicle through this one frame. Hover is an edge, not a held flag.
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
    Frame.SetButton(BTB::Input::EInputButton::Fire, IsInputKeyDown(EKeys::LeftMouseButton));
    Vehicle->ApplyInputFrame(Frame, CameraYaw, BTB::Flight::EPropulsionSteering::InputHeading);

    const bool bHoverHeld = Frame.HasButton(BTB::Input::EInputButton::Hover);
    if (bHoverHeld && !bPreviousHoverHeld)
    {
        if (UGameInstance* GameInstance = GetGameInstance())
        {
            if (UBTBAudioSubsystem* Audio = GameInstance->GetSubsystem<UBTBAudioSubsystem>())
            {
                Audio->PlaySfx(BTB::Audio::EBTBSfx::Hover, FVector::ZeroVector, true, 0.45f);
            }
        }
    }
    bPreviousHoverHeld = bHoverHeld;

    // Fire is a gameplay action above the simulation path; the frame carries the held state.
    if (Frame.HasButton(BTB::Input::EInputButton::Fire) && Mode->GetFlow() == EBTBGameFlow::Playing)
    {
        FireWeapon();
    }
    UpdateHud();
}

void ABTBPlayablePlayerController::UpdateHud()
{
    ABTBPlayableGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBPlayableGameMode>();
    ABTBVehicle* CurrentPlayer = Mode ? Mode->GetPlayerVehicle() : nullptr;
    ABTBVehicle* Target = Mode ? Mode->GetTargetVehicle() : nullptr;
    if (!Mode || !HudViewModel)
    {
        return;
    }

    FBTBHudSnapshot Snapshot;
    if (IsValid(CurrentPlayer))
    {
        Snapshot.HullCurrent = CurrentPlayer->GetDamageModel().GetTotalDurability();
        Snapshot.HullMax = CurrentPlayer->GetDamageModel().GetTotalMaxDurability();
        Snapshot.bHoverPowered = CurrentPlayer->IsHoverPowered();
    }
    Snapshot.TargetsDestroyed = Mode->GetTargetsDestroyed();
    Snapshot.TargetsToWin = Mode->TargetsToWin;
    Snapshot.bCockpitDestroyed = Mode->GetFlow() == EBTBGameFlow::Lost;
    Snapshot.bMissionComplete = Mode->GetFlow() == EBTBGameFlow::Won;
    if (Mode->GetFlow() == EBTBGameFlow::Playing && IsValid(CurrentPlayer) && IsValid(Target))
    {
        Snapshot.bHasTarget = true;
        Snapshot.TargetDistanceM = FVector::Dist(CurrentPlayer->GetActorLocation(), Target->GetActorLocation()) / 100.0f;
        Snapshot.TargetHullFraction = Target->GetDamageModel().GetTotalMaxDurability() > 0.0f
            ? Target->GetDamageModel().GetTotalDurability() / Target->GetDamageModel().GetTotalMaxDurability()
            : 0.0f;
        FHitResult LockHit;
        Snapshot.bTargetLocked = Mode->CanFire(CurrentPlayer, Target, LockHit);
    }
    HudViewModel->Refresh(Snapshot);
    if (HudWidget)
    {
        HudWidget->Refresh();
        FVector2D Screen = FVector2D::ZeroVector;
        const bool bProjected = Snapshot.bHasTarget &&
            UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(this, Target->GetCockpitLocation(), Screen, false);
        HudWidget->SetTargetMarker(Screen, bProjected);
    }
}

void ABTBPlayablePlayerController::FireWeapon()
{
    ABTBPlayableGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBPlayableGameMode>();
    if (!Mode || Mode->IsMenuOpen())
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextShotTime)
    {
        return;
    }
    NextShotTime = Now + 0.35;
    Mode->FirePlayerShot();
}

void ABTBPlayablePlayerController::RestartMission()
{
    if (ABTBPlayableGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBPlayableGameMode>())
    {
        if (Mode->IsMenuOpen())
        {
            return;
        }
        CameraYaw = 0.0f;
        NextShotTime = 0.0;
        Mode->RestartMission();
    }
}

void ABTBPlayablePlayerController::ToggleMenu()
{
    if (ABTBPlayableGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBPlayableGameMode>())
    {
        if (Mode->IsMenuOpen())
        {
            Mode->ResumeMission();
        }
        else
        {
            Mode->OpenMenu();
        }
    }
}

void ABTBPlayablePlayerController::HandleLaunchRequested(FString DesignPath)
{
    ABTBWorldGameMode::OpenFromMenu(this, DesignPath, BTB::Sim::EGameModeTarget::Exploration);
}

void ABTBPlayablePlayerController::HandleSiegeRequested(FString DesignPath, FString BasePath)
{
    ABTBWorldGameMode::OpenFromMenu(this, DesignPath, BTB::Sim::EGameModeTarget::Siege, BasePath);
}

void ABTBPlayablePlayerController::HandleTrialRequested(FString DesignPath)
{
    if (ABTBPlayableGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBPlayableGameMode>())
    {
        CameraYaw = 0.0f;
        NextShotTime = 0.0;
        Mode->StartMission(DesignPath);
    }
}

void ABTBPlayablePlayerController::HandleResumeRequested()
{
    if (ABTBPlayableGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBPlayableGameMode>())
    {
        Mode->ResumeMission();
    }
}

void ABTBPlayablePlayerController::HandleWorkshopRequested()
{
    // The workshop lives in its own baked map so its game mode, camera and UI are isolated from the trial.
    UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/BTB/Maps/L_BuildWorkshop")), true,
        TEXT("game=/Script/BuiltToBreak.BTBBuildGameMode"));
}
