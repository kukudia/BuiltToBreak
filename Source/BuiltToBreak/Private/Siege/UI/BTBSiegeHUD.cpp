// Draws the production exploration HUD and the siege deployment and wave feedback.
#include "Siege/UI/BTBSiegeHUD.h"
#include "UI/BTBPrompt.h"
#include "Siege/UI/BTBSiegeHudAnimation.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBTypography.h"
#include "UI/BTBUIStyle.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Rendering/SlateRenderer.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/BTBSalvageSession.h"
#include "Siege/BTBSiegeGameMode.h"
#include "Siege/BTBSiegeStage.h"
#include "Siege/BTBStructureActor.h"
#include "Sim/BTBVehicle.h"
#include "World/BTBWorldStage.h"

namespace
{
const FName StartWaveBox(TEXT("SiegeStartWave"));
const FName RepairBaseBox(TEXT("SiegeRepairBase"));
const FName ConfirmPreviewBox(TEXT("SiegeConfirmPreview"));
const FName CancelPreviewBox(TEXT("SiegeCancelPreview"));
const FName PropulsionBox(TEXT("SiegePropulsion"));
const FName PropulsionPageBox(TEXT("SiegePropulsionPage"));
struct FPropulsionTab
{
    BTB::Flight::EThrusterKind Kind;
    const TCHAR* Label;
};
constexpr FPropulsionTab PropulsionTabs[] = {
    {BTB::Flight::EThrusterKind::Hover, TEXT("Hover")},
    {BTB::Flight::EThrusterKind::Main, TEXT("Main")},
    {BTB::Flight::EThrusterKind::Universal, TEXT("Universal")},
};
const FName DiagnosticsBox(TEXT("SiegeDiagnostics"));
const FName DiagnosticsTeamBox(TEXT("SiegeDiagnosticsTeam"));
const FName DiagnosticsClearBox(TEXT("SiegeDiagnosticsClear"));
const FName SpectatorNextBox(TEXT("SiegeSpectatorNext"));
const FName RestartSiegeBox(TEXT("SiegeRestart"));
const FName LeaveSiegeBox(TEXT("SiegeLeave"));
const FName DesignPrevBox(TEXT("SiegeDesignPrev"));
const FName DesignNextBox(TEXT("SiegeDesignNext"));
constexpr int32 DeployDesignsPerPage = 6;

FName DesignOptionBox(int32 Row)
{
    return FName(TEXT("SiegeDesignOption"), Row + 1);
}

FName BayRepairBox(int32 Slot)
{
    return FName(TEXT("SiegeBayRepair"), Slot + 1);
}

FName BayUndeployBox(int32 Slot)
{
    return FName(TEXT("SiegeBayUndeploy"), Slot + 1);
}

FName SceneBayBox(int32 Slot)
{
    return FName(TEXT("SiegeSceneBay"), Slot + 1);
}


}

void ABTBSiegeHUD::TogglePropulsion()
{
    bPropulsionOpen = !bPropulsionOpen;
    bDiagnosticsOpen = false;
    NextPropulsionSample = 0.0;
}

void ABTBSiegeHUD::ToggleDiagnostics()
{
    bDiagnosticsOpen = !bDiagnosticsOpen;
    bPropulsionOpen = false;
}

void ABTBSiegeHUD::CloseTools()
{
    bPropulsionOpen = false;
    bDiagnosticsOpen = false;
}

void ABTBSiegeHUD::DrawCommandButton(FName Name, const FString& Label, const FVector2D& Position, float Width,
    bool bEnabled, const FString& Detail, FLinearColor Fill, int32 Priority)
{
    const float Height = Detail.IsEmpty() ? 26.0f : 41.0f;
    // Use the same viewport-relative hit list that dispatches clicks, including DPI and view offsets.
    const bool bHovered = PlayerOwner && PlayerOwner->bShowMouseCursor &&
        HitBoxesOver.Contains(Name);
    const auto& Theme = UBTBUISettings::Get();
    if (bEnabled)
    {
        const FLinearColor Edge = bHovered ? Theme.AccentColor : Theme.MutedColor.CopyWithNewOpacity(0.45f);
        DrawRect(FLinearColor(0.024f, 0.057f, 0.083f, 0.64f), Position.X, Position.Y, Width, Height);
        DrawRect(Edge, Position.X, Position.Y, Width, 1);
        DrawRect(Edge, Position.X, Position.Y + Height - 1, Width, 1);
        DrawRect(Edge, Position.X, Position.Y, 1, Height);
        DrawRect(Edge, Position.X + Width - 1, Position.Y, 1, Height);
    }
    if (bEnabled && bHovered)
    {
        DrawRect(Theme.AccentColor.CopyWithNewOpacity(0.16f), Position.X, Position.Y, Width, Height);
        DrawRect(Theme.AccentColor, Position.X, Position.Y + 4, 2, Height - 8);
    }
    BTB::Prompt::Draw(*this, Label, bEnabled ? Theme.TextColor : Theme.MutedColor * 0.6f,
        Position.X + 8.0f, Position.Y + 5.0f, GEngine->GetSmallFont(), 1.1f, Width - 16);
    if (!Detail.IsEmpty())
    {
        DrawText(Detail, FLinearColor(0.62f, 0.79f, 0.87f), Position.X + 8.0f, Position.Y + 21.0f,
            GEngine->GetSmallFont(), 1.0f);
    }
    if (bEnabled)
    {
        AddHitBox(Position, FVector2D(Width, Height), Name, true, Priority);
    }
}

void ABTBSiegeHUD::DrawHangarMarkers(const ABTBSiegeStage& Stage, float PanelRight, float PanelBottom)
{
    if (!Stage.GetMatch().CanRefit() || Stage.GetPreviewHangar() != INDEX_NONE ||
        !PlayerOwner || !PlayerOwner->bShowMouseCursor)
    {
        return;
    }
    const FVector2D Size(98.0, 26.0);
    const FBox2D Panel(FVector2D::ZeroVector, FVector2D(PanelRight, PanelBottom));
    TArray<FBox2D, TInlineAllocator<6>> Used;
    for (int32 Slot = 0; Slot < Stage.GetHangarCount(); ++Slot)
    {
        FVector Anchor;
        bool bOccupied = false;
        FVector2D Screen;
        if (!Stage.TryGetHangarMarker(Slot, Anchor, bOccupied) ||
            !PlayerOwner->ProjectWorldLocationToScreen(Anchor, Screen, true))
        {
            continue;
        }
        if (Screen.X < 0.0 || Screen.Y < 0.0 || Screen.X > Canvas->ClipX || Screen.Y > Canvas->ClipY)
        {
            continue;
        }
        FVector2D Position(FMath::Clamp(Screen.X - Size.X * 0.5, 0.0, FMath::Max(0.0, Canvas->ClipX - Size.X)),
            FMath::Clamp(Screen.Y - Size.Y * 0.5, 0.0, FMath::Max(0.0, Canvas->ClipY - Size.Y)));
        FBox2D Rect(Position, Position + Size);
        if (Panel.Intersect(Rect))
        {
            Position.X = PanelRight + 8.0;
            Rect = FBox2D(Position, Position + Size);
        }
        while (Used.ContainsByPredicate([&Rect](const FBox2D& Entry) { return Entry.Intersect(Rect); }))
        {
            Position.Y += Size.Y + 4.0;
            Rect = FBox2D(Position, Position + Size);
        }
        if (Rect.Max.X > Canvas->ClipX || Rect.Max.Y > Canvas->ClipY)
        {
            continue;
        }
        Used.Add(Rect);
        if (!Rect.IsInside(Screen))
        {
            DrawLine(Screen.X, Screen.Y, Position.X + Size.X * 0.5, Position.Y + Size.Y * 0.5,
                FLinearColor(0.29f, 0.65f, 0.76f), 1.0f);
        }
        DrawCommandButton(SceneBayBox(Slot), FString::Printf(TEXT("%s %d"), bOccupied ? BTB_LABEL("SiegeHUD.Manage") : BTB_LABEL("SiegeHUD.Deploy"),
            Slot + 1), Position, Size.X, true, FString(),
            bOccupied ? FLinearColor(0.44f, 0.21f, 0.055f, 0.98f) : FLinearColor(0.035f, 0.30f, 0.32f, 0.98f));
    }
}

bool ABTBSiegeHUD::UpdateScenePointerBlocked(bool bDown, bool bJustPressed)
{
    if (!bDown && !bJustPressed)
    {
        bPointerConsumed = false;
    }
    return bPointerConsumed;
}

void ABTBSiegeHUD::NotifyHitBoxClick(FName BoxName)
{
    bPointerConsumed = true;
    if (BoxName == TEXT("ExplorationRespawn"))
    {
        if (auto* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>())
        {
            Mode->RestartExploration();
        }
        return;
    }
    Super::NotifyHitBoxClick(BoxName);
    auto* Mode = GetWorld()->GetAuthGameMode<ABTBSiegeGameMode>();
    auto* WorldMode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>();
    ABTBSiegeStage* Stage = Mode ? Mode->GetStage() : WorldMode ? WorldMode->GetSiegeStage() : nullptr;
    if (!Stage && WorldMode && IsValid(WorldMode->GetPlayerVehicle()) && !WorldMode->IsExplorationLost())
    {
        if (HandleDiagnosticsClick(BoxName))
        {
            return;
        }
        HandlePropulsionClick(BoxName);
        return;
    }
    if (!IsValid(Stage) || !Stage->IsStageReady())
    {
        return;
    }
    if (Stage->GetMatch().GetPhase() == BTB::Siege::EPhase::Defeat)
    {
        if (BoxName == RestartSiegeBox)
        {
            if (WorldMode)
            {
                WorldMode->RestartSiege();
            }
            else
            {
                UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
            }
        }
        else if (BoxName == LeaveSiegeBox && WorldMode)
        {
            WorldMode->ReturnToMenu();
        }
        return;
    }
    if (HandlePropulsionClick(BoxName))
    {
        return;
    }
    if (HandleDiagnosticsClick(BoxName))
    {
        return;
    }
    if (Stage->GetPreviewHangar() != INDEX_NONE)
    {
        const int32 Count = Stage->GetDefenderOptionCount();
        const int32 Pages = FMath::Max(1, FMath::DivideAndRoundUp(Count, DeployDesignsPerPage));
        PreviewDesignPage = FMath::Clamp(PreviewDesignPage, 0, Pages - 1);
        if (BoxName == DesignPrevBox)
        {
            PreviewDesignPage = (PreviewDesignPage + Pages - 1) % Pages;
            return;
        }
        if (BoxName == DesignNextBox)
        {
            PreviewDesignPage = (PreviewDesignPage + 1) % Pages;
            return;
        }
        for (int32 Row = 0; Row < DeployDesignsPerPage; ++Row)
        {
            if (BoxName != DesignOptionBox(Row))
            {
                continue;
            }
            const int32 Index = PreviewDesignPage * DeployDesignsPerPage + Row;
            if (!Stage->DefenderOptionFits(Stage->GetPreviewHangar(), Index) ||
                (Stage->HasSelectedHangarPreview() && Stage->GetHangarDesignIndex(Stage->GetPreviewHangar()) == Index))
            {
                return;
            }
            FString DesignStatus;
            Stage->ChooseHangarDesign(Index, DesignStatus);
            if (Mode)
            {
                Mode->SetCommandStatus(DesignStatus);
            }
            else if (WorldMode)
            {
                WorldMode->SetCommandStatus(DesignStatus);
            }
            return;
        }
    }
    if (BoxName == SpectatorNextBox && PlayerOwner)
    {
        Stage->CycleSpectatorTarget(*PlayerOwner);
        return;
    }

    FString Status;
    if (BoxName == StartWaveBox)
    {
        Stage->BeginWave(Status);
    }
    else if (BoxName == RepairBaseBox)
    {
        Stage->RepairBase(Status);
    }
    else if (BoxName == ConfirmPreviewBox)
    {
        Stage->ConfirmHangarPreview(Status);
    }
    else if (BoxName == CancelPreviewBox)
    {
        Stage->CancelHangarPreview();
        ResetShipPicker(*Stage, INDEX_NONE);
    }
    else
    {
        int32 Slot = 0;
        while (Slot < Stage->GetHangarCount() &&
            BoxName != BayRepairBox(Slot) &&
            BoxName != BayUndeployBox(Slot) && BoxName != SceneBayBox(Slot))
        {
            ++Slot;
        }
        if (Slot == Stage->GetHangarCount())
        {
            return;
        }
        if (BoxName == BayRepairBox(Slot))
        {
            Stage->RepairDefender(Slot, Status);
        }
        else if (BoxName == BayUndeployBox(Slot))
        {
            Stage->UndeployDefender(Slot, Status);
        }
        else
        {
            if (Stage->PreviewHangarDesign(Slot, Status))
            {
                ResetShipPicker(*Stage, Slot);
            }
        }
    }
    if (Mode)
    {
        Mode->SetCommandStatus(Status);
    }
    else
    {
        WorldMode->SetCommandStatus(Status);
    }
}

bool ABTBSiegeHUD::HandlePropulsionClick(FName BoxName)
{
    if (BoxName == PropulsionBox)
    {
        TogglePropulsion();
        return true;
    }
    if (!bPropulsionOpen)
    {
        return false;
    }
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(PropulsionTabs); ++Index)
    {
        if (BoxName == FName(TEXT("SiegePropulsionTab"), Index + 1))
        {
            PropulsionTab = Index;
            PropulsionPage = 0;
            return true;
        }
    }
    if (BoxName == PropulsionPageBox)
    {
        ++PropulsionPage;
        return true;
    }
    return false;
}

bool ABTBSiegeHUD::HandleDiagnosticsClick(FName BoxName)
{
    if (BoxName == DiagnosticsBox)
    {
        ToggleDiagnostics();
        return true;
    }
    if (!bDiagnosticsOpen)
    {
        return false;
    }
    if (HandleStructureClick(BoxName))
    {
        return true;
    }
    if (BoxName == DiagnosticsTeamBox)
    {
        DiagnosticTeam = static_cast<EDiagnosticTeam>((static_cast<int32>(DiagnosticTeam) + 1) % 3);
        return true;
    }
    if (BoxName == DiagnosticsClearBox)
    {
        for (bool& bEnabled : DiagnosticFlags)
        {
            bEnabled = false;
        }
        return true;
    }
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(DiagnosticFlags); ++Index)
    {
        if (BoxName == FName(TEXT("SiegeDiagnosticFlag"), Index + 1))
        {
            DiagnosticFlags[Index] = !DiagnosticFlags[Index];
            return true;
        }
    }
    return false;
}

void ABTBSiegeHUD::DrawLootBeacons(TConstArrayView<TObjectPtr<ABTBLootDrop>> Drops,
    float PanelRight, float PanelBottom)
{
    if (!PlayerOwner || Drops.IsEmpty())
    {
        return;
    }
    FVector Eye;
    FRotator ViewRotation;
    PlayerOwner->GetPlayerViewPoint(Eye, ViewRotation);
    TArray<FBox2D, TInlineAllocator<32>> LabelBounds;
    for (const ABTBLootDrop* Drop : Drops)
    {
        if (!IsValid(Drop) || Drop->IsConsumed() || Drop->IsCarried())
        {
            continue;
        }
        const FVector Anchor = Drop->GetActorLocation() + FVector(0.0, 0.0, 35.0);
        FVector2D Screen;
        if (!PlayerOwner->ProjectWorldLocationToScreen(Anchor, Screen, true) ||
            Screen.X < 8 || Screen.X > Canvas->SizeX - 8 || Screen.Y < 24 || Screen.Y > Canvas->SizeY - 10 ||
            (Screen.X < PanelRight + 16 && Screen.Y < PanelBottom + 24))
        {
            continue;
        }
        FHitResult Hit;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBLootOcclusion), false, Drop);
        if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Anchor, ECC_Visibility, Query))
        {
            continue;
        }

        const FLinearColor Color = Drop->GetBeaconColor();
        const float Glow = Drop->GetBeaconFlash();
        const float Radius = 4.0f + 7.0f * Glow;
        DrawLine(Screen.X, Screen.Y - Radius, Screen.X, Screen.Y + Radius, Color, 2.0f);
        DrawLine(Screen.X - Radius, Screen.Y, Screen.X + Radius, Screen.Y, Color, 2.0f);
        if (Drop->GetItem().Kind == BTB::Salvage::ECargoKind::Coins)
        {
            continue;
        }
        float Width = 0.0f;
        float Height = 0.0f;
        UFont* Font = GEngine->GetSmallFont();
        GetTextSize(Drop->GetLabel(), Width, Height, Font);
        const float X = FMath::Clamp(static_cast<float>(Screen.X) - Width * 0.5f, 3.0f,
            FMath::Max(3.0f, Canvas->SizeX - Width - 3.0f));
        const float AnchorY = Screen.Y - Radius - Height - 3.0f;
        // Keep the beacon on the drop. Stack crowded labels upward, and keep just the
        // beacon when there is no room near the drop for another readable label.
        for (int32 Row = 0; Row < 4; ++Row)
        {
            const float Y = AnchorY - Row * (Height + 6.0f);
            if (Y < 4.0f || (X < PanelRight + 4 && Y < PanelBottom + 3.0f))
            {
                break;
            }
            const FBox2D Bounds(FVector2D(X - 4, Y - 3), FVector2D(X + Width + 4, Y + Height + 3));
            if (LabelBounds.ContainsByPredicate([&Bounds](const FBox2D& Placed) { return Bounds.Intersect(Placed); }))
            {
                continue;
            }
            LabelBounds.Add(Bounds);
            if (Row > 0)
            {
                DrawLine(Screen.X, Screen.Y - Radius, X + Width * 0.5f, Y + Height + 2, Color, 1.0f);
            }
            DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.90f), X - 3, Y - 2, Width + 6, Height + 4);
            DrawText(Drop->GetLabel(), Color, X, Y, Font);
            break;
        }
    }
}

FBox2D ABTBSiegeHUD::DrawCombatFeed(TConstArrayView<FBTBCombatNotice> Notices, float Top)
{
    constexpr float Width = 284.0f;
    constexpr float Pitch = 46.0f;
    const float Left = Canvas->SizeX - Width - 24;
    if (Canvas->SizeX < Width + 48.0f)
    {
        return FBox2D(ForceInit);
    }
    const double Now = GetWorld()->GetRealTimeSeconds();
    int32 Row = 0;
    for (const auto& Notice : Notices)
    {
        const double Age = Now - Notice.ShownAt;
        if (Age >= 5.0)
        {
            break;
        }
        const float Y = Top + Row * Pitch;
        if (Y + Pitch > Canvas->SizeY)
        {
            break;
        }
        const float Opacity = FMath::Clamp(FMath::Min((Age + 0.03) * 10.0, (5.0 - Age) * 3.0), 0.0, 1.0);
        DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, Opacity * 0.9f), Left, Y, Width, Pitch - 4);
        const FString Title = Notice.Killer.IsEmpty()
            ? Notice.Victim.Left(22) + BTB_LABEL("SiegeHUD.Destroyed")
            : Notice.Killer.Left(16) + TEXT("  >  ") + Notice.Victim.Left(22);
        DrawText(Title, FLinearColor(0.85f, 0.93f, 1.0f, Opacity),
            Left + 10, Y + 5, GEngine->GetSmallFont());
        DrawText(Notice.Reward >= 0 ? FString::Format(BTB_LABEL("SiegeHUD.EnemyDownPending"), {FString::Printf(TEXT("%d"), Notice.Reward)})
            : BTB_LABEL("SiegeHUD.Destroyed.2"),
            FLinearColor(0.48f, 0.86f, 1.0f, Opacity), Left + 10, Y + 23, GEngine->GetSmallFont());
        ++Row;
    }
    return Row > 0 ? FBox2D(FVector2D(Left, Top), FVector2D(Left + Width, Top + Row * Pitch)) : FBox2D(ForceInit);
}

void ABTBSiegeHUD::DrawNameplates(const ABTBSiegeStage* Siege, const ABTBWorldStage* Exploration,
    float PanelRight, float PanelBottom)
{
    if (!PlayerOwner)
    {
        return;
    }
    FVector Eye;
    FRotator View;
    PlayerOwner->GetPlayerViewPoint(Eye, View);
    constexpr double RangeSq = FMath::Square(22000.0);
    // The siege overview is farther out than the combat range for ship nameplates.
    constexpr double BaseRangeSq = FMath::Square(100000.0);
    const double Now = GetWorld()->GetRealTimeSeconds();
    const auto* Focus = Siege ? Siege->GetSpectatorShip() : nullptr;
    const AActor* StageOwner = Siege ? static_cast<const AActor*>(Siege) : Exploration;
    if (NameplateStage.Get() != StageOwner)
    {
        NameplateStage = StageOwner;
        Nameplates.Reset();
        ThreatDistanceSamples.Reset();
        PartStatusVisibility.Reset();
        NextNameplateSample = 0.0;
    }
    if (Now >= NextNameplateSample)
    {
        NextNameplateSample = Now + 0.1;
        TArray<FBTBNameplateTarget> Targets;
        TArray<FBTBStructureNameplateTarget> Structures;
        if (Siege)
        {
            Siege->GatherNameplateTargets(Targets);
            Siege->GatherStructureNameplateTargets(Structures);
        }
        else
        {
            Exploration->GatherNameplateTargets(Targets);
            Exploration->GatherStructureNameplateTargets(Structures);
        }
        Targets.Sort([&Eye, Focus](const auto& A, const auto& B)
        {
            if (A.Ship == Focus || B.Ship == Focus)
            {
                return A.Ship == Focus && B.Ship != Focus;
            }
            return FVector::DistSquared(Eye, A.Ship->GetActorLocation()) <
                FVector::DistSquared(Eye, B.Ship->GetActorLocation());
        });
        auto Previous = MoveTemp(Nameplates);
        Nameplates.Reset();
        const auto AddPlate = [&](const AActor& Actor, const FVector& Anchor) -> FNameplate&
        {
            const FNameplate* Old = Previous.FindByPredicate(
                [&Actor](const auto& Entry) { return Entry.Actor.Get() == &Actor; });
            FNameplate& Plate = Nameplates.AddDefaulted_GetRef();
            if (Old)
            {
                Plate = *Old;
            }
            Plate.bTracked = true;
            Plate.Actor = &Actor;
            Plate.Anchor = Anchor;
            return Plate;
        };
        // Reserve placement for nearby structures so a fleet cannot crowd out the objective.
        Structures.Sort([&Eye](const auto& A, const auto& B)
        {
            return FVector::DistSquared(Eye, A.Structure->GetActorLocation()) <
                FVector::DistSquared(Eye, B.Structure->GetActorLocation());
        });
        for (const auto& Target : Structures)
        {
            if (Nameplates.Num() >= 8)
            {
                break;
            }
            // Destroyed and detached modules have no collision on the parent structure.
            const FBox Bounds = Target.Structure->GetLiveBounds();
            if (!Bounds.IsValid)
            {
                continue;
            }
            const FVector Center = Bounds.GetCenter();
            const FVector Anchor(Center.X, Center.Y, Bounds.Max.Z + 150.0);
            const bool bBase = Target.Kind == EBTBStructureMarker::Base;
            if (FVector::DistSquared(Eye, Anchor) > (bBase ? BaseRangeSq : RangeSq))
            {
                continue;
            }
            auto& Plate = AddPlate(*Target.Structure, Anchor);
            Plate.StructureMarker = Target.Kind;
            Plate.Title = Target.Name.IsEmpty() ? (bBase ? BTB_LABEL("SiegeHUD.Base") : BTB_LABEL("SiegeHUD.Building")) : Target.Name.Left(20);
            Plate.Accent = bBase ? FLinearColor(0.40f, 0.86f, 1.0f) : FLinearColor(1.0f, 0.76f, 0.35f);
        }
        for (const auto& Target : Targets)
        {
            if (Nameplates.Num() >= 24)
            {
                break;
            }
            const auto& Ship = *Target.Ship;
            const FVector Anchor = Ship.GetCockpitLocation() + FVector(0, 0, 300);
            if (FVector::DistSquared(Eye, Anchor) > RangeSq)
            {
                continue;
            }
            FNameplate& Plate = AddPlate(Ship, Anchor);
            const auto& Damage = Ship.GetDamageModel();
            const bool bNew = Plate.MaxHealth <= 0.0f;
            const float PreviousHealth = Plate.Health;
            const TCHAR* Team = Target.bFriendly ? BTB_LABEL("SiegeHUD.Ally") : Target.bElite ? BTB_LABEL("SiegeHUD.Elite") : BTB_LABEL("SiegeHUD.Hostile");
            Plate.Title = FString::Printf(TEXT("%s / %s"), Team, *Target.Name.Left(18));
            Plate.Accent = Target.bFriendly ? FLinearColor(0.40f, 0.86f, 1.0f) : Target.bElite
                ? FLinearColor(1.0f, 0.76f, 0.35f) : FLinearColor(1.0f, 0.47f, 0.38f);
            Plate.Health = Damage.GetTotalDurability();
            Plate.MaxHealth = FMath::Max(Damage.GetTotalMaxDurability(), Plate.MaxHealth);
            Plate.Core = Damage.GetDurability(Ship.GetAssembly().CockpitPartIndex);
            Plate.MaxCore = Damage.GetMaxDurability(Ship.GetAssembly().CockpitPartIndex);
            if (bNew)
            {
                Plate.Trail = Plate.Health;
            }
            if (bNew || Plate.Health < PreviousHealth)
            {
                Plate.DamageAt = Now;
            }
        }
        // Keep the last projection briefly when a target streams out or is destroyed.
        for (auto& Old : Previous)
        {
            if (Old.Alpha > 0.0f && Nameplates.Num() < 24 &&
                !Nameplates.ContainsByPredicate([&Old](const auto& Plate) { return Plate.Actor == Old.Actor; }))
            {
                Old.bTracked = false;
                Nameplates.Add(MoveTemp(Old));
            }
        }
    }

    constexpr float Width = 174;
    const float ViewWidth = Canvas->SizeX;
    const FBox2D Commands(FVector2D(24, 24), FVector2D(PanelRight, PanelBottom));
    const FVector2D ObserverOrigin = ViewWidth > 880 ? FVector2D(ViewWidth - 308, 24) : FVector2D(24, 340);
    const FBox2D Feed = Siege ? DrawCombatFeed(Siege->GetCombatNotices(), ViewWidth > 880 ? 264.0f : 588.0f) :
        Exploration ? DrawCombatFeed(Exploration->GetCombatNotices(),
            ViewWidth - 308 < PanelRight + 16 ? PanelBottom + 12 : 76.0f) : FBox2D(ForceInit);
    const FBox2D Observer = Siege
        ? FBox2D(ObserverOrigin, FVector2D(ObserverOrigin.X + 284, ObserverOrigin.Y + 238)) : FBox2D(ForceInit);
    TArray<FBox2D, TInlineAllocator<24>> Placed;
    TArray<const ABTBVehicle*, TInlineAllocator<24>> VisibleShipNameplates;
    for (auto& Plate : Nameplates)
    {
        const auto* Actor = Plate.Actor.Get();
        const auto* Ship = Cast<ABTBVehicle>(Actor);
        const bool bLive = Plate.bTracked && Actor && !Actor->IsHidden() && (!Ship || !Ship->IsCockpitDestroyed());
        if (bLive)
        {
            if (Ship)
            {
                Plate.Anchor = Ship->GetCockpitLocation() + FVector(0, 0, 300);
            }
            if (Now >= Plate.NextOcclusionAt)
            {
                FCollisionQueryParams Query(SCENE_QUERY_STAT(CombatNameplate), false, Actor);
                Query.AddIgnoredActor(PlayerOwner->GetViewTarget());
                Plate.bOccluded = GetWorld()->LineTraceTestByChannel(Eye, Plate.Anchor, ECC_Visibility, Query);
                Plate.NextOcclusionAt = Now + 0.15;
            }
        }
        const FVector Anchor = Plate.Anchor;
        const double PlateRangeSq = Plate.StructureMarker == EBTBStructureMarker::Base ? BaseRangeSq : RangeSq;
        const bool bVisible = bLive && !Plate.bOccluded && FVector::DistSquared(Eye, Anchor) <= PlateRangeSq;
        const float Delta = GetWorld()->GetDeltaSeconds();
        Plate.Alpha = FMath::FInterpConstantTo(Plate.Alpha, bVisible ? 1.0f : 0.0f,
            Delta, bVisible ? 1.0f / 0.18f : 1.0f / 0.3f);
        if (Plate.Alpha <= 0.0f)
        {
            continue;
        }
        FVector2D Screen;
        if (!PlayerOwner->ProjectWorldLocationToScreen(Anchor, Screen, true))
        {
            continue;
        }
        const float Height = Plate.StructureMarker.IsSet() ? 24.0f : 45.0f;
        const float X = Screen.X - Width * 0.5f;
        const float Y = Screen.Y - Height;
        const FBox2D Bounds(FVector2D(X, Y), FVector2D(X + Width, Y + Height));
        if (X < 4 || Y < 4 || Bounds.Max.X > ViewWidth - 4 || Bounds.Max.Y > Canvas->SizeY - 4 ||
            Bounds.Intersect(Commands) || (Observer.bIsValid && Bounds.Intersect(Observer)) ||
            (Feed.bIsValid && Bounds.Intersect(Feed)) ||
            Placed.ContainsByPredicate([&Bounds](const auto& Other) { return Bounds.Intersect(Other); }))
        {
            continue;
        }
        Placed.Add(Bounds);
        if (Plate.StructureMarker.IsSet())
        {
            const FLinearColor Tint = Plate.Accent.CopyWithNewOpacity(Plate.Alpha);
            DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.88f * Plate.Alpha), X, Y, Width, Height);
            const auto Line = [this, X, Y, Tint](float X1, float Y1, float X2, float Y2)
            {
                DrawLine(X + X1, Y + Y1, X + X2, Y + Y2, Tint, 2.0f);
            };
            if (Plate.StructureMarker.GetValue() == EBTBStructureMarker::Base)
            {
                Line(6, 7, 20, 7);
                Line(6, 7, 7, 14);
                Line(20, 7, 19, 14);
                Line(7, 14, 13, 19);
                Line(19, 14, 13, 19);
            }
            else
            {
                Line(6, 12, 13, 6);
                Line(13, 6, 20, 12);
                Line(8, 11, 8, 18);
                Line(18, 11, 18, 18);
                Line(8, 18, 18, 18);
            }
            DrawText(Plate.Title, Tint, X + 28, Y + 5, GEngine->GetSmallFont());
            continue;
        }
        if (Ship && bLive && !Plate.bOccluded)
        {
            VisibleShipNameplates.Add(Ship);
        }
        const bool bDetailed = (Ship && Ship == Focus) || FVector::DistSquared(Eye, Anchor) < FMath::Square(8000.0);
        Plate.Trail = FMath::Max(Plate.Health, Plate.Trail);
        if (Now - Plate.DamageAt > 0.15)
        {
            Plate.Trail = FMath::FInterpConstantTo(Plate.Trail, Plate.Health, GetWorld()->GetDeltaSeconds(),
                Plate.MaxHealth / 0.35f);
        }
        DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.88f * Plate.Alpha), X, Y, Width, Height);
        DrawText(Plate.Title, Plate.Accent.CopyWithNewOpacity(Plate.Alpha), X + 5, Y + 2, GEngine->GetSmallFont());
        const auto DrawBar = [this, X, Alpha = Plate.Alpha](float Top, float Value, float Maximum, FLinearColor Color)
        {
            if (Maximum > 0 && Value > 0)
            {
                DrawRect(Color.CopyWithNewOpacity(Alpha), X + 5, Top,
                    (Width - 10) * FMath::Clamp(Value / Maximum, 0.0f, 1.0f), 2);
            }
        };
        DrawBar(Y + 26, Plate.Trail, Plate.MaxHealth, FLinearColor(0.93f, 0.68f, 0.32f));
        DrawBar(Y + 26, Plate.Health, Plate.MaxHealth, Plate.Accent);
        DrawBar(Y + 42, Plate.Core, Plate.MaxCore, Plate.Accent);
        if (bDetailed)
        {
            DrawText(FString::Printf(TEXT("%.0f / %.0f"), Plate.Health, Plate.MaxHealth),
                FLinearColor::White.CopyWithNewOpacity(Plate.Alpha), X + 5, Y + 13, GEngine->GetSmallFont(), 0.86f);
        }
        const FString CoreLabel = bDetailed
            ? FString::Format(BTB_LABEL("SiegeHUD.Core"), {FString::Printf(TEXT("%.0f"), Plate.Core),
            FString::Printf(TEXT("%.0f"), Plate.MaxCore)}) : FString(BTB_LABEL("SiegeHUD.Core.2"));
        DrawText(CoreLabel, Plate.Accent.CopyWithNewOpacity(Plate.Alpha), X + 5, Y + 29, GEngine->GetSmallFont(), 0.86f);
    }
    if (Siege)
    {
        Placed.Append({Commands, Observer, Feed});
        DrawThreatMarkers(*Siege, VisibleShipNameplates, Placed);
    }
    DrawStructurePartStatus(Siege, Exploration, Eye);
}

void ABTBSiegeHUD::DrawToolButtons(const ABTBSiegeStage& Stage)
{
    const bool bWide = Canvas->SizeX > 880;
    const float X = FMath::Max(0.0f, Canvas->SizeX - 308.0f);
    const float RequiredHeight = bDiagnosticsOpen ? 307.0f : 176.0f;
    const float Y = FMath::Clamp(bWide ? 232.0f : 548.0f, 24.0f,
        FMath::Max(24.0f, Canvas->SizeY - RequiredHeight));
    DrawCommandButton(PropulsionBox, bPropulsionOpen ? BTB_LABEL("SiegeHUD.CloseF1") : BTB_LABEL("SiegeHUD.PropulsionF1"),
        FVector2D(X, Y), 140, true);
    DrawCommandButton(DiagnosticsBox, bDiagnosticsOpen ? BTB_LABEL("SiegeHUD.CloseF2") : BTB_LABEL("SiegeHUD.DiagnosticsF2"),
        FVector2D(X + 144, Y), 140, true);
    if (bPropulsionOpen)
    {
        const ABTBVehicle* Ship = Stage.IsFreeSpectator() ? nullptr : Stage.GetSpectatorShip();
        DrawPropulsion(Ship, Stage.GetSpectatorShipName() + TEXT(" / ") + Stage.GetSpectatorControlLabel(),
            FVector2D(X, Y + 30));
    }
    else if (bDiagnosticsOpen)
    {
        DrawDiagnostics(FVector2D(X, Y + 30), 284.0f);
    }
}

void ABTBSiegeHUD::DrawDiagnostics(const FVector2D& Origin, float Width)
{
#if ENABLE_DRAW_DEBUG
    StructureOrigin = Origin;
    if (bStructurePage)
    {
        DrawStructurePage(Origin);
        return;
    }
#endif
    const TCHAR* Labels[] = {BTB_LABEL("SiegeHUD.PowerCoverage"), BTB_LABEL("SiegeHUD.PowerConnections"), BTB_LABEL("SiegeHUD.ConnectionStatus"),
        BTB_LABEL("SiegeHUD.ModuleDurability"), BTB_LABEL("SiegeHUD.PowerStatus"), BTB_LABEL("SiegeHUD.FlightTrajectoriesRoutes")};
    const TCHAR* Teams[] = {BTB_LABEL("SiegeHUD.AllTeams"), BTB_LABEL("SiegeHUD.Friendly"), BTB_LABEL("SiegeHUD.Hostile")};
    static_assert(UE_ARRAY_COUNT(Labels) == static_cast<int32>(EDiagnostic::Count));
    DrawRect(UBTBUISettings::Get().PanelColor, Origin.X, Origin.Y, Width, 262);
#if ENABLE_DRAW_DEBUG
    DrawCommandButton(TEXT("StructureTab"), BTB_LABEL("StructureHUD.Structure"), Origin + FVector2D(146, 2), 128, true);
#endif
    DrawText(BTB_LABEL("SiegeHUD.Diagnostics"), UBTBUISettings::Get().AccentColor, Origin.X + 10, Origin.Y + 9,
        GEngine->GetSmallFont());
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Labels); ++Index)
    {
        const FString Label = FString::Printf(TEXT("[%s]  %s"), DiagnosticFlags[Index] ? TEXT("x") : TEXT(" "), Labels[Index]);
        DrawCommandButton(FName(TEXT("SiegeDiagnosticFlag"), Index + 1), Label,
            Origin + FVector2D(10, 30 + 30 * Index), Width - 20, true);
    }
    DrawCommandButton(DiagnosticsTeamBox, Teams[static_cast<int32>(DiagnosticTeam)],
        Origin + FVector2D(10, 216), 142, true);
    DrawCommandButton(DiagnosticsClearBox, BTB_LABEL("SiegeHUD.AllOff"), Origin + FVector2D(156, 216), 118, true);
}

void ABTBSiegeHUD::DrawPropulsion(const ABTBVehicle* Ship, const FString& OwnerLabel, const FVector2D& Origin)
{
    if (PropulsionOwner.Get() != Ship)
    {
        PropulsionOwner = Ship;
        PropulsionPage = 0;
        NextPropulsionSample = 0.0;
    }
    const double Now = GetWorld()->GetRealTimeSeconds();
    if (Now >= NextPropulsionSample)
    {
        NextPropulsionSample = Now + 0.1;
        ThrusterReadings.Reset();
        if (Ship)
        {
            Ship->GatherThrusterReadings(ThrusterReadings);
        }
    }
    const float X = Origin.X;
    const float Top = Origin.Y;
    const float Remaining = Canvas->SizeY - Top - 24;
    constexpr float HeaderHeight = 60.0f;
    constexpr float RowHeight = 36.0f;
    constexpr float FooterHeight = 26.0f;
    if (Remaining < HeaderHeight + RowHeight + FooterHeight)
    {
        return;
    }
    DrawRect(UBTBUISettings::Get().PanelColor, X, Top, 284, Remaining);
    DrawText(Ship ? OwnerLabel.Left(34) : FString(BTB_LABEL("SiegeHUD.NoShipInFocus")),
        FLinearColor::White, X + 10, Top + 8, GEngine->GetSmallFont());
    if (!Ship)
    {
        BTB::Prompt::Draw(*this, BTB_LABEL("SiegeHUD.UseTabToSelectAShip"), FLinearColor::White, X + 10, Top + 29, GEngine->GetSmallFont());
        return;
    }
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(PropulsionTabs); ++Index)
    {
        DrawCommandButton(FName(TEXT("SiegePropulsionTab"), Index + 1), Index == 0 ? BTB_LABEL("SiegeHUD.Hover") : Index == 1 ? BTB_LABEL("SiegeHUD.Main") : BTB_LABEL("SiegeHUD.Universal"),
            FVector2D(X + 10 + Index * 88, Top + 29), 84, PropulsionTab != Index);
    }
    TArray<const FBTBThrusterReading*, TInlineAllocator<24>> Rows;
    for (const auto& Reading : ThrusterReadings)
    {
        if (Reading.Kind == PropulsionTabs[PropulsionTab].Kind)
        {
            Rows.Add(&Reading);
        }
    }
    if (Rows.IsEmpty())
    {
        DrawText(BTB_LABEL("SiegeHUD.NoThrustersInThisCategory"), FLinearColor::White, X + 10, Top + 68, GEngine->GetSmallFont());
        return;
    }
    const int32 PerPage = FMath::FloorToInt((Remaining - HeaderHeight - FooterHeight) / RowHeight);
    const int32 Pages = FMath::DivideAndRoundUp(Rows.Num(), PerPage);
    PropulsionPage %= Pages;
    for (int32 Index = 0; Index < PerPage && Index + PropulsionPage * PerPage < Rows.Num(); ++Index)
    {
        const auto& Row = *Rows[Index + PropulsionPage * PerPage];
        const float LineY = Top + HeaderHeight + Index * RowHeight;
        DrawText(Row.Name, UBTBUISettings::Get().AccentColor, X + 10, LineY, GEngine->GetSmallFont());
        DrawText(FString::Format(BTB_LABEL("SiegeHUD.NPwr"), {FString::Printf(TEXT("%.0f"), Row.CurrentNewtons),
            FString::Printf(TEXT("%.0f"), Row.MaximumNewtons),
            FString::Printf(TEXT("%.0f"), Row.PowerFraction * 100)}), FLinearColor::White, X + 10, LineY + 13, GEngine->GetSmallFont());
        DrawRect(FLinearColor(0.10f, 0.23f, 0.30f), X + 10, LineY + 28, 264, 3);
        if (Row.MaximumNewtons > 0)
        {
            DrawRect(UBTBUISettings::Get().AccentColor, X + 10, LineY + 28,
                264 * FMath::Clamp(Row.CurrentNewtons / Row.MaximumNewtons, 0.0f, 1.0f), 3);
        }
    }
    if (Pages > 1)
    {
        DrawCommandButton(PropulsionPageBox, FString::Format(BTB_LABEL("SiegeHUD.Page"), {FString::Printf(TEXT("%d"), PropulsionPage + 1),
            FString::Printf(TEXT("%d"), Pages)}),
            FVector2D(X + 10, Top + Remaining - FooterHeight), 264, true);
    }
}

void ABTBSiegeHUD::DrawBattleBar(const ABTBSiegeStage& Stage)
{
    const auto& Match = Stage.GetMatch();
    const auto& Clock = Stage.GetPhaseClock();
    constexpr float Width = 520.0f;
    constexpr float Height = 78.0f;
    const float X = FMath::Max(0.0f, (Canvas->SizeX - Width) * 0.5f);
    const float Y = 16.0f;
    DrawRect(UBTBUISettings::Get().PanelColor, X, Y, Width, Height);

    const bool bRecovering = Match.GetPhase() == BTB::Siege::EPhase::Returning;
    const bool bTimed = Clock.IsActive() && Clock.GetObservedPhase() == Match.GetPhase();
    const bool bPreparing = bTimed && Clock.GetPreparationRemainingSeconds() > 0.0;
    const int32 Remaining = bTimed
        ? FMath::CeilToInt(bPreparing ? Clock.GetPreparationRemainingSeconds() : Clock.GetRemainingSeconds())
        : 0;
    const TCHAR* Phase = bRecovering ? BTB_LABEL("SiegeHUD.Recovery") : bPreparing ? BTB_LABEL("SiegeHUD.Preparing") : BTB_LABEL("SiegeHUD.Battle");
    const FLinearColor TimeColor = bTimed && !bPreparing && Remaining <= 15
        ? FLinearColor(1.0f, 0.52f, 0.46f) : FLinearColor(0.62f, 0.91f, 1.0f);
    DrawText(FString::Format(BTB_LABEL("SiegeHUD.Wave"), {FString::Printf(TEXT("%d"), Match.GetWave())}), UBTBUISettings::Get().AccentColor,
        X + 14.0f, Y + 8.0f, GEngine->GetMediumFont(), 1.15f);
    if (bTimed)
    {
        DrawText(FString::Printf(TEXT("%s  %02d:%02d"), Phase, Remaining / 60, Remaining % 60), TimeColor,
            X + Width - 180.0f, Y + 9.0f, GEngine->GetMediumFont(), 1.2f);
    }
    DrawText(FString::Format(BTB_LABEL("SiegeHUD.CoreHostilesCoins"), {FString::Printf(TEXT("%.0f"), 100.0 * Stage.GetBaseHealth() / FMath::Max(1.0f, Stage.GetBaseMaxHealth())),
            FString::Printf(TEXT("%d"), Match.GetActiveAttackers() + Match.GetPendingAttackers()),
            FString::Printf(TEXT("%lld"), Match.GetCoins())}),
        FLinearColor::White, X + 14.0f, Y + 38.0f, GEngine->GetSmallFont(), 1.1f);
    if (const FString& Weather = Stage.GetWeatherBanner(); !Weather.IsEmpty())
    {
        DrawText(Weather, FLinearColor(1.0f, 0.72f, 0.32f), X + 14.0f, Y + 57.0f,
            GEngine->GetSmallFont(), 1.1f);
    }
    else if (Stage.IsSweepActive() || Stage.IsSweepComplete())
    {
        DrawText(Stage.IsSweepActive()
            ? FString::Format(BTB_LABEL("SiegeHUD.SalvageScan"), {FString::Printf(TEXT("%d"), FMath::RoundToInt(Stage.GetSweepProgress() * 100.0f))})
            : FString(BTB_LABEL("SiegeHUD.SalvageComplete")), FLinearColor(0.32f, 1.0f, 0.85f), X + 14.0f, Y + 57.0f,
            GEngine->GetSmallFont(), 1.1f);
    }
}

void ABTBSiegeHUD::ResetShipPicker(const ABTBSiegeStage& Stage, int32 Slot)
{
    LastPreviewHangar = Slot;
    PreviewDesignPage = Slot != INDEX_NONE
        ? FMath::Max(0, Stage.GetHangarDesignIndex(Slot)) / DeployDesignsPerPage : 0;
}

void ABTBSiegeHUD::DrawShipActionsCard(const ABTBSiegeStage& Stage)
{
    const int32 Slot = Stage.GetPreviewHangar();
    if (Slot == INDEX_NONE)
    {
        return;
    }
    constexpr float Width = 420.0f;
    constexpr float BaseHeight = 268.0f;
    const int32 Count = Stage.GetDefenderOptionCount();
    const int32 Pages = FMath::Max(1, FMath::DivideAndRoundUp(Count, DeployDesignsPerPage));
    const bool bCanSelect = Stage.CanChangeHangarDesign(Slot);
    const float OpenListHeight = bCanSelect
        ? 6.0f * 27.0f + 34.0f + (Pages > 1 ? 30.0f : 0.0f) : 0.0f;
    const float Height = BaseHeight + OpenListHeight;
    const float X = FMath::Max(24.0f, Canvas->SizeX - Width - 24.0f);
    const float Y = 24.0f;
    // At narrow viewport widths the card overlaps the overview. Match hit priority to draw order.
    AddHitBox(FVector2D(X, Y), FVector2D(Width, Height), TEXT("SiegeShipActionsSurface"), true, 1);
    const auto DrawCardButton = [this](FName Name, const FString& Label, const FVector2D& Position,
        float ButtonWidth, bool bEnabled)
    {
        DrawCommandButton(Name, Label, Position, ButtonWidth, bEnabled, FString(),
            FLinearColor(0.055f, 0.24f, 0.33f, 0.98f), 2);
    };
    const bool bSelected = Stage.HasSelectedHangarPreview();
    const bool bReplacing = bSelected && Stage.IsReplacementPreview();
    DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.96f), X, Y, Width, Height);
    DrawRect(FLinearColor(0.29f, 0.65f, 0.76f), X, Y, Width, 2.0f);
    DrawText(bReplacing ? FString::Format(BTB_LABEL("SiegeHUD.ReplaceHangar"), {FString::Printf(TEXT("%d"), Slot + 1)})
        : FString::Format(BTB_LABEL("SiegeHUD.Hangar"), {FString::Printf(TEXT("%d"), Slot + 1)}),
        UBTBUISettings::Get().AccentColor, X + 14.0f, Y + 10.0f, GEngine->GetMediumFont(), 1.1f);

    FVector Marker;
    bool bOccupied = false;
    Stage.TryGetHangarMarker(Slot, Marker, bOccupied);
    const bool bShowDesign = bSelected || bOccupied;
    const int32 DesignIndex = bShowDesign ? Stage.GetHangarDesignIndex(Slot) : INDEX_NONE;
    const FString DesignName = Stage.GetDefenderOptionName(DesignIndex);
    const int32 Price = Stage.GetDefenderOptionPrice(DesignIndex);
    DrawText(BTB_LABEL("SiegeHUD.ShipBlueprint"), FLinearColor(0.70f, 0.82f, 0.90f), X + 14.0f, Y + 42.0f,
        GEngine->GetSmallFont(), 0.95f);
    if (bShowDesign)
    {
        DrawText(DesignName.Left(32), FLinearColor::White, X + 14.0f, Y + 62.0f,
            GEngine->GetSmallFont(), 1.1f);
    }
    if (bShowDesign)
    {
        DrawText(FString::Format(BTB_LABEL("SiegeHUD.ModulesCredits"), {FString::Printf(TEXT("%d"), Stage.GetDefenderOptionBlockCount(DesignIndex)),
            FString::Printf(TEXT("%d"), Price)}), FLinearColor::White, X + 14.0f, Y + 92.0f, GEngine->GetSmallFont(), 1.0f);
        if (bReplacing)
        {
            const int64 TradeIn = Stage.GetUndeployRefund(Slot).Get(0);
            DrawText(FString::Format(BTB_LABEL("SiegeHUD.TradeInNetCost"), {FString::Printf(TEXT("%lld"), TradeIn),
            FString::Printf(TEXT("%lld"), FMath::Max<int64>(0, Price - TradeIn))}), FLinearColor(0.62f, 0.79f, 0.87f),
                X + 14.0f, Y + 108.0f, GEngine->GetSmallFont(), 1.0f);
        }
    }

    if (bReplacing)
    {
        DrawCardButton(ConfirmPreviewBox, BTB_LABEL("SiegeHUD.ConfirmReplacement"),
            FVector2D(X + 14.0f, Y + 142.0f + OpenListHeight), Width - 28.0f, bCanSelect);
    }
    const int64 RepairQuote = Stage.GetDefenderRepairQuote(Slot);
    DrawCardButton(BayRepairBox(Slot), RepairQuote > 0
        ? FString::Format(BTB_LABEL("SiegeHUD.RepairShip"), {FString::Printf(TEXT("%lld"), RepairQuote)}) : BTB_LABEL("SiegeHUD.RepairShipIntact"),
        FVector2D(X + 14.0f, Y + 180.0f + OpenListHeight), 190.0f, RepairQuote > 0);
    const TOptional<int64> Refund = Stage.GetUndeployRefund(Slot);
    DrawCardButton(BayUndeployBox(Slot), Refund.IsSet()
        ? FString::Format(BTB_LABEL("SiegeHUD.Undeploy"), {FString::Printf(TEXT("%lld"), Refund.GetValue())}) : BTB_LABEL("SiegeHUD.UndeployShip"),
        FVector2D(X + 212.0f, Y + 180.0f + OpenListHeight), 194.0f, Refund.IsSet());
    DrawCardButton(CancelPreviewBox, BTB_LABEL("SiegeHUD.Close"), FVector2D(X + 14.0f, Y + 218.0f + OpenListHeight),
        Width - 28.0f, true);

    if (!bCanSelect)
    {
        return;
    }
    PreviewDesignPage = FMath::Clamp(PreviewDesignPage, 0, Pages - 1);
    const float ListTop = Y + 128.0f;
    const float ListHeight = 6.0f * 27.0f + 34.0f + (Pages > 1 ? 30.0f : 0.0f);
    DrawRect(FLinearColor(0.012f, 0.025f, 0.040f, 0.99f), X + 8.0f, ListTop, Width - 16.0f, ListHeight);
    DrawText(FString::Format(BTB_LABEL("SiegeHUD.SelectShipBlueprint"), {FString::Printf(TEXT("%d"), PreviewDesignPage + 1),
            FString::Printf(TEXT("%d"), Pages)}),
        UBTBUISettings::Get().AccentColor, X + 18.0f, ListTop + 6.0f, GEngine->GetSmallFont(), 0.95f);
    for (int32 Row = 0; Row < DeployDesignsPerPage; ++Row)
    {
        const int32 Index = PreviewDesignPage * DeployDesignsPerPage + Row;
        if (Index >= Count)
        {
            break;
        }
        const bool bFits = Stage.DefenderOptionFits(Slot, Index);
        const bool bCurrent = Index == DesignIndex;
        const FString Label = FString::Printf(TEXT("%s%s  /  %d%s"), bCurrent ? TEXT("> ") : TEXT("  "),
            *Stage.GetDefenderOptionName(Index).Left(26), Stage.GetDefenderOptionPrice(Index),
            bFits ? TEXT("") : BTB_LABEL("SiegeHUD.TooLarge"));
        DrawCardButton(DesignOptionBox(Row), Label,
            FVector2D(X + 14.0f, ListTop + 30.0f + Row * 27.0f), Width - 28.0f, bFits && !bCurrent);
    }
    if (Pages > 1)
    {
        DrawCardButton(DesignPrevBox, BTB_LABEL("SiegeHUD.Previous"),
            FVector2D(X + 14.0f, ListTop + 30.0f + DeployDesignsPerPage * 27.0f), 180.0f, true);
        DrawCardButton(DesignNextBox, BTB_LABEL("SiegeHUD.Next"),
            FVector2D(X + 202.0f, ListTop + 30.0f + DeployDesignsPerPage * 27.0f), 180.0f, true);
    }
}

void ABTBSiegeHUD::DrawSpectatorPanel(const ABTBSiegeStage& Stage)
{
    const float Width = 284.0f;
    const float X = Canvas->SizeX > 880 ? Canvas->SizeX - Width - 24.0f : 24.0f;
    const float Y = Canvas->SizeX > 880 ? 24.0f : 340.0f;
    const auto& Match = Stage.GetMatch();
    const auto& Clock = Stage.GetPhaseClock();
    DrawRect(UBTBUISettings::Get().PanelColor, X, Y, Width, 202.0f);
    DrawText(Stage.GetSpectatorShipName(), UBTBUISettings::Get().AccentColor, X + 14, Y + 10, GEngine->GetSmallFont(), 1.25f);
    const auto* Ship = Stage.IsFreeSpectator() ? nullptr : Stage.GetSpectatorShip();
    if (IsValid(Ship))
    {
        const auto& Health = Ship->GetDamageModel();
        DrawText(FString::Format(BTB_LABEL("SiegeHUD.Hull"), {FString::Printf(TEXT("%s"), Stage.GetSpectatorControlLabel()),
            FString::Printf(TEXT("%.0f"), Health.GetTotalDurability()),
            FString::Printf(TEXT("%.0f"), Health.GetTotalMaxDurability())}),
            FLinearColor::White, X + 14, Y + 34, GEngine->GetSmallFont());
    }
    else
    {
        BTB::Prompt::Draw(*this, Stage.IsFreeSpectator() ? BTB_LABEL("SiegeHUD.RmbLookWasdQEFlyWheel")
            : BTB_LABEL("SiegeHUD.TabNextShipView"), FLinearColor::White, X + 14, Y + 34, GEngine->GetSmallFont());
    }
    DrawText(FString::Format(BTB_LABEL("SiegeHUD.Core.3"), {FString::Printf(TEXT("%.0f"), Stage.GetBaseHealth()),
            FString::Printf(TEXT("%.0f"), Stage.GetBaseMaxHealth())}),
        FLinearColor::White, X + 14, Y + 56, GEngine->GetSmallFont());
    DrawText(FString::Format(BTB_LABEL("SiegeHUD.PendingHostiles"), {FString::Printf(TEXT("%lld"), Match.GetPendingCoins()),
            FString::Printf(TEXT("%d"), Match.GetPendingAttackers() + Match.GetActiveAttackers())}),
        FLinearColor::White, X + 14, Y + 78, GEngine->GetSmallFont());
    if (Stage.GetPilotedShip() || Stage.GetPlayerKillCount() > 0)
    {
        DrawText(FString::Format(BTB_LABEL("SiegeHUD.Kills"), {FString::Printf(TEXT("%02d"), Stage.GetPlayerKillCount())}), FLinearColor::White,
            X + 196, Y + 101, GEngine->GetSmallFont());
    }
    const bool bRecovering = Match.GetPhase() == BTB::Siege::EPhase::Returning;
    if (Clock.IsActive() && Clock.GetObservedPhase() == Match.GetPhase())
    {
        const bool bPreparing = Clock.GetPreparationRemainingSeconds() > 0.0;
        const int32 Remaining = FMath::CeilToInt(bPreparing ? Clock.GetPreparationRemainingSeconds()
            : Clock.GetRemainingSeconds());
        const TCHAR* Label = bRecovering ? BTB_LABEL("SiegeHUD.Recovery") : bPreparing ? BTB_LABEL("SiegeHUD.Preparing") : BTB_LABEL("SiegeHUD.Battle");
        const FLinearColor TimeColor = !bPreparing && Remaining <= 15
            ? FLinearColor(1.0f, 0.52f, 0.46f) : FLinearColor::White;
        DrawText(FString::Printf(TEXT("%s  %02d:%02d"), Label, Remaining / 60, Remaining % 60),
            TimeColor, X + 14, Y + 101, GEngine->GetSmallFont());
        if (bRecovering && Remaining > 0)
        {
            DrawText(FString::Format(BTB_LABEL("SiegeHUD.MovementCheckS"), {FString::Printf(TEXT("%.0f"), Clock.GetStallRemainingSeconds())}),
                FLinearColor(1.0f, 0.72f, 0.32f), X + 14, Y + 122, GEngine->GetSmallFont());
        }
    }
    const bool bPiloting = Stage.GetPilotedShip() != nullptr;
    DrawCommandButton(SpectatorNextBox, bPiloting ? BTB_LABEL("SiegeHUD.ReleaseControlTab") : BTB_LABEL("SiegeHUD.NextShipOverviewTab"),
        FVector2D(X + 14, Y + 149), Width - 28, true);
    if (Match.GetPhase() == BTB::Siege::EPhase::Battle)
    {
        BTB::Prompt::Draw(*this, bPiloting ? BTB_LABEL("SiegeHUD.WasdFlyQELiftShiftBrake") : BTB_LABEL("SiegeHUD.DoubleClickAnAlliedShipToFly"),
            FLinearColor::White, X + 14, Y + 181, GEngine->GetSmallFont());
    }
}

void ABTBSiegeHUD::DrawSiegeDefeat(const ABTBSiegeStage& Stage, bool bCanReturnToMenu)
{
    constexpr float Width = 390.0f;
    constexpr float Height = 184.0f;
    const float X = FMath::Max(0.0f, (Canvas->SizeX - Width) * 0.5f);
    const float Y = FMath::Max(0.0f, (Canvas->SizeY - Height) * 0.5f);
    DrawRect(FLinearColor(0.008f, 0.015f, 0.022f, 0.6f), 0, 0, Canvas->SizeX, Canvas->SizeY);
    DrawRect(FLinearColor(0.045f, 0.025f, 0.032f, 0.98f), X, Y, Width, Height);
    DrawRect(FLinearColor(0.92f, 0.37f, 0.31f), X, Y, Width, 3.0f);
    DrawText(BTB_LABEL("SiegeHUD.SiegeLost"), FLinearColor(1.0f, 0.55f, 0.48f), X + 20, Y + 20,
        GEngine->GetMediumFont(), 1.3f);
    DrawText(Stage.GetStatus(), FLinearColor::White, X + 20, Y + 54, GEngine->GetSmallFont(), 1.2f);
    DrawText(Stage.GetBaseDisplayName(), FLinearColor::White, X + 20, Y + 77, GEngine->GetSmallFont(), 1.2f);
    DrawText(FString::Printf(TEXT("WAVE %d    |    %d CLEARED    |    %lld CREDITS"), Stage.GetMatch().GetWave(),
        Stage.GetReturnSettlements(), Stage.GetMatch().GetCoins()), FLinearColor::White,
        X + 20, Y + 103, GEngine->GetSmallFont(), 1.15f);
    DrawCommandButton(RestartSiegeBox, BTB_LABEL("SiegeHUD.RetryR"), FVector2D(X + 20, Y + 137), 160.0f, true);
    if (bCanReturnToMenu)
    {
        DrawCommandButton(LeaveSiegeBox, BTB_LABEL("SiegeHUD.MainMenuEsc"), FVector2D(X + 190, Y + 137), 180.0f, true);
    }
}

void ABTBSiegeHUD::DrawWaveClear(const ABTBSiegeStage& Stage)
{
    const float Age = static_cast<float>(Stage.GetWaveClearAge());
    if (Age < 0.0f || Age >= 1.8f)
    {
        return;
    }
    const FVector2D CanvasSize(Canvas->SizeX, Canvas->SizeY);
    const FString Label = BTB_LABEL("SiegeHUD.Clear");
    const BTB::Siege::UI::FWaveClearPose Pose = BTB::Siege::UI::EvaluateWaveClear(Age);
    // The engine's offline medium font is a small bitmap atlas: scaling it up ~8x produces the soft,
    // blurry CLEAR glyphs. Use a runtime-cached Noto Sans SC Bold (the same family as the Slate/UMG
    // UI) at its final pixel size so every glyph is rasterised sharply at 720p, 977p and 2000p.
    if (!WaveClearFont)
    {
        WaveClearFont = NewObject<UFont>(this, TEXT("BTBWaveClearFont"));
        WaveClearFont->FontCacheType = EFontCacheType::Runtime;
        WaveClearFont->LegacyFontName = FName(TEXT("Bold"));
        WaveClearFont->GetMutableInternalCompositeFont().DefaultTypeface = BTB::UI::Family()->DefaultTypeface;
    }
    const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    const auto SetFontSizeAndMeasure = [this, &FontMeasure, &Label](int32 PointSize) -> FVector2D
    {
        WaveClearFont->LegacyFontSize = FMath::Clamp(PointSize, 8, 400);
        return FVector2D(FontMeasure->Measure(FStringView(Label), WaveClearFont->GetLegacySlateFontInfo(), 1.0f));
    };
    // Fit the visible cap height to 13.5% of the canvas (the approved visual weight), then clamp to
    // 70% of the width for long translations. Noto Sans SC's line box (what FontMeasure returns) is
    // ~1.5x its cap height, so fit the line box to 13.5% / 0.66.
    const float VisibleHeight = FMath::Max(32.0f, 0.135f * CanvasSize.Y);
    const float TargetHeight = VisibleHeight / 0.66f;
    float PointSize = FMath::Max(8.0f, TargetHeight * 0.75f);
    FVector2D Unscaled = SetFontSizeAndMeasure(FMath::RoundToInt(PointSize));
    for (int32 Pass = 0; Pass < 2 && Unscaled.Y > 1.0f; ++Pass)
    {
        PointSize = FMath::Clamp(PointSize * TargetHeight / Unscaled.Y, 8.0f, 400.0f);
        Unscaled = SetFontSizeAndMeasure(FMath::RoundToInt(PointSize));
    }
    const float MaxWidth = 0.70f * CanvasSize.X;
    if (Unscaled.X > MaxWidth && Unscaled.X > 1.0f)
    {
        PointSize = FMath::Max(8.0f, PointSize * MaxWidth / Unscaled.X);
        Unscaled = SetFontSizeAndMeasure(FMath::FloorToInt(PointSize));
    }
    const float Scale = Pose.Scale;
    const float Width = Unscaled.X * Scale;
    const float Height = Unscaled.Y * Scale;
    // Like the HY-Sandbox banner, the word floats over the scene: no box, a crisp dark edge for
    // contrast on bright sky, and an accent rule that grows while the text punches in, rises and fades.
    const float CenterX = CanvasSize.X * 0.5f;
    const float CenterY = CanvasSize.Y * (0.42f - 0.03f * Pose.Rise);
    const float X = CenterX - Width * 0.5f;
    const float Y = CenterY - Height * 0.5f;
    const FLinearColor Mint(0.66f, 1.0f, 0.83f, 1.0f);
    const FLinearColor Ink(0.006f, 0.046f, 0.055f, 1.0f);
    const auto DrawClearText = [this, &Label, &X, &Y, &Scale](const FLinearColor& Color, float OffsetX, float OffsetY)
    {
        FCanvasTextItem Item(FVector2D(X + OffsetX, Y + OffsetY), FText::FromString(Label), WaveClearFont, Color);
        Item.Scale = FVector2D(Scale, Scale);
        Item.BlendMode = SE_BLEND_Translucent;
        Canvas->DrawItem(Item);
    };
    if (Pose.Glow > 0.001f)
    {
        // Crisp 8-direction dark edge + short drop shadow. Unlike the earlier scaled halo copies these
        // are sharp glyph layers, so they improve contrast without smearing the letters.
        const float RingAlpha = Pose.Alpha * Pose.Glow;
        const float RingRadius = FMath::Clamp(CanvasSize.Y * 0.0035f, 2.0f, 4.0f);
        for (int32 Index = 0; Index < 8; ++Index)
        {
            const float Angle = Index * (2.0f * PI / 8.0f);
            DrawClearText(Ink.CopyWithNewOpacity(RingAlpha * 0.72f),
                FMath::Cos(Angle) * RingRadius, FMath::Sin(Angle) * RingRadius);
        }
        DrawClearText(Ink.CopyWithNewOpacity(RingAlpha * 0.55f), 0.0f, RingRadius * 1.6f);
    }
    DrawClearText(Mint.CopyWithNewOpacity(Pose.Alpha), 0.0f, 0.0f);
    if (Pose.Alpha > 0.001f)
    {
        const float RuleWidth = FMath::Clamp(Width * (0.2f + 0.55f * Pose.Rise), 20.0f, Width * 0.75f);
        const float RuleHeight = FMath::Max(2.0f, CanvasSize.Y * 0.0035f);
        const float RuleY = Y + Height + CanvasSize.Y * 0.012f;
        const FLinearColor RuleColor = UBTBUISettings::Get().AccentColor;
        const float RuleAlpha = Pose.Alpha * Pose.Glow;
        DrawRect(RuleColor.CopyWithNewOpacity(RuleAlpha * 0.85f), CenterX - RuleWidth * 0.5f, RuleY, RuleWidth, RuleHeight);
        const float TickWidth = FMath::Max(8.0f, RuleWidth * 0.12f);
        DrawRect(RuleColor.CopyWithNewOpacity(RuleAlpha), CenterX - RuleWidth * 0.5f - 10.0f - TickWidth, RuleY - RuleHeight, TickWidth, RuleHeight * 3.0f);
        DrawRect(RuleColor.CopyWithNewOpacity(RuleAlpha), CenterX + RuleWidth * 0.5f + 10.0f, RuleY - RuleHeight, TickWidth, RuleHeight * 3.0f);
    }
}

void ABTBSiegeHUD::DrawPlayerKillNotice(const FBTBPlayerKillNotices& Notices)
{
    const auto& Notice = Notices.GetCurrent();
    const double Age = GetWorld()->GetRealTimeSeconds() - Notice.ShownAt;
    const double Left = Notices.GetDuration() - Age;
    if (Notice.ShownAt < 0.0 || Left <= 0.0)
    {
        return;
    }
    const float Alpha = FMath::Clamp(FMath::Min((Age + 0.02) * 8.0, Left * 4.0), 0.0, 1.0);
    constexpr float Width = 280.0f;
    const float CenterX = Canvas->SizeX * 0.5f;
    const float X = CenterX - Width * 0.5f;
    const float Y = Canvas->SizeY * 0.53f;
    DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, Alpha * 0.90f), X, Y, Width, 56);
    DrawText(Notice.Title.Left(29), FLinearColor(0.62f, 0.91f, 1.0f, Alpha),
        X + 12, Y + 7, GEngine->GetMediumFont());
    DrawText(Notice.Detail, FLinearColor(0.85f, 0.93f, 1.0f, Alpha),
        X + 12, Y + 33, GEngine->GetSmallFont());
}

void ABTBSiegeHUD::DrawDurabilityRow(const TCHAR* Label, float Current, float Maximum, float Top)
{
    const float Fraction = Maximum > 0.0f ? FMath::Clamp(Current / Maximum, 0.0f, 1.0f) : 0.0f;
    constexpr float BarWidth = 216.0f;
    DrawText(FString::Printf(TEXT("%s   %.0f / %.0f"), Label, Current, Maximum),
        FLinearColor::White, 42, Top, GEngine->GetSmallFont(), 1.2f);
    DrawRect(FLinearColor(0.10f, 0.16f, 0.20f), 245, Top + 6.0f, BarWidth, 6);
    if (Fraction > 0.0f)
    {
        DrawRect(Fraction > 0.35f ? UBTBUISettings::Get().AccentColor : FLinearColor(1.0f, 0.39f, 0.32f),
            245, Top + 6.0f, BarWidth * Fraction, 6);
    }
}

void ABTBSiegeHUD::DrawHUD()
{
    Super::DrawHUD();

    const ABTBSiegeGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBSiegeGameMode>();
    const ABTBWorldGameMode* WorldMode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>();
    if (!Canvas || (!Mode && !WorldMode))
    {
        return;
    }

    const ABTBSiegeStage* Stage = Mode ? Mode->GetStage() : WorldMode->GetSiegeStage();
    if (WorldMode && !Stage)
    {
        if (WorldMode->IsExplorationLost())
        {
            CloseTools();
            NameplateStage.Reset();
            Nameplates.Reset();
            PartStatusVisibility.Reset();
            constexpr float Width = 420.0f;
            const float X = (Canvas->SizeX - Width) * 0.5f;
            const float Y = Canvas->SizeY * 0.32f;
            DrawRect(FLinearColor(0.04f, 0.025f, 0.030f, 0.95f), X, Y, Width, 155.0f);
            DrawText(BTB_LABEL("SiegeHUD.CockpitDestroyed"), FLinearColor(1.0f, 0.39f, 0.32f),
                X + 20.0f, Y + 16.0f, GEngine->GetMediumFont());
            BTB::Prompt::Draw(*this, BTB_LABEL("SiegeHUD.CargoIsLostEscReturnsToWorkshop"), FLinearColor::White,
                X + 20.0f, Y + 50.0f, GEngine->GetSmallFont());
            DrawCommandButton(TEXT("ExplorationRespawn"), BTB_LABEL("SiegeHUD.RespawnR"),
                FVector2D(X + 20.0f, Y + 75.0f), Width - 40.0f, true);
            DrawText(WorldMode->GetCommandStatus(), FLinearColor(1.0f, 0.72f, 0.45f),
                X + 20.0f, Y + 126.0f, GEngine->GetSmallFont());
            return;
        }
        const ABTBVehicle* PlayerShip = WorldMode->GetPlayerVehicle();
        const bool bExploring = IsValid(PlayerShip);
        if (!bExploring)
        {
            CloseTools();
        }
        const FString& WeatherBanner = WorldMode->GetWeatherBanner();
        const bool bShowWeather = bExploring && !WeatherBanner.IsEmpty();
        const auto* WorldStage = WorldMode->GetStage();
        const auto Outpost = bExploring && WorldStage ? WorldStage->GetNearestOutpostStatus() :
            TOptional<FBTBOutpostStatus>();
        const float DurabilityHeight = bExploring ? 58.0f : 0.0f;
        const float PanelHeight = (bShowWeather ? 180 : bExploring ? 152 : 102) +
            (Outpost.IsSet() ? 29 : 0) + DurabilityHeight;
        if (bExploring && WorldStage)
        {
            DrawLootBeacons(WorldStage->GetSalvage().GetDrops(), 704.0f, 24.0f + PanelHeight);
        }
        DrawRect(UBTBUISettings::Get().PanelColor, 24, 24, 680, PanelHeight);
        DrawText(bExploring ? BTB_LABEL("SiegeHUD.Exploration") : BTB_LABEL("SiegeHUD.PlayMode"), UBTBUISettings::Get().AccentColor,
            42, 36, GEngine->GetMediumFont());
        BTB::Prompt::Draw(*this, bExploring ? BTB_LABEL("SiegeHUD.WasdFlyQELiftZX")
            : BTB_LABEL("SiegeHUD.EscMainMenu"), FLinearColor::White, 42, 65, GEngine->GetSmallFont(), 1.2f, 625.f);
        if (bExploring)
        {
            const bool bPointerReleased = PlayerOwner && PlayerOwner->bShowMouseCursor;
            BTB::Prompt::Draw(*this, bPropulsionOpen ? BTB_LABEL("SiegeHUD.F1F2SwitchPanelEscClosePanel") :
                bPointerReleased ? BTB_LABEL("SiegeHUD.PointerFreeReleaseAltToAimF1") :
                BTB_LABEL("SiegeHUD.LmbFireRmbOrbitWheelZoomAlt"),
                FLinearColor(0.72f, 0.82f, 0.9f),
                42, 91, GEngine->GetSmallFont(), 1.2f, 625.f);
            if (!bPointerReleased)
            {
                const float X = Canvas->ClipX * 0.5f;
                const float Y = Canvas->ClipY * 0.5f;
                const FLinearColor Reticle(0.9f, 0.96f, 1.0f, 0.7f);
                DrawRect(Reticle, X - 7, Y - 0.5f, 14, 1);
                DrawRect(Reticle, X - 0.5f, Y - 7, 1, 14);
            }
        }
        const FString& Status = WorldMode->GetCommandStatus().IsEmpty()
            ? WorldMode->GetModeFlow().GetStatus() : WorldMode->GetCommandStatus();
        DrawText(Status, FLinearColor(1.0f, 0.80f, 0.45f), 42, bExploring ? 117 : 91, GEngine->GetSmallFont(), 1.2f);
        if (bShowWeather)
        {
            DrawText(WeatherBanner, FLinearColor(1.0f, 0.72f, 0.32f), 42, 143, GEngine->GetSmallFont(), 1.3f);
        }
        if (bExploring)
        {
            const auto& Damage = PlayerShip->GetDamageModel();
            const int32 CockpitIndex = PlayerShip->GetAssembly().CockpitPartIndex;
            const float Top = bShowWeather ? 169.0f : 143.0f;
            DrawDurabilityRow(BTB_LABEL("SiegeHUD.Hull.2"), Damage.GetTotalDurability(), Damage.GetTotalMaxDurability(), Top);
            DrawDurabilityRow(BTB_LABEL("SiegeHUD.Cockpit"), Damage.GetDurability(CockpitIndex),
                Damage.GetMaxDurability(CockpitIndex), Top + 26.0f);
        }
        if (bExploring && WorldStage)
        {
            using BTB::Salvage::ECargoKind;
            const auto& Salvage = WorldStage->GetSalvage();
            DrawText(FString::Format(BTB_LABEL("SiegeHUD.CargoCoinsTechParts"), {FString::Printf(TEXT("%d"), Salvage.CountRetainedCargo(ECargoKind::Coins)),
            FString::Printf(TEXT("%d"), Salvage.CountRetainedCargo(ECargoKind::Technology)),
            FString::Printf(TEXT("%d"), Salvage.CountRetainedCargo(ECargoKind::SpecialPart))}), FLinearColor::White, 42,
                (bShowWeather ? 169 : 143) + DurabilityHeight, GEngine->GetSmallFont(), 1.2f);
        }
        if (Outpost.IsSet())
        {
            const double Angle = FRotator::NormalizeAxis((Outpost->Location - PlayerShip->GetActorLocation()).Rotation().Yaw -
                PlayerShip->GetActorRotation().Yaw);
            const FString Bearing = FMath::Abs(Angle) < 8.0 ? BTB_LABEL("SiegeHUD.Ahead") :
                FString::Printf(TEXT("%s %.0f°"), Angle < 0 ? BTB_LABEL("SiegeHUD.Left") : BTB_LABEL("SiegeHUD.Right"), FMath::Abs(Angle));
            const FString Label = Bearing + TEXT("  ") + FString::Format(BTB_LABEL("SiegeHUD.MGuardsTurrets"), {FString::Printf(TEXT("%s"), *Outpost->Name.Left(26)),
            FString::Printf(TEXT("%.0f"), Outpost->DistanceCm / 100.0),
            FString::Printf(TEXT("%d"), Outpost->Remaining),
            FString::Printf(TEXT("%d"), Outpost->Total),
            FString::Printf(TEXT("%d"), Outpost->Emplacements),
            FString::Printf(TEXT("%s"), Outpost->IsCleared() ? BTB_LABEL("SiegeHUD.SalvagePToReturn") : TEXT(""))});
            BTB::Prompt::Draw(*this, Label, Outpost->IsCleared() ? FLinearColor(0.50f, 0.93f, 0.64f) :
                FLinearColor(1, 0.69f, 0.40f), 42, (bShowWeather ? 197 : 171) + DurabilityHeight,
                GEngine->GetSmallFont(), 1.2f);
        }
        if (bExploring && WorldStage)
        {
            DrawNameplates(nullptr, WorldStage, 704.0f, 24.0f + PanelHeight);
            InspectStructure(PlayerShip);
            DrawExplorationDiagnostics(*PlayerShip);
            const auto& Notices = WorldStage->GetPlayerKillNotices();
            if (Notices.GetCount() > 0)
            {
                DrawText(FString::Format(BTB_LABEL("SiegeHUD.Kills"), {FString::Printf(TEXT("%02d"), Notices.GetCount())}), FLinearColor::White,
                    604.0f, 37.0f, GEngine->GetSmallFont(), 1.2f);
            }
            DrawPlayerKillNotice(Notices);
        }
        if (bExploring)
        {
            const double Top = Canvas->SizeX >= 1032 ? 24.0 :
                FMath::Clamp(PanelHeight + 32.0, 24.0, FMath::Max(24.0, Canvas->SizeY - (bDiagnosticsOpen ? 307.0 : 212.0)));
            const FVector2D Origin(FMath::Max(24.0, Canvas->SizeX - 308.0), Top);
            DrawCommandButton(PropulsionBox, bPropulsionOpen ? BTB_LABEL("SiegeHUD.CloseF1") : BTB_LABEL("SiegeHUD.ThrustersF1"),
                Origin, 140.0f, true);
            DrawCommandButton(DiagnosticsBox, bDiagnosticsOpen ? BTB_LABEL("SiegeHUD.CloseF2") : BTB_LABEL("SiegeHUD.DebugF2"),
                Origin + FVector2D(144.0f, 0.0f), 140.0f, true);
            if (bPropulsionOpen)
            {
                DrawPropulsion(PlayerShip, BTB_LABEL("SiegeHUD.PlayerShipPilot"), Origin + FVector2D(0, 30));
            }
            else if (bDiagnosticsOpen)
            {
                DrawDiagnostics(Origin + FVector2D(0, 30), 284.0f);
            }
        }
        return;
    }
    if (!Stage || !Stage->IsStageReady())
    {
        CloseTools();
        const FString& Status = Mode ? Mode->GetCommandStatus() : WorldMode->GetCommandStatus();
        DrawText(Status, FLinearColor(1.0f, 0.8f, 0.45f), 24, 24, GEngine->GetSmallFont());
        return;
    }

    const auto& Match = Stage->GetMatch();
    if (Match.GetPhase() == BTB::Siege::EPhase::Defeat)
    {
        CloseTools();
        DrawSiegeDefeat(*Stage, WorldMode != nullptr);
        return;
    }

    const bool bCanRefit = Match.CanRefit();
    constexpr float PanelRight = 380.0f;
    constexpr float PanelBottom = 60.0f;
    DrawRect(UBTBUISettings::Get().PanelColor, 24, 24, PanelRight - 24, PanelBottom - 24);
    DrawText(FString::Format(BTB_LABEL("SiegeHUD.WaveCoinsCoreShips"), {FString::Printf(TEXT("%d"), Match.GetWave()),
            FString::Printf(TEXT("%lld"), Match.GetCoins()),
            FString::Printf(TEXT("%.0f"), 100.0 * Stage->GetBaseHealth() / FMath::Max(1.0f, Stage->GetBaseMaxHealth())),
            FString::Printf(TEXT("%d"), Stage->GetDeployedCount())}),
        FLinearColor::White, 36, 34, GEngine->GetSmallFont(), 1.1f);

    if (bCanRefit)
    {
        constexpr float ButtonWidth = 216.0f;
        DrawCommandButton(StartWaveBox, BTB_LABEL("SiegeHUD.StartNextWave"),
            FVector2D((Canvas->SizeX - ButtonWidth) * 0.5f, Canvas->SizeY - 66.0f), ButtonWidth, true);
        const int64 Quote = Stage->GetBaseRepairQuote();
        if (Stage->IsBaseAlive() && (Quote > 0 || Stage->NeedsGroundRepair()))
        {
            DrawCommandButton(RepairBaseBox, FString::Format(BTB_LABEL("SiegeHUD.RepairBase"), {FString::Printf(TEXT("%lld"), Quote)}),
                FVector2D((Canvas->SizeX - ButtonWidth) * 0.5f, Canvas->SizeY - 106.0f),
                ButtonWidth, Match.CanAfford(Quote));
        }
        const FString& Status = Mode ? Mode->GetCommandStatus() : WorldMode->GetCommandStatus();
        const FString& Feedback = Stage->GetReturnCargoFailure().IsEmpty() ? Status : Stage->GetReturnCargoFailure();
        if (!Feedback.IsEmpty())
        {
            DrawText(Feedback, FLinearColor(1.0f, 0.8f, 0.45f), 24, Canvas->SizeY - 28.0f, GEngine->GetSmallFont());
        }
    }
    else
    {
        DrawBattleBar(*Stage);
    }

    DrawLootBeacons(Stage->GetLootDrops(), PanelRight, PanelBottom);
    DrawNameplates(Stage, nullptr, PanelRight, PanelBottom);
    InspectStructure(Stage->GetSpectatorShip());
    DrawDiagnosticOverlays(*Stage);
    const int32 PreviewSlot = Stage->GetPreviewHangar();
    if (PreviewSlot != LastPreviewHangar)
    {
        ResetShipPicker(*Stage, PreviewSlot);
    }
    if (bCanRefit && PreviewSlot != INDEX_NONE)
    {
        DrawShipActionsCard(*Stage);
    }
    else
    {
        if (bCanRefit)
        {
            DrawHangarMarkers(*Stage, PanelRight, PanelBottom);
        }
        DrawSpectatorPanel(*Stage);
    }
    // Tools share the ordinary HUD layer; opening them never hides or reflows other panels.
    DrawToolButtons(*Stage);
    DrawWaveClear(*Stage);
    DrawPlayerKillNotice(Stage->GetPlayerKillNotices());
}
