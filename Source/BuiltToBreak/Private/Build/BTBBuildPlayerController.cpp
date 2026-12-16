// Translates the workshop's keys and cursor into build-core calls. UI intents and world input share the
// same target/selection state, so a toolbar click and a keyboard shortcut cannot diverge.
#include "Build/BTBBuildPlayerController.h"
#include "DesignGeneration/VehicleGenerator.h"
#include "UI/BTBLanguage.h"
#include "Gameplay/Input/BTBInputProfile.h"

#include "Build/BTBBuildGameMode.h"
#include "Build/BTBBuildStage.h"
#include "Build/BuildWorkshop.h"
#include "Gameplay/BTBGameSettings.h"
#include "Gameplay/BTBMouseLook.h"
#include "HAL/PlatformTime.h"
#include "Misc/ConfigCacheIni.h"

#include "HAL/PlatformMisc.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/SpectatorPawn.h"
#include "InputCoreTypes.h"
#include "UI/BTBBuildWidget.h"
#include "UI/Settings/BTBSettingsWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogBTBBuildInput, Log, All);

void ABTBBuildPlayerController::BeginPlay()
{
    Super::BeginPlay();
    UBTBInputProfile::Install(*this);
    if (const auto* Settings = UBTBGameSettings::LoadOrCreate())
    {
        MouseSensitivity = Settings->MouseSensitivity;
    }
    // The workshop drives the spectator camera itself; the stock pawn bindings would double the arrows.
    if (ASpectatorPawn* Spectator = Cast<ASpectatorPawn>(GetPawn()))
    {
        Spectator->bAddDefaultMovementBindings = false;
        if (USphereComponent* Collision = Spectator->GetCollisionComponent())
        {
            Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        if (UStaticMeshComponent* Mesh = Spectator->GetMeshComponent())
        {
            Mesh->SetVisibility(false);
        }
    }
    EnsureWidget();
    if (ABTBBuildGameMode* Mode = GetBuildMode(); Mode && Mode->GetWorkshop())
    {
        bool bEnabled = false;
        GConfig->GetBool(TEXT("BTB.Workshop"), TEXT("AutoOrient"), bEnabled, GGameUserSettingsIni);
        Mode->GetWorkshop()->SetAutoOrientEnabled(bEnabled);
    }
    if (IsValid(GetPawn()))
    {
        const FRotator Current = GetControlRotation();
        CameraYaw = Current.Yaw;
        CameraPitch = Current.Pitch;
    }
    FocusCamera();
}

ABTBBuildGameMode* ABTBBuildPlayerController::GetBuildMode() const
{
    return GetWorld() ? GetWorld()->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
}

ABTBBuildStage* ABTBBuildPlayerController::GetStage() const
{
    const ABTBBuildGameMode* Mode = GetBuildMode();
    return Mode ? Mode->GetStage() : nullptr;
}

void ABTBBuildPlayerController::EnsureWidget()
{
    ABTBBuildGameMode* Mode = GetBuildMode();
    if (!Mode || !Mode->GetWorkshop() || BuildWidget)
    {
        return;
    }
    BuildWidget = CreateWidget<UBTBBuildWidget>(this, UBTBBuildWidget::StaticClass());
    if (!BuildWidget)
    {
        return;
    }
    BuildWidget->SetWorkshop(Mode->GetWorkshop());
    BuildWidget->SetStage(Mode->GetStage());
    BuildWidget->OnIntent.AddDynamic(this, &ABTBBuildPlayerController::HandleIntent);
    BuildWidget->AddToViewport(0);
    // Panels stay clickable while empty world areas keep sending clicks to the controller.
    BuildWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    BuildWidget->Refresh();
    RestoreWorkshopInput();
}

void ABTBBuildPlayerController::RestoreWorkshopInput()
{
    bShowMouseCursor = true;
    FInputModeGameAndUI InputMode;
    InputMode.SetWidgetToFocus(BuildWidget->TakeWidget());
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    InputMode.SetHideCursorDuringCapture(false);
    SetInputMode(InputMode);
}

void ABTBBuildPlayerController::OpenSettings()
{
    if (!BuildWidget || SettingsPage)
    {
        return;
    }
    SettingsPage = CreateWidget<UBTBSettingsWidget>(this);
    if (!SettingsPage)
    {
        return;
    }
    BuildWidget->SetVisibility(ESlateVisibility::Hidden);
    SettingsPage->ShowModal([this, OldLanguage = BTB::UI::Language()]()
    {
        SettingsPage = nullptr;
        MouseSensitivity = UBTBGameSettings::LoadOrCreate()->MouseSensitivity;
        if (OldLanguage != BTB::UI::Language())
        {
            // Rebuild translated controls without rebuilding the workshop or dropping unsaved edits.
            const FString Name = BuildWidget->GetNameInput();
            BuildWidget->RemoveFromParent();
            BuildWidget = nullptr;
            EnsureWidget();
            if (BuildWidget)
            {
                BuildWidget->RestorePause(Name);
            }
            return;
        }
        BuildWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        RestoreWorkshopInput();
    });
}

void ABTBBuildPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ABTBBuildPlayerController::PlaceOrSelect);
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &ABTBBuildPlayerController::ReleaseAxisDrag);
    InputComponent->BindKey(EKeys::T, IE_Pressed, this, &ABTBBuildPlayerController::ToggleAutoOrient);
    InputComponent->BindKey(EKeys::Delete, IE_Pressed, this, &ABTBBuildPlayerController::DeleteBlock);
    InputComponent->BindKey(EKeys::Z, IE_Pressed, this, &ABTBBuildPlayerController::UndoKey);
    InputComponent->BindKey(EKeys::Y, IE_Pressed, this, &ABTBBuildPlayerController::RedoKey);
    InputComponent->BindKey(EKeys::S, IE_Pressed, this, &ABTBBuildPlayerController::SaveKey);
    InputComponent->BindKey(EKeys::R, IE_Pressed, this, &ABTBBuildPlayerController::RotatePendingKey);
    InputComponent->BindKey(EKeys::F3, IE_Pressed, this, &ABTBBuildPlayerController::ToggleDebugKey);
    InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ABTBBuildPlayerController::ExitWorkshop);
    InputComponent->BindKey(EKeys::F, IE_Pressed, this, &ABTBBuildPlayerController::FocusCamera);
    const FKey HotbarKeys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
        EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(HotbarKeys); ++Index)
    {
        FInputKeyBinding Binding(FInputChord(HotbarKeys[Index], false, false, false, false), IE_Pressed);
        Binding.KeyDelegate.GetDelegateForManualSet().BindUObject(this, &ABTBBuildPlayerController::UseHotbar, Index);
        InputComponent->KeyBindings.Add(MoveTemp(Binding));
        FInputKeyBinding AssignBinding(FInputChord(HotbarKeys[Index], true, false, false, false), IE_Pressed);
        AssignBinding.KeyDelegate.GetDelegateForManualSet().BindUObject(this, &ABTBBuildPlayerController::UseHotbar, Index);
        InputComponent->KeyBindings.Add(MoveTemp(AssignBinding));
    }
}

void ABTBBuildPlayerController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    if (SettingsPage)
    {
        return;
    }
    ABTBBuildGameMode* Mode = GetBuildMode();
    if (!Mode || !Mode->IsReady())
    {
        return;
    }
    if (!BuildWidget)
    {
        // The controller can BeginPlay before the game mode finishes loading the workshop.
        EnsureWidget();
        if (!BuildWidget)
        {
            return;
        }
    }
    if (APawn* ControlledPawn = GetPawn())
    {
        if (!bConfiguredPawn)
        {
            if (ASpectatorPawn* Spectator = Cast<ASpectatorPawn>(ControlledPawn))
            {
                Spectator->bAddDefaultMovementBindings = false;
                if (USphereComponent* Collision = Spectator->GetCollisionComponent())
                {
                    Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                }
            }
            bConfiguredPawn = true;
        }
        if (!bFocusedConstruct)
        {
            FocusCamera();
            bFocusedConstruct = true;
        }
        UpdateNavigation(DeltaSeconds);
        if (ABTBBuildStage* Stage = GetStage())
        {
            const bool bWasRevealing = Stage->IsRevealingDesign();
            const int32 PreviousBlockCount = Stage->GetRenderedBlockCount();
            if (bNavigating)
            {
                Stage->FinishDesignReveal();
            }
            else
            {
                Stage->TickDesignReveal(*ControlledPawn, DeltaSeconds);
            }
            if (BuildWidget && bWasRevealing &&
                (!Stage->IsRevealingDesign() || Stage->GetRenderedBlockCount() != PreviousBlockCount))
            {
                BuildWidget->RefreshStats();
            }
        }
        Mode->GetWorkshop()->SetCameraLocation(ControlledPawn->GetActorLocation());
    }
    if (AxisDrag.IsSet())
    {
        if (!IsEditingWorld() || !IsInputKeyDown(EKeys::LeftMouseButton))
        {
            CancelAxisDrag();
        }
        else
        {
            UpdateAxisDrag();
            return;
        }
    }
    if (IsEditingWorld())
    {
        ManipulateSelection();
    }
    UpdateGhostPreview();
}

bool ABTBBuildPlayerController::IsEditingWorld() const
{
    const ABTBBuildStage* Stage = GetStage();
    return !bNavigating && (!Stage || !Stage->IsRevealingDesign()) &&
        (!BuildWidget || !BuildWidget->BlocksWorldInput());
}

void ABTBBuildPlayerController::BeginNavigate()
{
    if (bNavigating || (BuildWidget && BuildWidget->BlocksWorldInput()))
    {
        return;
    }
    bNavigating = true;
    bShowMouseCursor = false;
    // SceneViewport sees the hidden cursor before applying its high precision mouse capture.
}

void ABTBBuildPlayerController::EndNavigate()
{
    if (!bNavigating)
    {
        return;
    }
    bNavigating = false;
    bShowMouseCursor = true;
}

void ABTBBuildPlayerController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    EndNavigate();
}

void ABTBBuildPlayerController::UpdateNavigation(float DeltaSeconds)
{
    if (bNavigating)
    {
        UpdateCamera(DeltaSeconds);
    }
}

bool ABTBBuildPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
    if (Params.Key == EKeys::A && Params.Event == IE_Pressed && IsEditingWorld() &&
        (IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl)))
    {
        HandleIntent(TEXT("SelectAll"), FString(), 0);
        return true;
    }
    if (Params.Key == EKeys::F2 && Params.Event == IE_Pressed && BuildWidget &&
        !bNavigating && !BuildWidget->IsTextInputFocused())
    {
        BuildWidget->ToggleDiagnosticPanel();
        return true;
    }
    if (Params.Key == EKeys::RightMouseButton)
    {
        if (Params.Event == IE_Pressed || Params.Event == IE_DoubleClick)
        {
            BeginNavigate();
        }
        else if (Params.Event == IE_Released)
        {
            EndNavigate();
        }
    }
    return Super::InputKey(Params);
}

void ABTBBuildPlayerController::UpdateCamera(float DeltaSeconds)
{
    APawn* ControlledPawn = GetPawn();
    const FVector2D Look = ReadBTBMouseLook(*this, MouseSensitivity);
    const FRotator Current = GetControlRotation();
    CameraYaw = FMath::UnwindDegrees(Current.Yaw + Look.X);
    CameraPitch = FMath::ClampAngle(Current.Pitch + Look.Y, -89.0f, 89.0f);
    const FRotator Rotation(CameraPitch, CameraYaw, 0.0f);
    SetControlRotation(Rotation);

    if (!ControlledPawn || !bNavigating)
    {
        return;
    }
    const FVector Input = UBTBInputProfile::ReadMovement(*this);
    const FRotationMatrix Axes(Rotation);
    // Lift is world-up even when looking steeply down.
    const FVector Move = Axes.GetUnitAxis(EAxis::X) * Input.X +
        Axes.GetUnitAxis(EAxis::Y) * Input.Y + FVector::UpVector * Input.Z;
    const float Speed = FreeFlySpeedCmPerSecond *
        (UBTBInputProfile::Read(*this, TEXT("IA_Brake")) > 0 ? SprintMultiplier : 1.0f);
    ControlledPawn->AddActorWorldOffset(Move * Speed * DeltaSeconds);
}

void ABTBBuildPlayerController::ManipulateSelection()
{
    ABTBBuildGameMode* Mode = GetBuildMode();
    if (!Mode || !Mode->GetWorkshop())
    {
        return;
    }
    BTB::Build::FBuildWorkshop* Workshop = Mode->GetWorkshop();
    const BTB::Build::EBuildTool Tool = Workshop->GetTool();
    if ((Tool != BTB::Build::EBuildTool::Move && Tool != BTB::Build::EBuildTool::Rotate) ||
        !Workshop->GetSelectedBlock())
    {
        return;
    }

    if (IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl))
    {
        return;
    }
    const int32 ForwardStep = (WasInputKeyJustPressed(EKeys::W) ? 1 : 0) -
        (WasInputKeyJustPressed(EKeys::S) ? 1 : 0);
    const int32 RightStep = (WasInputKeyJustPressed(EKeys::D) ? 1 : 0) -
        (WasInputKeyJustPressed(EKeys::A) ? 1 : 0);
    const int32 UpStep = (WasInputKeyJustPressed(EKeys::Q) ? 1 : 0) -
        (WasInputKeyJustPressed(EKeys::E) ? 1 : 0);
    if (ForwardStep == 0 && RightStep == 0 && UpStep == 0)
    {
        return;
    }

    const FVector Forward = NearestWorldAxis(CameraYaw);
    const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
    const FVector Up = FVector::UpVector;
    const bool bShift = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
    FString Error;
    bool bApplied = false;

    if (Tool == BTB::Build::EBuildTool::Move)
    {
        if (ForwardStep != 0)
        {
            bApplied = Workshop->MoveSelected(Forward, ForwardStep, bShift, Error);
        }
        else if (RightStep != 0)
        {
            bApplied = Workshop->MoveSelected(Right, RightStep, bShift, Error);
        }
        else
        {
            bApplied = Workshop->MoveSelected(Up, UpStep, bShift, Error);
        }
    }
    else
    {
        if (ForwardStep != 0)
        {
            bApplied = Workshop->RotateSelected(Forward, 90.0f * ForwardStep, Error);
        }
        else if (RightStep != 0)
        {
            bApplied = Workshop->RotateSelected(Right, 90.0f * RightStep, Error);
        }
        else
        {
            bApplied = Workshop->RotateSelected(Up, 90.0f * UpStep, Error);
        }
    }

    if (!bApplied)
    {
        if (Error.IsEmpty())
        {
            Error = BTB_LABEL("BuildPlayerController.ThatEditIsNotPossible");
        }
        ShowError(Error);
        if (const BTB::Build::FPlacedBlock* Selected = Workshop->GetSelectedBlock())
        {
            if (ABTBBuildStage* Stage = GetStage())
            {
                Stage->PlayRejectedFeedback(Selected->CenterCm);
            }
        }
    }
    else if (BuildWidget)
    {
        BuildWidget->ClearToast();
    }
}

void ABTBBuildPlayerController::UpdateGhostPreview()
{
    ABTBBuildGameMode* Mode = GetBuildMode();
    ABTBBuildStage* Stage = GetStage();
    if (!Mode || !Mode->GetWorkshop() || !Stage)
    {
        return;
    }
    BTB::Build::FBuildWorkshop* Workshop = Mode->GetWorkshop();
    if (!IsEditingWorld())
    {
        Stage->ClearGhost();
        return;
    }
    if (Workshop->GetTool() != BTB::Build::EBuildTool::Build)
    {
        Stage->ClearGhost();
        if (!BuildWidget)
        {
            return;
        }
        if (Workshop->IsAllSelected())
        {
            BuildWidget->SetHint(BTB_LABEL("BuildPlayerController.DragAxisMoveOrRotateDelRemoves"));
        }
        else if (Workshop->GetSelectedBlock())
        {
            BuildWidget->SetHint(Workshop->GetTool() == BTB::Build::EBuildTool::Move
                ? BTB_LABEL("BuildPlayerController.MoveDragAnArrowShiftDuplicatesDel")
                : Workshop->GetTool() == BTB::Build::EBuildTool::Rotate
                    ? BTB_LABEL("BuildPlayerController.RotateDragARingForQuarterTurns")
                    : BTB_LABEL("BuildPlayerController.SelectLmbPicksABlockChooseA"));
        }
        else
        {
            BuildWidget->SetHint(BTB_LABEL("BuildPlayerController.SelectLmbPicksABlockCtrlA"));
        }
        return;
    }

    FVector Origin = FVector::ZeroVector;
    FVector Direction = FVector::ZeroVector;
    if (!GetCursorRay(Origin, Direction))
    {
        Stage->ClearGhost();
        if (BuildWidget)
        {
            BuildWidget->SetHint(BTB_LABEL("BuildPlayerController.BuildMoveTheCursorOverTheGrid"));
        }
        return;
    }
    BTB::Build::FBuildPreviewResult Preview;
    Workshop->PreviewAt(Origin, Direction, Preview);
    Stage->SetGhost(Preview);
    if (BuildWidget)
    {
        if (!Preview.bHit)
        {
            BuildWidget->SetHint(FString::Format(BTB_LABEL("BuildPlayerController.BuildRRotatesTheGhost"), {FString::Printf(TEXT("%s"), Preview.Reason.IsEmpty() ? BTB_LABEL("BuildPlayerController.AimAtTheGrid") : *Preview.Reason)}));
        }
        else if (!Preview.bValid)
        {
            BuildWidget->SetHint(FString::Format(BTB_LABEL("BuildPlayerController.BuildBlocked"), {FString::Printf(TEXT("%s"), *Preview.Reason)}));
        }
        else
        {
            BuildWidget->SetHint(Workshop->IsAutoOrientEnabled()
                ? BTB_LABEL("BuildPlayerController.BuildLmbPlacesRRotatesTAuto")
                : BTB_LABEL("BuildPlayerController.BuildLmbPlacesRRotatesTAuto.2"));
        }
    }
}

void ABTBBuildPlayerController::PlaceOrSelect()
{
    ABTBBuildGameMode* Mode = GetBuildMode();
    ABTBBuildStage* Stage = GetStage();
    if (!Mode || !Mode->GetWorkshop() || !Stage || !IsEditingWorld())
    {
        return;
    }
    BTB::Build::FBuildWorkshop* Workshop = Mode->GetWorkshop();
    FVector Origin = FVector::ZeroVector;
    FVector Direction = FVector::ZeroVector;
    if (!GetCursorRay(Origin, Direction))
    {
        return;
    }

    if (Workshop->GetTool() == BTB::Build::EBuildTool::Build)
    {
        FString Error;
        if (!Workshop->PlacePreview(Origin, Direction, Error))
        {
            ShowError(Error.IsEmpty() ? BTB_LABEL("BuildPlayerController.TheBlockCannotBePlacedHere") : Error);
            const BTB::Build::FBuildPreviewResult& Preview = Stage->GetLastPreview();
            const FVector RejectPoint = Preview.bHit
                ? Preview.CenterCm
                : (GetPawn() ? GetPawn()->GetActorLocation() + Direction * 500.0f : Origin + Direction * 500.0f);
            Stage->PlayRejectedFeedback(RejectPoint);
            return;
        }
        if (BuildWidget)
        {
            BuildWidget->ClearToast();
        }
        return;
    }

    if (BeginAxisDrag(Origin, Direction))
    {
        return;
    }
    int32 BlockId = INDEX_NONE;
    FVector Point = FVector::ZeroVector;
    FVector Normal = FVector::ZeroVector;
    if (Workshop->PickBlock(Origin, Direction, Workshop->GetBuildRangeCm(), BlockId, Point, Normal))
    {
        if (!Workshop->IsAllSelected() && Workshop->GetSelectedBlockId() == BlockId)
        {
            Workshop->ClearSelection();
        }
        else
        {
            Workshop->SelectBlock(BlockId);
        }
    }
    else
    {
        Workshop->ClearSelection();
    }
}

void ABTBBuildPlayerController::DeleteBlock()
{
    ABTBBuildGameMode* Mode = GetBuildMode();
    if (!Mode || !Mode->GetWorkshop() || !IsEditingWorld())
    {
        return;
    }
    FString Error;
    if (!Mode->GetWorkshop()->DeleteSelected(Error))
    {
        ShowError(Error);
        return;
    }
    if (BuildWidget)
    {
        BuildWidget->ClearToast();
    }
}

void ABTBBuildPlayerController::UndoKey()
{
    if ((!IsInputKeyDown(EKeys::LeftControl) && !IsInputKeyDown(EKeys::RightControl)) ||
        !IsEditingWorld())
    {
        return;
    }
    HandleIntent(TEXT("Undo"), FString(), 0);
}

void ABTBBuildPlayerController::RedoKey()
{
    if ((!IsInputKeyDown(EKeys::LeftControl) && !IsInputKeyDown(EKeys::RightControl)) ||
        !IsEditingWorld())
    {
        return;
    }
    HandleIntent(TEXT("Redo"), FString(), 0);
}

void ABTBBuildPlayerController::SaveKey()
{
    if ((BuildWidget && BuildWidget->IsTextInputFocused()) ||
        (!IsInputKeyDown(EKeys::LeftControl) && !IsInputKeyDown(EKeys::RightControl)))
    {
        return;
    }
    HandleIntent(TEXT("Save"), FString(), 0);
}

void ABTBBuildPlayerController::RotatePendingKey()
{
    ABTBBuildGameMode* Mode = GetBuildMode();
    if (!Mode || !Mode->GetWorkshop() || !IsEditingWorld())
    {
        return;
    }
    Mode->GetWorkshop()->RotatePending(1);
}

void ABTBBuildPlayerController::ToggleDebugKey()
{
    if (ABTBBuildStage* Stage = GetStage())
    {
        Stage->ToggleDebugDraw();
    }
    if (BuildWidget)
    {
        BuildWidget->Refresh();
    }
}

void ABTBBuildPlayerController::ExitWorkshop()
{
    if (AxisDrag.IsSet())
    {
        CancelAxisDrag();
        return;
    }
    if (ABTBBuildGameMode* Mode = GetBuildMode())
    {
        if (BuildWidget && !bNavigating)
        {
            BuildWidget->Back();
        }
    }
}

void ABTBBuildPlayerController::UseHotbar(int32 Index)
{
    if (BuildWidget && !bNavigating && !BuildWidget->IsTextInputFocused())
    {
        const bool bAssign = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
        BuildWidget->UseHotbar(Index, bAssign);
    }
}

void ABTBBuildPlayerController::HandleIntent(FName Intent, FString Value, int32 Index)
{
    CancelAxisDrag();
    if (Intent == TEXT("Settings"))
    {
        OpenSettings();
        return;
    }
    ABTBBuildGameMode* Mode = GetBuildMode();
    ABTBBuildStage* Stage = GetStage();
    if (!Mode || !Mode->GetWorkshop() || !Stage)
    {
        return;
    }
    BTB::Build::FBuildWorkshop* Workshop = Mode->GetWorkshop();
    FString Error;
    bool bHandled = true;
    bool bRefocus = false;
    bool bReveal = false;
    FString GenerationToast;

    if (Intent == TEXT("TargetKind"))
    {
        const BTB::Build::EBuildTargetKind Kind = static_cast<BTB::Build::EBuildTargetKind>(
            FMath::Clamp(Index, 0, 3));
        bHandled = Mode->SwitchTargetKind(Kind, Error);
        bRefocus = bHandled;
    }
    else if (Intent == TEXT("LoadDesign"))
    {
        const bool bChanged = !Workshop->GetTarget().Name.Equals(Value.TrimStartAndEnd(), ESearchCase::CaseSensitive);
        bHandled = Workshop->SwitchTarget(Workshop->GetTargetKind(), Value, Error);
        bReveal = bHandled && bChanged;
    }
    else if (Intent == TEXT("GenerateVehicle"))
    {
        using namespace BTB::DesignGeneration;
        using BTB::Build::EBuildTargetKind;
        const EBuildTargetKind Kind = Workshop->GetTargetKind();
        FVehicleRequest Request;
        FString Name, Seed, Turrets, DetailedError;
        int32 ClassIndex = INDEX_NONE;
        bHandled = false;
        if (Kind != EBuildTargetKind::PlayerDesign && Kind != EBuildTargetKind::EnemyDesign)
        {
            Error = BTB_LABEL("Build.Generation.Unavailable");
        }
        else if (!BuildWidget || !BuildWidget->ReadVehicleGenerationForm(Name, Seed, Turrets, ClassIndex) ||
            ClassIndex < 0 || ClassIndex > 2 || !ParseGenerationInteger(Seed, Request.Seed) ||
            !ParseGenerationInteger(Turrets, Request.TurretCount) || Request.TurretCount < 0 ||
            Request.TurretCount > MaxVehicleTurrets ||
            !BTB::Build::FBuildLibrary::IsValidName(Name, DetailedError))
        {
            Error = BTB_LABEL("Build.Generation.Invalid");
        }
        else if (Workshop->GetLibrary().Exists(Kind, Name) ||
            Name.Equals(Workshop->GetCurrentName(), ESearchCase::IgnoreCase))
        {
            Error = BTB_LABEL("Build.Generation.Exists");
        }
        else
        {
            Request.Class = static_cast<EVehicleClass>(ClassIndex);
            auto Result = GenerateVehicle(Request, Workshop->GetCatalog());
            if (!Result.Design.IsSet())
            {
                UE_LOG(LogBTBBuildInput, Warning, TEXT("Vehicle generation: %s: %s"),
                    *Result.Report.Code, *Result.Report.Detail);
                Error = BTB_LABEL("Build.Generation.SearchFailed");
            }
            else if (!Workshop->CreateAndOpenVehicle(Name, *Result.Design, DetailedError))
            {
                UE_LOG(LogBTBBuildInput, Warning, TEXT("Vehicle generation publication: %s"), *DetailedError);
                Error = Workshop->GetLibrary().Exists(Kind, Name)
                    ? BTB_LABEL("Build.Generation.Exists") : BTB_LABEL("Build.Generation.SaveFailed");
            }
            else
            {
                const auto& R = Result.Report;
                GenerationToast = FString::Format(BTB_LABEL("Build.Generation.Saved"), {*Name,
                    FString::FromInt(R.PartCount), FString::FromInt(R.TurretCount),
                    FString::Printf(TEXT("%.1f"), R.MassKg), FString::Printf(TEXT("%.0f"), R.DeliveredPower),
                    FString::Printf(TEXT("%.0f"), R.RequestedPower)});
                Workshop->SetStatus(GenerationToast);
                bHandled = true;
                bRefocus = true;
                BuildWidget->SetUserFocus(this);
                Stage->FocusCameraOnConstruct(GetPawn());
            }
        }
    }
    else if (Intent == TEXT("New"))
    {
        const FString Name = Value.TrimStartAndEnd();
        if (Name.IsEmpty())
        {
            Error = BTB_LABEL("BuildPlayerController.TypeANameInTheDesignField");
            bHandled = false;
        }
        else
        {
            bHandled = Workshop->NewTarget(Workshop->GetTargetKind(), Name, Error);
        }
        bRefocus = bHandled;
    }
    else if (Intent == TEXT("Rename"))
    {
        const FString Name = Value.TrimStartAndEnd();
        if (Name.IsEmpty())
        {
            Error = BTB_LABEL("BuildPlayerController.TypeTheNewNameInTheDesign");
            bHandled = false;
        }
        else
        {
            bHandled = Workshop->RenameTarget(Name, Error);
        }
    }
    else if (Intent == TEXT("Duplicate"))
    {
        FString CopyName;
        bHandled = Workshop->DuplicateTarget(CopyName, Error);
        bRefocus = bHandled;
    }
    else if (Intent == TEXT("DeleteDesign"))
    {
        bHandled = Workshop->DeleteTarget(Workshop->GetTargetKind(), Value, Error);
        bRefocus = bHandled;
    }
    else if (Intent == TEXT("StructuralMaterial"))
    {
        bHandled = Workshop->SetPendingMaterial(Value);
    }
    else if (Intent == TEXT("Part"))
    {
        bHandled = Workshop->SetPendingPart(Value, Error);
    }
    else if (Intent == TEXT("SelectAll"))
    {
        bHandled = !Stage->IsRevealingDesign() && Workshop->SelectAll();
        if (!bHandled)
        {
            Error = BTB_LABEL("BuildPlayerController.OpenANonEmptyDesignFirst");
        }
    }
    else if (Intent == TEXT("Tool"))
    {
        Workshop->SetTool(static_cast<BTB::Build::EBuildTool>(FMath::Clamp(Index, 0, 3)));
    }
    else if (Intent == TEXT("Undo"))
    {
        bHandled = Workshop->Undo(Error);
    }
    else if (Intent == TEXT("Redo"))
    {
        bHandled = Workshop->Redo(Error);
    }
    else if (Intent == TEXT("Delete"))
    {
        bHandled = Workshop->DeleteSelected(Error);
    }
    else if (Intent == TEXT("Save"))
    {
        bHandled = Workshop->SaveCurrent(Error);
    }
    else if (Intent == TEXT("HangarResize"))
    {
        bHandled = Workshop->ResizeSelectedHangar(Index / 2, Index % 2 == 0 ? -2 : 2, Error);
    }
    else if (Intent == TEXT("HangarDoor"))
    {
        bHandled = Workshop->ToggleSelectedHangarEntrance(Error);
    }
    else if (Intent == TEXT("OutpostApply"))
    {
        FVector DeploymentCm;
        double Yaw = 0;
        double RangeCm = 0;
        bHandled = BuildWidget->ReadOutpostFields(DeploymentCm, Yaw, RangeCm, Error) &&
            Workshop->SaveOutpostDefender(Index, Value, DeploymentCm, Yaw, RangeCm, Error);
    }
    else if (Intent == TEXT("CopyOutpostExample"))
    {
        bHandled = Workshop->CopyOutpostBuildingExample(Value, Error);
        bRefocus = bHandled;
    }
    else if (Intent == TEXT("GenerateOutpost"))
    {
        bHandled = Workshop->GenerateOutpostForEnemy(Value, Error);
        bRefocus = bHandled;
    }
    else if (Intent == TEXT("OutpostRemove"))
    {
        bHandled = Workshop->RemoveOutpostDefender(Index, Error);
    }
    else if (Intent == TEXT("OutpostToggle"))
    {
        bHandled = Workshop->SetOutpostEnabled(!Workshop->GetSession().IsOutpostEnabled(), Error);
    }
    else if (Intent == TEXT("ToggleDebug"))
    {
        Stage->SetDebugDrawEnabled(Index != 0);
    }
    else if (Intent == TEXT("Exit"))
    {
        Mode->ReturnToWorkshopEntry();
        return;
    }
    else
    {
        bHandled = false;
        Error = FString::Printf(TEXT("Unknown workshop intent: %s"), *Intent.ToString());
    }

    if (!bHandled)
    {
        ShowError(Error.IsEmpty() ? BTB_LABEL("BuildPlayerController.ThatWorkshopActionFailed") : Error);
        return;
    }
    if (bRefocus)
    {
        FocusCamera();
    }
    if (bReveal && GetPawn())
    {
        Stage->BeginDesignReveal(*GetPawn());
        const int32 Count = Workshop->GetSession().GetBlockCount();
        if (!Stage->IsRevealingDesign() || Count < Stage->GetMinimumOrbitBlocks())
        {
            Stage->FocusCameraOnConstruct(GetPawn());
        }
    }
    if (BuildWidget)
    {
        if (GenerationToast.IsEmpty()) { BuildWidget->ClearToast(); }
        else { BuildWidget->SetToast(GenerationToast, false); }
        BuildWidget->Refresh();
    }
}

void ABTBBuildPlayerController::FocusCamera()
{
    if (bNavigating || (BuildWidget && BuildWidget->IsTextInputFocused()))
    {
        return;
    }
    if (ABTBBuildStage* Stage = GetStage())
    {
        const bool bWasRevealing = Stage->IsRevealingDesign();
        Stage->FinishDesignReveal();
        if (bWasRevealing && BuildWidget)
        {
            BuildWidget->RefreshStats();
        }
        if (const ABTBBuildGameMode* Mode = GetBuildMode(); Mode && Mode->GetWorkshop())
        {
            if (const BTB::Build::FPlacedBlock* Block = Mode->GetWorkshop()->GetSelectedBlock(); Block && GetPawn())
            {
                const FVector Look = GetControlRotation().Vector();
                GetPawn()->SetActorLocation(Block->CenterCm - Look * 500.0);
                return;
            }
        }
        Stage->FocusCameraOnConstruct(GetPawn());
    }
    const FRotator Current = GetControlRotation();
    CameraYaw = Current.Yaw;
    CameraPitch = Current.Pitch;
}

void ABTBBuildPlayerController::ShowError(const FString& Error)
{
    UE_LOG(LogBTBBuildInput, Warning, TEXT("Workshop: %s"), *Error);
    if (BuildWidget)
    {
        BuildWidget->SetToast(Error, true);
    }
}

bool ABTBBuildPlayerController::GetCursorRay(FVector& OutOrigin, FVector& OutDirection) const
{
    return DeprojectMousePositionToWorld(OutOrigin, OutDirection) && !OutDirection.IsNearlyZero();
}

FVector ABTBBuildPlayerController::NearestWorldAxis(float YawDegrees)
{
    const FVector Forward = FRotationMatrix(FRotator(0.0f, YawDegrees, 0.0f)).GetUnitAxis(EAxis::X);
    if (FMath::Abs(Forward.X) >= FMath::Abs(Forward.Y))
    {
        return FVector(Forward.X >= 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f);
    }
    return FVector(0.0f, Forward.Y >= 0.0f ? 1.0f : -1.0f, 0.0f);
}
