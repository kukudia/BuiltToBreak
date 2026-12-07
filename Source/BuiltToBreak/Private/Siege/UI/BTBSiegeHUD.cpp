// Draws the production exploration HUD and the siege deployment and wave feedback.
#include "Siege/UI/BTBSiegeHUD.h"

#include "DrawDebugHelpers.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/BTBSalvageSession.h"
#include "Siege/BTBSiegeGameMode.h"
#include "Siege/BTBSiegeIsland.h"
#include "Siege/BTBSiegeStage.h"
#include "Sim/BTBVehicle.h"
#include "World/BTBWorldStage.h"

namespace
{
const FName AutoDeployBox(TEXT("SiegeAutoDeploy"));
const FName StartWaveBox(TEXT("SiegeStartWave"));
const FName RepairBaseBox(TEXT("SiegeRepairBase"));
const FName AttackerSelectionBox(TEXT("SiegeAttackerSelection"));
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
const FName ShipActionsDesignBox(TEXT("SiegeShipActionsDesign"));
constexpr int32 DeployDesignsPerPage = 6;

FName DesignOptionBox(int32 Row)
{
    return FName(TEXT("SiegeDesignOption"), Row + 1);
}

FName BayBox(int32 Slot)
{
    return FName(TEXT("SiegeBay"), Slot + 1);
}

FName BayDesignBox(int32 Slot)
{
    return FName(TEXT("SiegeBayDesign"), Slot + 1);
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

const TCHAR* PhaseLabel(BTB::Siege::EPhase Phase)
{
    switch (Phase)
    {
    case BTB::Siege::EPhase::Deployment: return TEXT("Deployment");
    case BTB::Siege::EPhase::Battle: return TEXT("Battle");
    case BTB::Siege::EPhase::Returning: return TEXT("Returning");
    case BTB::Siege::EPhase::Intermission: return TEXT("Refit");
    case BTB::Siege::EPhase::Defeat: return TEXT("Defeat");
    }
    return TEXT("");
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
    DrawRect(bEnabled ? Fill : FLinearColor(0.04f, 0.08f, 0.11f, 0.94f),
        Position.X, Position.Y, Width, Height);
    DrawText(Label, bEnabled ? FLinearColor::White : FLinearColor(0.55f, 0.66f, 0.72f),
        Position.X + 8.0f, Position.Y + 5.0f, GEngine->GetSmallFont(), 1.1f);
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
        !PlayerOwner || !PlayerOwner->bShowMouseCursor || AreToolsOpen())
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
        DrawCommandButton(SceneBayBox(Slot), FString::Printf(TEXT("%s %d"), bOccupied ? TEXT("Manage") : TEXT("Deploy"),
            Slot + 1), Position, Size.X, true, FString(),
            bOccupied ? FLinearColor(0.44f, 0.21f, 0.055f, 0.98f) : FLinearColor(0.035f, 0.30f, 0.32f, 0.98f));
    }
}

void ABTBSiegeHUD::NotifyHitBoxClick(FName BoxName)
{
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
        if (BoxName == ShipActionsDesignBox)
        {
            bShipDesignDropdownOpen = !bShipDesignDropdownOpen;
            return;
        }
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
        for (int32 Row = 0; bShipDesignDropdownOpen && Row < DeployDesignsPerPage; ++Row)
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
            if (Stage->ChooseHangarDesign(Index, DesignStatus))
            {
                bShipDesignDropdownOpen = false;
                LastPreviewHangar = Stage->GetPreviewHangar();
            }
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
    if (BoxName == AutoDeployBox)
    {
        Stage->DeployDefender(INDEX_NONE, Status);
    }
    else if (BoxName == StartWaveBox)
    {
        Stage->BeginWave(Status);
    }
    else if (BoxName == RepairBaseBox)
    {
        Stage->RepairBase(Status);
    }
    else if (BoxName == AttackerSelectionBox)
    {
        Stage->CycleAttackerOption(Status);
    }
    else if (BoxName == ConfirmPreviewBox)
    {
        if (Stage->ConfirmHangarPreview(Status))
        {
            bShipDesignDropdownOpen = false;
            LastPreviewHangar = Stage->GetPreviewHangar();
        }
    }
    else if (BoxName == CancelPreviewBox)
    {
        Stage->CancelHangarPreview();
        ResetShipPicker(*Stage, INDEX_NONE);
    }
    else
    {
        int32 Slot = 0;
        while (Slot < Stage->GetHangarCount() && BoxName != BayBox(Slot) &&
            BoxName != BayDesignBox(Slot) && BoxName != BayRepairBox(Slot) &&
            BoxName != BayUndeployBox(Slot) && BoxName != SceneBayBox(Slot))
        {
            ++Slot;
        }
        if (Slot == Stage->GetHangarCount())
        {
            return;
        }
        if (BoxName == BayDesignBox(Slot))
        {
            Stage->CycleHangarDesign(Slot, Status);
        }
        else if (BoxName == BayRepairBox(Slot))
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

FBox2D ABTBSiegeHUD::DrawCombatFeed(const ABTBSiegeStage& Stage)
{
    const bool bTools = AreToolsOpen();
    const float Top = bTools ? 232.0f : 264.0f;
    constexpr float Width = 284.0f;
    constexpr float Pitch = 46.0f;
    const float Left = Canvas->SizeX - Width - 24 - (bTools ? Width + 8 : 0);
    if (Canvas->SizeX <= 880 || Left < 548.0f)
    {
        return FBox2D(ForceInit);
    }
    const double Now = GetWorld()->GetRealTimeSeconds();
    int32 Row = 0;
    for (const auto& Notice : Stage.GetCombatNotices())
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
            ? Notice.Victim.Left(22) + TEXT(" / DESTROYED")
            : Notice.Killer.Left(16) + TEXT("  >  ") + Notice.Victim.Left(22);
        DrawText(Title, FLinearColor(0.85f, 0.93f, 1.0f, Opacity),
            Left + 10, Y + 5, GEngine->GetSmallFont());
        DrawText(FString::Printf(TEXT("ENEMY DOWN  /  +%d PENDING"), Notice.Reward),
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
        if (Siege)
        {
            Siege->GatherNameplateTargets(Targets);
        }
        else
        {
            Exploration->GatherNameplateTargets(Targets);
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
            FNameplate* Old = Previous.FindByPredicate(
                [&Ship](const auto& Entry) { return Entry.Ship.Get() == &Ship; });
            FNameplate& Plate = Nameplates.AddDefaulted_GetRef();
            const auto& Damage = Ship.GetDamageModel();
            Plate.Ship = &Ship;
            Plate.Anchor = Anchor;
            if (Old)
            {
                Plate.Alpha = Old->Alpha;
                Plate.bOccluded = Old->bOccluded;
                Plate.NextOcclusionAt = Old->NextOcclusionAt;
            }
            const TCHAR* Team = Target.bFriendly ? TEXT("ALLY") : Target.bElite ? TEXT("ELITE") : TEXT("HOSTILE");
            Plate.Title = FString::Printf(TEXT("%s / %s"), Team, *Target.Name.Left(18));
            Plate.Accent = Target.bFriendly ? FLinearColor(0.40f, 0.86f, 1.0f) : Target.bElite
                ? FLinearColor(1.0f, 0.76f, 0.35f) : FLinearColor(1.0f, 0.47f, 0.38f);
            Plate.Health = Damage.GetTotalDurability();
            Plate.MaxHealth = FMath::Max(Damage.GetTotalMaxDurability(), Old ? Old->MaxHealth : 0.0f);
            Plate.Core = Damage.GetDurability(Ship.GetAssembly().CockpitPartIndex);
            Plate.MaxCore = Damage.GetMaxDurability(Ship.GetAssembly().CockpitPartIndex);
            Plate.Trail = Old ? Old->Trail : Plate.Health;
            Plate.DamageAt = Old && Plate.Health < Old->Health ? Now : Old ? Old->DamageAt : Now;
        }
        // Keep the last projection briefly when a tracked ship streams out or is destroyed.
        for (auto& Old : Previous)
        {
            if (Old.Alpha > 0.0f && Nameplates.Num() < 24 &&
                !Nameplates.ContainsByPredicate([&Old](const auto& Plate) { return Plate.Ship == Old.Ship; }))
            {
                Old.bTracked = false;
                Nameplates.Add(MoveTemp(Old));
            }
        }
    }

    constexpr float Width = 174;
    constexpr float Height = 45;
    const float ViewWidth = Canvas->SizeX;
    const FBox2D Commands(FVector2D(24, 24), FVector2D(PanelRight, PanelBottom));
    const FVector2D ObserverOrigin = ViewWidth > 880 ? FVector2D(ViewWidth - 308, 24) : FVector2D(24, 340);
    const FBox2D Feed = Siege ? DrawCombatFeed(*Siege) : FBox2D(ForceInit);
    const FBox2D Observer = Siege
        ? FBox2D(ObserverOrigin, FVector2D(ObserverOrigin.X + 284, ObserverOrigin.Y + 238)) : FBox2D(ForceInit);
    const FBox2D Drawer = AreToolsOpen() ? FBox2D(
        FVector2D(FMath::Max(0.0f, Canvas->SizeX - 308.0f), Canvas->SizeX > 880 ? 232.0f : 24.0f),
        FVector2D(FMath::Max(0.0f, Canvas->SizeX - 308.0f) + 284.0f, Canvas->SizeY)) : FBox2D(ForceInit);
    TArray<FBox2D, TInlineAllocator<24>> Placed;
    TArray<const ABTBVehicle*, TInlineAllocator<24>> VisibleShipNameplates;
    for (auto& Plate : Nameplates)
    {
        const auto* Ship = Plate.Ship.Get();
        const bool bLive = Plate.bTracked && Ship && !Ship->IsCockpitDestroyed();
        if (bLive)
        {
            Plate.Anchor = Ship->GetCockpitLocation() + FVector(0, 0, 300);
            if (Now >= Plate.NextOcclusionAt)
            {
                FCollisionQueryParams Query(SCENE_QUERY_STAT(CombatNameplate), false, Ship);
                Query.AddIgnoredActor(PlayerOwner->GetViewTarget());
                Plate.bOccluded = GetWorld()->LineTraceTestByChannel(Eye, Plate.Anchor, ECC_Visibility, Query);
                Plate.NextOcclusionAt = Now + 0.15;
            }
        }
        const FVector Anchor = Plate.Anchor;
        const bool bVisible = bLive && !Plate.bOccluded && FVector::DistSquared(Eye, Anchor) <= RangeSq;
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
        const float X = Screen.X - Width * 0.5f;
        const float Y = Screen.Y - Height;
        const FBox2D Bounds(FVector2D(X, Y), FVector2D(X + Width, Y + Height));
        if (X < 4 || Y < 4 || Bounds.Max.X > ViewWidth - 4 || Bounds.Max.Y > Canvas->SizeY - 4 ||
            Bounds.Intersect(Commands) || (Observer.bIsValid && Bounds.Intersect(Observer)) ||
            (Feed.bIsValid && Bounds.Intersect(Feed)) || (Drawer.bIsValid && Bounds.Intersect(Drawer)) ||
            Placed.ContainsByPredicate([&Bounds](const auto& Other) { return Bounds.Intersect(Other); }))
        {
            continue;
        }
        Placed.Add(Bounds);
        if (bLive && !Plate.bOccluded)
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
            ? FString::Printf(TEXT("CORE  %.0f / %.0f"), Plate.Core, Plate.MaxCore) : FString(TEXT("CORE"));
        DrawText(CoreLabel, Plate.Accent.CopyWithNewOpacity(Plate.Alpha), X + 5, Y + 29, GEngine->GetSmallFont(), 0.86f);
    }
    if (Siege)
    {
        Placed.Append({Commands, Observer, Feed, Drawer});
        DrawThreatMarkers(*Siege, VisibleShipNameplates, Placed);
    }
}

void ABTBSiegeHUD::DrawToolButtons(const ABTBSiegeStage& Stage)
{
    const bool bWide = Canvas->SizeX > 880;
    const float X = FMath::Max(0.0f, Canvas->SizeX - 308.0f);
    const float RequiredHeight = bDiagnosticsOpen ? 307.0f : 176.0f;
    const float Y = FMath::Clamp(bWide ? 232.0f : 548.0f, 24.0f,
        FMath::Max(24.0f, Canvas->SizeY - RequiredHeight));
    DrawCommandButton(PropulsionBox, bPropulsionOpen ? TEXT("Close  [F1]") : TEXT("Propulsion  [F1]"),
        FVector2D(X, Y), 140, true);
    DrawCommandButton(DiagnosticsBox, bDiagnosticsOpen ? TEXT("Close  [F2]") : TEXT("Diagnostics  [F2]"),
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
    static const TCHAR* Labels[] = {TEXT("Power coverage"), TEXT("Power connections"), TEXT("Connection status"),
        TEXT("Module durability"), TEXT("Power status"), TEXT("Flight trajectories + routes")};
    const TCHAR* Teams[] = {TEXT("ALL TEAMS"), TEXT("FRIENDLY"), TEXT("HOSTILE")};
    static_assert(UE_ARRAY_COUNT(Labels) == static_cast<int32>(EDiagnostic::Count));
    DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.94f), Origin.X, Origin.Y, Width, 262);
    DrawText(TEXT("DIAGNOSTICS"), FLinearColor(0.48f, 0.86f, 1.0f), Origin.X + 10, Origin.Y + 9,
        GEngine->GetSmallFont());
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Labels); ++Index)
    {
        const FString Label = FString::Printf(TEXT("[%s]  %s"), DiagnosticFlags[Index] ? TEXT("x") : TEXT(" "), Labels[Index]);
        DrawCommandButton(FName(TEXT("SiegeDiagnosticFlag"), Index + 1), Label,
            Origin + FVector2D(10, 30 + 30 * Index), Width - 20, true);
    }
    DrawCommandButton(DiagnosticsTeamBox, Teams[static_cast<int32>(DiagnosticTeam)],
        Origin + FVector2D(10, 216), 142, true);
    DrawCommandButton(DiagnosticsClearBox, TEXT("ALL OFF"), Origin + FVector2D(156, 216), 118, true);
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
    DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.94f), X, Top, 284, Remaining);
    DrawText(Ship ? OwnerLabel.Left(34) : FString(TEXT("NO SHIP IN FOCUS")),
        FLinearColor::White, X + 10, Top + 8, GEngine->GetSmallFont());
    if (!Ship)
    {
        DrawText(TEXT("Use Tab to select a ship"), FLinearColor::White, X + 10, Top + 29, GEngine->GetSmallFont());
        return;
    }
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(PropulsionTabs); ++Index)
    {
        DrawCommandButton(FName(TEXT("SiegePropulsionTab"), Index + 1), PropulsionTabs[Index].Label,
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
        DrawText(TEXT("No thrusters in this category"), FLinearColor::White, X + 10, Top + 68, GEngine->GetSmallFont());
        return;
    }
    const int32 PerPage = FMath::FloorToInt((Remaining - HeaderHeight - FooterHeight) / RowHeight);
    const int32 Pages = FMath::DivideAndRoundUp(Rows.Num(), PerPage);
    PropulsionPage %= Pages;
    for (int32 Index = 0; Index < PerPage && Index + PropulsionPage * PerPage < Rows.Num(); ++Index)
    {
        const auto& Row = *Rows[Index + PropulsionPage * PerPage];
        const float LineY = Top + HeaderHeight + Index * RowHeight;
        DrawText(Row.Name, FLinearColor(0.48f, 0.86f, 1.0f), X + 10, LineY, GEngine->GetSmallFont());
        DrawText(FString::Printf(TEXT("%.0f / %.0f N  /  PWR %.0f%%"), Row.CurrentNewtons, Row.MaximumNewtons,
            Row.PowerFraction * 100), FLinearColor::White, X + 10, LineY + 13, GEngine->GetSmallFont());
        DrawRect(FLinearColor(0.10f, 0.23f, 0.30f), X + 10, LineY + 28, 264, 3);
        if (Row.MaximumNewtons > 0)
        {
            DrawRect(FLinearColor(0.48f, 0.86f, 1.0f), X + 10, LineY + 28,
                264 * FMath::Clamp(Row.CurrentNewtons / Row.MaximumNewtons, 0.0f, 1.0f), 3);
        }
    }
    if (Pages > 1)
    {
        DrawCommandButton(PropulsionPageBox, FString::Printf(TEXT("Page %d / %d   >"), PropulsionPage + 1, Pages),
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
    DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.92f), X, Y, Width, Height);

    const bool bRecovering = Match.GetPhase() == BTB::Siege::EPhase::Returning;
    const bool bTimed = Clock.IsActive() && Clock.GetObservedPhase() == Match.GetPhase();
    const bool bPreparing = bTimed && Clock.GetPreparationRemainingSeconds() > 0.0;
    const int32 Remaining = bTimed
        ? FMath::CeilToInt(bPreparing ? Clock.GetPreparationRemainingSeconds() : Clock.GetRemainingSeconds())
        : 0;
    const TCHAR* Phase = bRecovering ? TEXT("RECOVERY") : bPreparing ? TEXT("PREPARING") : TEXT("BATTLE");
    const FLinearColor TimeColor = bTimed && !bPreparing && Remaining <= 15
        ? FLinearColor(1.0f, 0.52f, 0.46f) : FLinearColor(0.62f, 0.91f, 1.0f);
    DrawText(FString::Printf(TEXT("WAVE %d"), Match.GetWave()), FLinearColor(0.48f, 0.86f, 1.0f),
        X + 14.0f, Y + 8.0f, GEngine->GetMediumFont(), 1.15f);
    if (bTimed)
    {
        DrawText(FString::Printf(TEXT("%s  %02d:%02d"), Phase, Remaining / 60, Remaining % 60), TimeColor,
            X + Width - 180.0f, Y + 9.0f, GEngine->GetMediumFont(), 1.2f);
    }
    DrawText(FString::Printf(TEXT("CORE %.0f%%    HOSTILES %d    COINS %lld"),
        100.0 * Stage.GetBaseHealth() / FMath::Max(1.0f, Stage.GetBaseMaxHealth()),
        Match.GetActiveAttackers() + Match.GetPendingAttackers(), Match.GetCoins()),
        FLinearColor::White, X + 14.0f, Y + 38.0f, GEngine->GetSmallFont(), 1.1f);
    if (const FString& Weather = Stage.GetWeatherBanner(); !Weather.IsEmpty())
    {
        DrawText(Weather, FLinearColor(1.0f, 0.72f, 0.32f), X + 14.0f, Y + 57.0f,
            GEngine->GetSmallFont(), 1.1f);
    }
    else if (Stage.IsSweepActive() || Stage.IsSweepComplete())
    {
        DrawText(Stage.IsSweepActive()
            ? FString::Printf(TEXT("SALVAGE SCAN %d%%"), FMath::RoundToInt(Stage.GetSweepProgress() * 100.0f))
            : FString(TEXT("SALVAGE COMPLETE")), FLinearColor(0.32f, 1.0f, 0.85f), X + 14.0f, Y + 57.0f,
            GEngine->GetSmallFont(), 1.1f);
    }
}

void ABTBSiegeHUD::ResetShipPicker(const ABTBSiegeStage& Stage, int32 Slot)
{
    LastPreviewHangar = Slot;
    FVector Marker;
    bool bOccupied = false;
    bShipDesignDropdownOpen = Slot != INDEX_NONE && Stage.TryGetHangarMarker(Slot, Marker, bOccupied) &&
        !bOccupied && Stage.CanChangeHangarDesign(Slot);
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
    const float OpenListHeight = bShipDesignDropdownOpen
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
    const bool bCanSelect = Stage.CanChangeHangarDesign(Slot);
    const bool bSelected = Stage.HasSelectedHangarPreview();
    const bool bReplacing = bSelected && Stage.IsReplacementPreview();
    DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.96f), X, Y, Width, Height);
    DrawRect(FLinearColor(0.29f, 0.65f, 0.76f), X, Y, Width, 2.0f);
    DrawText(bReplacing ? FString::Printf(TEXT("REPLACE / HANGAR %d"), Slot + 1)
        : FString::Printf(TEXT("HANGAR %d"), Slot + 1),
        FLinearColor(0.48f, 0.86f, 1.0f), X + 14.0f, Y + 10.0f, GEngine->GetMediumFont(), 1.1f);

    FVector Marker;
    bool bOccupied = false;
    Stage.TryGetHangarMarker(Slot, Marker, bOccupied);
    const bool bShowDesign = bSelected || bOccupied;
    const int32 DesignIndex = bShowDesign ? Stage.GetHangarDesignIndex(Slot) : INDEX_NONE;
    const FString DesignName = Stage.GetDefenderOptionName(DesignIndex);
    const int32 Price = Stage.GetDefenderOptionPrice(DesignIndex);
    DrawText(TEXT("SHIP BLUEPRINT"), FLinearColor(0.70f, 0.82f, 0.90f), X + 14.0f, Y + 42.0f,
        GEngine->GetSmallFont(), 0.95f);
    DrawCardButton(ShipActionsDesignBox,
        bShowDesign ? FString::Printf(TEXT("%s  /  %d    v"), *DesignName.Left(30), Price) : TEXT("Select ship blueprint    v"),
        FVector2D(X + 14.0f, Y + 58.0f), Width - 28.0f, bCanSelect);

    if (bShowDesign)
    {
        DrawText(FString::Printf(TEXT("%d modules / %d credits"), Stage.GetDefenderOptionBlockCount(DesignIndex),
            Price), FLinearColor::White, X + 14.0f, Y + 92.0f, GEngine->GetSmallFont(), 1.0f);
        if (bReplacing)
        {
            const int64 TradeIn = Stage.GetUndeployRefund(Slot).Get(0);
            DrawText(FString::Printf(TEXT("Trade-in %lld / Net cost %lld"), TradeIn,
                FMath::Max<int64>(0, Price - TradeIn)), FLinearColor(0.62f, 0.79f, 0.87f),
                X + 14.0f, Y + 108.0f, GEngine->GetSmallFont(), 1.0f);
        }
    }

    if (bReplacing)
    {
        DrawCardButton(ConfirmPreviewBox, TEXT("CONFIRM REPLACEMENT"),
            FVector2D(X + 14.0f, Y + 132.0f + OpenListHeight), Width - 28.0f, bCanSelect);
    }
    const int64 RepairQuote = Stage.GetDefenderRepairQuote(Slot);
    DrawCardButton(BayRepairBox(Slot), RepairQuote > 0
        ? FString::Printf(TEXT("REPAIR SHIP  /  %lld"), RepairQuote) : TEXT("REPAIR SHIP  /  INTACT"),
        FVector2D(X + 14.0f, Y + 170.0f + OpenListHeight), 190.0f, RepairQuote > 0);
    const TOptional<int64> Refund = Stage.GetUndeployRefund(Slot);
    DrawCardButton(BayUndeployBox(Slot), Refund.IsSet()
        ? FString::Printf(TEXT("UNDEPLOY  /  +%lld"), Refund.GetValue()) : TEXT("UNDEPLOY SHIP"),
        FVector2D(X + 212.0f, Y + 170.0f + OpenListHeight), 194.0f, Refund.IsSet());
    DrawCardButton(CancelPreviewBox, TEXT("CLOSE"), FVector2D(X + 14.0f, Y + 208.0f + OpenListHeight),
        Width - 28.0f, true);

    if (!bShipDesignDropdownOpen)
    {
        return;
    }
    PreviewDesignPage = FMath::Clamp(PreviewDesignPage, 0, Pages - 1);
    const float ListTop = Y + 88.0f;
    const float ListHeight = 6.0f * 27.0f + 34.0f + (Pages > 1 ? 30.0f : 0.0f);
    DrawRect(FLinearColor(0.012f, 0.025f, 0.040f, 0.99f), X + 8.0f, ListTop, Width - 16.0f, ListHeight);
    DrawText(FString::Printf(TEXT("SELECT SHIP BLUEPRINT   %d / %d"), PreviewDesignPage + 1, Pages),
        FLinearColor(0.48f, 0.86f, 1.0f), X + 18.0f, ListTop + 6.0f, GEngine->GetSmallFont(), 0.95f);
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
            bFits ? TEXT("") : TEXT("   [too large]"));
        DrawCardButton(DesignOptionBox(Row), Label,
            FVector2D(X + 14.0f, ListTop + 30.0f + Row * 27.0f), Width - 28.0f, bFits && !bCurrent);
    }
    if (Pages > 1)
    {
        DrawCardButton(DesignPrevBox, TEXT("<  Previous"),
            FVector2D(X + 14.0f, ListTop + 30.0f + DeployDesignsPerPage * 27.0f), 180.0f, true);
        DrawCardButton(DesignNextBox, TEXT("Next  >"),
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
    DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.92f), X, Y, Width, 202.0f);
    DrawText(Stage.GetSpectatorShipName(), FLinearColor(0.48f, 0.86f, 1.0f), X + 14, Y + 10, GEngine->GetSmallFont(), 1.25f);
    const auto* Ship = Stage.IsFreeSpectator() ? nullptr : Stage.GetSpectatorShip();
    if (IsValid(Ship))
    {
        const auto& Health = Ship->GetDamageModel();
        DrawText(FString::Printf(TEXT("%s   Hull  %.0f / %.0f"), Stage.GetSpectatorControlLabel(),
            Health.GetTotalDurability(), Health.GetTotalMaxDurability()),
            FLinearColor::White, X + 14, Y + 34, GEngine->GetSmallFont());
    }
    else
    {
        DrawText(Stage.IsFreeSpectator() ? TEXT("RMB  Look    WASD / Q E  Fly    Wheel  Speed")
            : TEXT("TAB  Next ship / view"), FLinearColor::White, X + 14, Y + 34, GEngine->GetSmallFont());
    }
    DrawText(FString::Printf(TEXT("CORE   %.0f / %.0f"), Stage.GetBaseHealth(), Stage.GetBaseMaxHealth()),
        FLinearColor::White, X + 14, Y + 56, GEngine->GetSmallFont());
    DrawText(FString::Printf(TEXT("PENDING  +%lld    HOSTILES  %d"), Match.GetPendingCoins(),
        Match.GetPendingAttackers() + Match.GetActiveAttackers()),
        FLinearColor::White, X + 14, Y + 78, GEngine->GetSmallFont());
    if (Stage.GetPilotedShip() || Stage.GetPlayerKillCount() > 0)
    {
        DrawText(FString::Printf(TEXT("KILLS %02d"), Stage.GetPlayerKillCount()), FLinearColor::White,
            X + 196, Y + 101, GEngine->GetSmallFont());
    }
    const bool bRecovering = Match.GetPhase() == BTB::Siege::EPhase::Returning;
    if (Clock.IsActive() && Clock.GetObservedPhase() == Match.GetPhase())
    {
        const bool bPreparing = Clock.GetPreparationRemainingSeconds() > 0.0;
        const int32 Remaining = FMath::CeilToInt(bPreparing ? Clock.GetPreparationRemainingSeconds()
            : Clock.GetRemainingSeconds());
        const TCHAR* Label = bRecovering ? TEXT("RECOVERY") : bPreparing ? TEXT("PREPARING") : TEXT("BATTLE");
        const FLinearColor TimeColor = !bPreparing && Remaining <= 15
            ? FLinearColor(1.0f, 0.52f, 0.46f) : FLinearColor::White;
        DrawText(FString::Printf(TEXT("%s  %02d:%02d"), Label, Remaining / 60, Remaining % 60),
            TimeColor, X + 14, Y + 101, GEngine->GetSmallFont());
        if (bRecovering && Remaining > 0)
        {
            DrawText(FString::Printf(TEXT("MOVEMENT CHECK  %.0fs"), Clock.GetStallRemainingSeconds()),
                FLinearColor(1.0f, 0.72f, 0.32f), X + 14, Y + 122, GEngine->GetSmallFont());
        }
    }
    const bool bPiloting = Stage.GetPilotedShip() != nullptr;
    DrawCommandButton(SpectatorNextBox, bPiloting ? TEXT("RETURN TO OVERVIEW  [TAB]") : TEXT("NEXT SHIP / OVERVIEW  [TAB]"),
        FVector2D(X + 14, Y + 149), Width - 28, true);
    if (Match.GetPhase() == BTB::Siege::EPhase::Battle)
    {
        DrawText(bPiloting ? TEXT("WASD Fly   Q/E Lift   Shift Brake") : TEXT("Double-click an allied ship to fly"),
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
    DrawText(TEXT("SIEGE LOST"), FLinearColor(1.0f, 0.55f, 0.48f), X + 20, Y + 20,
        GEngine->GetMediumFont(), 1.3f);
    DrawText(Stage.GetStatus(), FLinearColor::White, X + 20, Y + 54, GEngine->GetSmallFont(), 1.2f);
    DrawText(Stage.GetBaseDisplayName(), FLinearColor::White, X + 20, Y + 77, GEngine->GetSmallFont(), 1.2f);
    DrawText(FString::Printf(TEXT("WAVE %d    |    %d CLEARED    |    %lld CREDITS"), Stage.GetMatch().GetWave(),
        Stage.GetReturnSettlements(), Stage.GetMatch().GetCoins()), FLinearColor::White,
        X + 20, Y + 103, GEngine->GetSmallFont(), 1.15f);
    DrawCommandButton(RestartSiegeBox, TEXT("RETRY  [R]"), FVector2D(X + 20, Y + 137), 160.0f, true);
    if (bCanReturnToMenu)
    {
        DrawCommandButton(LeaveSiegeBox, TEXT("MAIN MENU  [ESC]"), FVector2D(X + 190, Y + 137), 180.0f, true);
    }
}

void ABTBSiegeHUD::DrawWaveClear(const ABTBSiegeStage& Stage)
{
    const float Age = static_cast<float>(Stage.GetWaveClearAge());
    if (Age < 0.0f || Age >= 1.8f)
    {
        return;
    }
    const float Alpha = FMath::Clamp((1.8f - Age) * 2.0f, 0.0f, 1.0f);
    const float Scale = FMath::Lerp(2.5f, 2.0f, FMath::Clamp(Age * 4.0f, 0.0f, 1.0f));
    float Width = 0.0f;
    float Height = 0.0f;
    GetTextSize(TEXT("CLEAR"), Width, Height, GEngine->GetMediumFont(), Scale);
    const FVector2D Position((Canvas->SizeX - Width) * 0.5f, Canvas->SizeY * 0.40f - Height * 0.5f);
    DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, Alpha * 0.86f),
        Position.X - 24.0f, Position.Y - 10.0f, Width + 48.0f, Height + 20.0f);
    DrawText(TEXT("CLEAR"), FLinearColor(0.53f, 0.96f, 0.74f, Alpha),
        Position.X, Position.Y, GEngine->GetMediumFont(), Scale);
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
    const float CenterX = Canvas->SizeX * 0.5f - (AreToolsOpen() && Canvas->SizeX > 880 ? 110.0f : 0.0f);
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
        DrawRect(Fraction > 0.35f ? FLinearColor(0.48f, 0.86f, 1.0f) : FLinearColor(1.0f, 0.39f, 0.32f),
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
            DrawText(TEXT("COCKPIT DESTROYED"), FLinearColor(1.0f, 0.39f, 0.32f),
                X + 20.0f, Y + 16.0f, GEngine->GetMediumFont());
            DrawText(TEXT("Cargo is lost. Esc returns to Workshop."), FLinearColor::White,
                X + 20.0f, Y + 50.0f, GEngine->GetSmallFont());
            DrawCommandButton(TEXT("ExplorationRespawn"), TEXT("RESPAWN  [R]"),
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
        DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.92f), 24, 24, 680, PanelHeight);
        DrawText(bExploring ? TEXT("EXPLORATION") : TEXT("PLAY MODE"), FLinearColor(0.48f, 0.86f, 1.0f),
            42, 36, GEngine->GetMediumFont());
        DrawText(bExploring ? TEXT("WASD  Fly    Q/E  Lift    Z/X  Dig/build    P / Esc  Workshop    M  Siege")
            : TEXT("Esc  Main menu"), FLinearColor::White, 42, 65, GEngine->GetSmallFont(), 1.2f);
        if (bExploring)
        {
            const bool bPointerReleased = PlayerOwner && PlayerOwner->bShowMouseCursor;
            DrawText(bPropulsionOpen ? TEXT("F1 / F2  Switch panel    Esc  Close panel") :
                bPointerReleased ? TEXT("Pointer free    Release Alt to aim    F1  Thrusters    F2  Debug") :
                TEXT("LMB  Fire    RMB  Orbit    Wheel  Zoom    Alt  Pointer    F1  Thrusters    F2  Debug"),
                FLinearColor(0.72f, 0.82f, 0.9f),
                42, 91, GEngine->GetSmallFont(), 1.2f);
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
            DrawDurabilityRow(TEXT("HULL"), Damage.GetTotalDurability(), Damage.GetTotalMaxDurability(), Top);
            DrawDurabilityRow(TEXT("COCKPIT"), Damage.GetDurability(CockpitIndex),
                Damage.GetMaxDurability(CockpitIndex), Top + 26.0f);
        }
        if (bExploring && WorldStage)
        {
            using BTB::Salvage::ECargoKind;
            const auto& Salvage = WorldStage->GetSalvage();
            DrawText(FString::Printf(TEXT("Cargo   %d coins  |  %d tech  |  %d parts"),
                Salvage.CountRetainedCargo(ECargoKind::Coins), Salvage.CountRetainedCargo(ECargoKind::Technology),
                Salvage.CountRetainedCargo(ECargoKind::SpecialPart)), FLinearColor::White, 42,
                (bShowWeather ? 169 : 143) + DurabilityHeight, GEngine->GetSmallFont(), 1.2f);
        }
        if (Outpost.IsSet())
        {
            const FString Label = FString::Printf(TEXT("%s  |  %.0f m  |  Guards %d/%d  |  Turrets %d%s"),
                *Outpost->Name.Left(26), Outpost->DistanceCm / 100.0, Outpost->Remaining, Outpost->Total,
                Outpost->Emplacements, Outpost->IsCleared() ? TEXT("  |  CLEARED") : TEXT(""));
            DrawText(Label, Outpost->IsCleared() ? FLinearColor(0.50f, 0.93f, 0.64f) :
                FLinearColor(1, 0.69f, 0.40f), 42, (bShowWeather ? 197 : 171) + DurabilityHeight,
                GEngine->GetSmallFont(), 1.2f);
        }
        if (bExploring && WorldStage)
        {
            DrawNameplates(nullptr, WorldStage, 704.0f, 24.0f + PanelHeight);
            DrawExplorationDiagnostics(*PlayerShip);
            const auto& Notices = WorldStage->GetPlayerKillNotices();
            if (Notices.GetCount() > 0)
            {
                DrawText(FString::Printf(TEXT("KILLS %02d"), Notices.GetCount()), FLinearColor::White,
                    604.0f, 37.0f, GEngine->GetSmallFont(), 1.2f);
            }
            DrawPlayerKillNotice(Notices);
        }
        if (bExploring)
        {
            const double Top = Canvas->SizeX >= 1032 ? 24.0 :
                FMath::Clamp(PanelHeight + 32.0, 24.0, FMath::Max(24.0, Canvas->SizeY - 212.0));
            const FVector2D Origin(FMath::Max(24.0, Canvas->SizeX - 308.0), Top);
            DrawCommandButton(PropulsionBox, bPropulsionOpen ? TEXT("Close  [F1]") : TEXT("Thrusters  [F1]"),
                Origin, 140.0f, true);
            DrawCommandButton(DiagnosticsBox, bDiagnosticsOpen ? TEXT("Close  [F2]") : TEXT("Debug  [F2]"),
                Origin + FVector2D(144.0f, 0.0f), 140.0f, true);
            if (bPropulsionOpen)
            {
                DrawPropulsion(PlayerShip, TEXT("PLAYER SHIP / PILOT"), Origin + FVector2D(0, 30));
            }
            else if (bDiagnosticsOpen)
            {
                DrawDiagnostics(Origin + FVector2D(0, 30), 284.0f);
            }
        }
        return;
    }
    constexpr float CommandPanelWidth = 520.0f;
    const bool bReady = Stage && Stage->IsStageReady();
    if (!bReady || Stage->GetMatch().GetPhase() == BTB::Siege::EPhase::Defeat)
    {
        CloseTools();
    }
    if (bReady && Stage->GetMatch().GetPhase() == BTB::Siege::EPhase::Defeat)
    {
        DrawSiegeDefeat(*Stage, WorldMode != nullptr);
        return;
    }
    const bool bShowWaveWeather = bReady && !Stage->GetWeatherBanner().IsEmpty();
    const bool bCanRefit = bReady && Stage->GetMatch().CanRefit();
    if (bReady && !bCanRefit)
    {
        // Wave in progress: the deployment panel is gone and the timer owns the top of the screen.
        DrawBattleBar(*Stage);
        DrawLootBeacons(Stage->GetLootDrops(), 24.0f + CommandPanelWidth, 110.0f);
        DrawNameplates(Stage, nullptr, 24.0f + CommandPanelWidth, 110.0f);
        DrawDiagnosticOverlays(*Stage);
        DrawSpectatorPanel(*Stage);
        DrawToolButtons(*Stage);
        DrawWaveClear(*Stage);
        DrawPlayerKillNotice(Stage->GetPlayerKillNotices());
        return;
    }
    const int32 PreviewSlot = bCanRefit ? Stage->GetPreviewHangar() : INDEX_NONE;
    if (PreviewSlot != LastPreviewHangar)
    {
        ResetShipPicker(*Stage, PreviewSlot);
    }
    TArray<int32, TInlineAllocator<6>> DamagedBays;
    TArray<TPair<int32, int64>, TInlineAllocator<6>> RefundableBays;
    if (bCanRefit)
    {
        for (int32 Slot = 0; Slot < Stage->GetHangarCount(); ++Slot)
        {
            // This berth's actions belong to the preview card while it is open.
            if (Slot == PreviewSlot)
            {
                continue;
            }
            if (Stage->GetDefenderRepairQuote(Slot) > 0)
            {
                DamagedBays.Add(Slot);
            }
            if (const TOptional<int64> Refund = Stage->GetUndeployRefund(Slot); Refund.IsSet())
            {
                RefundableBays.Emplace(Slot, Refund.GetValue());
            }
        }
    }
    const float RefitRows = bCanRefit
        ? 30.0f * (1 + FMath::DivideAndRoundUp(DamagedBays.Num() + RefundableBays.Num(), 3)) : 0.0f;
    const float RefitRowHeight = RefitRows;
    const float BasePanelBottom = bReady ? (WorldMode ? 310.f : 269.f) + RefitRowHeight : 105.f;
    const float PanelBottom = BasePanelBottom + (bShowWaveWeather ? 26.0f : 0.0f);
    if (bReady)
    {
        DrawLootBeacons(Stage->GetLootDrops(), 24.0f + CommandPanelWidth, PanelBottom);
    }
    DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.92f), 24, 24, CommandPanelWidth, PanelBottom - 24.0f);
    DrawText(bReady ? Stage->GetBaseDisplayName().ToUpper() : FString(TEXT("SIEGE")),
        FLinearColor(0.48f, 0.86f, 1.0f), 42, 36, GEngine->GetMediumFont());
    if (Stage && Stage->IsStageReady())
    {
        const auto& Match = Stage->GetMatch();
        const FString Counters = FString::Printf(TEXT("%s  |  Wave %d  |  %lld coins  |  Core %.0f%%  |  Ships %d"),
            PhaseLabel(Match.GetPhase()), Match.GetWave(), Match.GetCoins(),
            100.0 * Stage->GetBaseHealth() / FMath::Max(1.0f, Stage->GetBaseMaxHealth()),
            Stage->GetDeployedCount());
        DrawText(Counters, FLinearColor::White, 42, 63, GEngine->GetSmallFont(), 1.25f);
        DrawText(FString::Printf(TEXT("Design   %s    |    %d coins per ship"), *Stage->GetDefenderDisplayName(),
            Stage->GetDefenderPrice()), FLinearColor::White, 42, 87, GEngine->GetSmallFont(), 1.15f);
        for (int32 Slot = 0; Slot < Stage->GetHangarCount(); ++Slot)
        {
            const FVector2D Position(42.0f + (Slot % 3) * 162.0f, 111.0f + (Slot / 3) * 45.0f);
            DrawCommandButton(BayBox(Slot),
                FString::Printf(TEXT("%d  %s"), Slot + 1, *Stage->GetHangarLabel(Slot)),
                Position, bCanRefit ? 126.0f : 154.0f, bCanRefit,
                Stage->GetHangarStatus(Slot));
            if (bCanRefit)
            {
                DrawCommandButton(BayDesignBox(Slot), TEXT(">"), Position + FVector2D(126.0f, 0.0f), 28.0f,
                    Stage->CanChangeHangarDesign(Slot));
            }
        }
        if (bCanRefit)
        {
            DrawCommandButton(AutoDeployBox, TEXT("D  Auto-deploy"), FVector2D(42, 201), 154.0f, true);
            DrawCommandButton(StartWaveBox, TEXT("Space  Start wave"), FVector2D(204, 201), 154.0f, true);
            const int64 RepairQuote = Stage->GetBaseRepairQuote();
            if (RepairQuote > 0 || Stage->NeedsGroundRepair())
            {
                DrawCommandButton(RepairBaseBox, FString::Printf(TEXT("Repair  %lld coins"), RepairQuote),
                    FVector2D(366, 201), 154.0f, Match.CanAfford(RepairQuote));
            }
            const FString EnemyLabel = FString::Printf(TEXT("Enemy: %s%s"), *Stage->GetAttackerSelectionName(),
                Match.IsNextWaveElite() ? TEXT("   |   Elite wave selects the heaviest") : TEXT(""));
            if (Stage->GetPreviewHangar() == INDEX_NONE)
            {
                DrawCommandButton(AttackerSelectionBox, EnemyLabel, FVector2D(42, 231), 478.0f,
                    Stage->GetAttackerOptionCount() > 1);
            }
            for (int32 Index = 0; Index < DamagedBays.Num(); ++Index)
            {
                const int32 Slot = DamagedBays[Index];
                const int64 Price = Stage->GetDefenderRepairQuote(Slot);
                DrawCommandButton(BayRepairBox(Slot), FString::Printf(TEXT("Refit %d  /  %lld coins"), Slot + 1, Price),
                    FVector2D(42.0f + (Index % 3) * 162.0f, 261.0f + (Index / 3) * 30.0f), 154.0f,
                    Match.CanAfford(Price));
            }
            for (int32 Index = 0; Index < RefundableBays.Num(); ++Index)
            {
                const auto& Entry = RefundableBays[Index];
                const int32 Cell = DamagedBays.Num() + Index;
                DrawCommandButton(BayUndeployBox(Entry.Key),
                    FString::Printf(TEXT("Undeploy %d  /  +%lld"), Entry.Key + 1, Entry.Value),
                    FVector2D(42.0f + (Cell % 3) * 162.0f, 261.0f + (Cell / 3) * 30.0f), 154.0f, true);
            }
        }
        else
        {
            DrawText(FString::Printf(TEXT("Defender hits %d    |    Cockpits destroyed %d"),
                Stage->GetDefenderHitCount(), Stage->GetCockpitBurstCount()),
                FLinearColor(0.62f, 0.79f, 0.87f), 42, 206, GEngine->GetSmallFont(), 1.15f);
        }
    }
    const FString& Status = Mode ? Mode->GetCommandStatus() : WorldMode->GetCommandStatus();
    const FString Feedback = !Status.IsEmpty() ? Status
        : Stage && !Stage->GetReturnCargoFailure().IsEmpty() ? Stage->GetReturnCargoFailure()
        : Stage ? Stage->GetStatus() : FString();
    DrawText(Feedback,
        FLinearColor(1.0f, 0.80f, 0.45f), 42, bReady ? 236.0f + RefitRowHeight : 65.0f,
        GEngine->GetSmallFont(), 1.15f);
    if (bShowWaveWeather)
    {
        DrawText(Stage->GetWeatherBanner(), FLinearColor(1.0f, 0.72f, 0.32f),
            42, BasePanelBottom - 5.0f, GEngine->GetSmallFont(), 1.3f);
    }
    // Inter-wave salvage scan: the band sweeps the field while the status panel reports progress.
    if (Stage && (Stage->IsSweepActive() || Stage->IsSweepComplete()))
    {
        const FString SweepText = Stage->IsSweepActive()
            ? FString::Printf(TEXT("SALVAGE SCAN   WAVE %d   %d%%   %d WRECKS / %d MODULES   %d RETAINED"),
                Stage->GetMatch().GetWave(), FMath::RoundToInt(Stage->GetSweepProgress() * 100.0f),
                Stage->GetSweepRetiredGroups(), Stage->GetSweepRetiredModules(), Stage->GetSweepPendingGroups())
            : FString::Printf(TEXT("SALVAGE COMPLETE   %d WRECKS / %d MODULES   FRIENDLY WRECKS PRESERVED"),
                Stage->GetSweepRetiredGroups(), Stage->GetSweepRetiredModules());
        DrawText(SweepText, FLinearColor(0.32f, 1.0f, 0.85f), 42, 252.0f + RefitRowHeight,
            GEngine->GetSmallFont(), 1.15f);
        if (const ABTBSiegeIsland* Ground = Stage->GetIsland(); Ground && Ground->IsGenerated())
        {
            const auto& Bounds = Ground->GetPlayableBounds();
            const FVector Min(Bounds.CenterCm.X - Bounds.HalfCm.X, Bounds.CenterCm.Y - Bounds.HalfCm.Y,
                Bounds.CenterCm.Z + 40.0);
            const FVector Max(Bounds.CenterCm.X + Bounds.HalfCm.X, Bounds.CenterCm.Y + Bounds.HalfCm.Y,
                Bounds.CenterCm.Z + 40.0);
            if (Stage->IsSweepActive())
            {
                const double BandY = Stage->GetSweepBandYCm();
                DrawDebugLine(GetWorld(), FVector(Min.X, BandY, Min.Z), FVector(Max.X, BandY, Min.Z),
                    FColor(80, 255, 220), false, -1.0f, 0, 4.0f);
            }
            const FColor Perimeter(60, 170, 160);
            DrawDebugLine(GetWorld(), Min, FVector(Max.X, Min.Y, Min.Z), Perimeter, false, -1.0f, 0, 2.0f);
            DrawDebugLine(GetWorld(), FVector(Max.X, Min.Y, Min.Z), Max, Perimeter, false, -1.0f, 0, 2.0f);
            DrawDebugLine(GetWorld(), Max, FVector(Min.X, Max.Y, Min.Z), Perimeter, false, -1.0f, 0, 2.0f);
            DrawDebugLine(GetWorld(), FVector(Min.X, Max.Y, Min.Z), Min, Perimeter, false, -1.0f, 0, 2.0f);
        }
    }    if (WorldMode && Stage && Stage->IsStageReady())
    {
        DrawText(FString::Printf(TEXT("Salvage held   Parts %d   |   Coins %d   |   Collectors %d"),
            Stage->GetSalvageStoredSpecialCount(), Stage->GetSalvageStoredCoinCount(), Stage->GetSalvageBotCount()),
            FLinearColor::White, 42, 263 + RefitRowHeight, GEngine->GetSmallFont(), 1.15f);
        DrawText(TEXT("N  Explore     Esc  Main menu"), FLinearColor::White, 42, 285 + RefitRowHeight,
            GEngine->GetSmallFont(), 1.15f);
    }
    if (bReady)
    {
        DrawNameplates(Stage, nullptr, 24.0f + CommandPanelWidth, PanelBottom);
        DrawHangarMarkers(*Stage, 24.0f + CommandPanelWidth, PanelBottom);
        DrawDiagnosticOverlays(*Stage);
        if (Stage->GetPreviewHangar() != INDEX_NONE)
        {
            // The hangar camera keeps its view; the card takes over the right side.
            DrawShipActionsCard(*Stage);
        }
        else
        {
            DrawSpectatorPanel(*Stage);
            DrawToolButtons(*Stage);
        }
        DrawWaveClear(*Stage);
        DrawPlayerKillNotice(Stage->GetPlayerKillNotices());
    }
}
