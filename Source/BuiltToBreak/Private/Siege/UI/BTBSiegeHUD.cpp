// Draws the production exploration HUD and the siege deployment and wave feedback.
#include "Siege/UI/BTBSiegeHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/BTBSalvageSession.h"
#include "Siege/BTBSiegeGameMode.h"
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
const FName SpectatorNextBox(TEXT("SiegeSpectatorNext"));
const FName RestartSiegeBox(TEXT("SiegeRestart"));
const FName LeaveSiegeBox(TEXT("SiegeLeave"));

FName BayBox(int32 Slot)
{
    return FName(TEXT("SiegeBay"), Slot + 1);
}

FName BayDesignBox(int32 Slot)
{
    return FName(TEXT("SiegeBayDesign"), Slot + 1);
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

void ABTBSiegeHUD::DrawCommandButton(FName Name, const FString& Label, const FVector2D& Position, float Width,
    bool bEnabled, const FString& Detail)
{
    const float Height = Detail.IsEmpty() ? 26.0f : 41.0f;
    DrawRect(bEnabled ? FLinearColor(0.055f, 0.24f, 0.33f, 0.98f) : FLinearColor(0.04f, 0.08f, 0.11f, 0.94f),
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
        AddHitBox(Position, FVector2D(Width, Height), Name, true);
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
        Stage->ConfirmHangarPreview(Status);
    }
    else if (BoxName == CancelPreviewBox)
    {
        Stage->CancelHangarPreview();
    }
    else
    {
        int32 Slot = 0;
        while (Slot < Stage->GetHangarCount() && BoxName != BayBox(Slot) && BoxName != BayDesignBox(Slot))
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
        else
        {
            Stage->PreviewHangarDesign(Slot, Status);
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
        DrawText(Stage.IsFreeSpectator() ? TEXT("WASD / Q E    Right drag to look") : TEXT("V  Free camera"),
            FLinearColor::White, X + 14, Y + 34, GEngine->GetSmallFont());
    }
    DrawText(FString::Printf(TEXT("CORE   %.0f / %.0f"), Stage.GetBaseHealth(), Stage.GetBaseMaxHealth()),
        FLinearColor::White, X + 14, Y + 56, GEngine->GetSmallFont());
    DrawText(FString::Printf(TEXT("PENDING  +%lld    HOSTILES  %d"), Match.GetPendingCoins(),
        Match.GetPendingAttackers() + Match.GetActiveAttackers()),
        FLinearColor::White, X + 14, Y + 78, GEngine->GetSmallFont());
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
        const bool bExploring = IsValid(WorldMode->GetPlayerVehicle());
        const FString& WeatherBanner = WorldMode->GetWeatherBanner();
        const bool bShowWeather = bExploring && !WeatherBanner.IsEmpty();
        const float PanelHeight = bShowWeather ? 180 : bExploring ? 152 : 102;
        if (const auto* WorldStage = WorldMode->GetStage(); bExploring && WorldStage)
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
            DrawText(TEXT("Right drag  Orbit    Wheel  Zoom"), FLinearColor(0.72f, 0.82f, 0.9f),
                42, 91, GEngine->GetSmallFont(), 1.2f);
        }
        const FString& Status = WorldMode->GetCommandStatus().IsEmpty()
            ? WorldMode->GetModeFlow().GetStatus() : WorldMode->GetCommandStatus();
        DrawText(Status, FLinearColor(1.0f, 0.80f, 0.45f), 42, bExploring ? 117 : 91, GEngine->GetSmallFont(), 1.2f);
        if (bShowWeather)
        {
            DrawText(WeatherBanner, FLinearColor(1.0f, 0.72f, 0.32f), 42, 143, GEngine->GetSmallFont(), 1.3f);
        }
        if (const auto* WorldStage = WorldMode->GetStage(); bExploring && WorldStage)
        {
            using BTB::Salvage::ECargoKind;
            const auto& Salvage = WorldStage->GetSalvage();
            DrawText(FString::Printf(TEXT("Cargo   %d coins  |  %d tech  |  %d parts"),
                Salvage.CountRetainedCargo(ECargoKind::Coins), Salvage.CountRetainedCargo(ECargoKind::Technology),
                Salvage.CountRetainedCargo(ECargoKind::SpecialPart)), FLinearColor::White, 42,
                bShowWeather ? 169 : 143, GEngine->GetSmallFont(), 1.2f);
        }
        return;
    }
    constexpr float CommandPanelWidth = 520.0f;
    const bool bReady = Stage && Stage->IsStageReady();
    if (bReady && Stage->GetMatch().GetPhase() == BTB::Siege::EPhase::Defeat)
    {
        DrawSiegeDefeat(*Stage, WorldMode != nullptr);
        return;
    }
    const bool bShowWaveWeather = bReady && !Stage->GetWeatherBanner().IsEmpty();
    const bool bCanRefit = bReady && Stage->GetMatch().CanRefit();
    const float RefitRowHeight = bCanRefit ? 30.0f : 0.0f;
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
            if (Stage->GetPreviewHangar() != INDEX_NONE)
            {
                DrawCommandButton(ConfirmPreviewBox, Stage->IsReplacementPreview()
                    ? TEXT("Replace ship  [Enter]") : TEXT("Deploy ship  [Enter]"), FVector2D(42, 231), 235.0f, true);
                DrawCommandButton(CancelPreviewBox, TEXT("Cancel  [Backspace]"), FVector2D(285, 231), 235.0f, true);
            }
            else
            {
                DrawCommandButton(AttackerSelectionBox, EnemyLabel, FVector2D(42, 231), 478.0f,
                    Stage->GetAttackerOptionCount() > 1);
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
    if (WorldMode && Stage && Stage->IsStageReady())
    {
        DrawText(FString::Printf(TEXT("Salvage held   Parts %d   |   Coins %d   |   Collectors %d"),
            Stage->GetSalvageStoredSpecialCount(), Stage->GetSalvageStoredCoinCount(), Stage->GetSalvageBotCount()),
            FLinearColor::White, 42, 263 + RefitRowHeight, GEngine->GetSmallFont(), 1.15f);
        DrawText(TEXT("N  Explore     Esc  Main menu"), FLinearColor::White, 42, 285 + RefitRowHeight,
            GEngine->GetSmallFont(), 1.15f);
    }
    if (bReady)
    {
        DrawSpectatorPanel(*Stage);
        DrawWaveClear(*Stage);
    }
}
