// Shows deployment and wave feedback for the siege overview.
#include "Siege/UI/BTBSiegeHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Siege/BTBSiegeGameMode.h"
#include "Siege/BTBSiegeStage.h"
#include "Sim/BTBVehicle.h"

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
        const bool bExploring = IsValid(WorldMode->GetPlayerVehicle());
        DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.92f), 24, 24, 680, bExploring ? 126 : 102);
        DrawText(bExploring ? TEXT("EXPLORATION") : TEXT("PLAY MODE"), FLinearColor(0.48f, 0.86f, 1.0f),
            42, 36, GEngine->GetMediumFont());
        DrawText(bExploring ? TEXT("WASD  Fly    Q/E  Lift    Z/X  Dig/build    M  Siege    Esc  Main menu")
            : TEXT("Esc  Main menu"), FLinearColor::White, 42, 65, GEngine->GetSmallFont(), 1.2f);
        if (bExploring)
        {
            DrawText(TEXT("Right drag  Orbit    Wheel  Zoom"), FLinearColor(0.72f, 0.82f, 0.9f),
                42, 91, GEngine->GetSmallFont(), 1.2f);
        }
        const FString Warning = WorldMode->GetWeatherWarning();
        const FString Status = WorldMode->GetCommandStatus().IsEmpty()
            ? (Warning.IsEmpty() ? WorldMode->GetModeFlow().GetStatus() : Warning) : WorldMode->GetCommandStatus();
        DrawText(Status, FLinearColor(1.0f, 0.80f, 0.45f), 42, bExploring ? 117 : 91, GEngine->GetSmallFont(), 1.2f);
        return;
    }
    DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.92f), 24, 24, 640, 126);
    DrawText(TEXT("MERIDIAN AIRWORKS"), FLinearColor(0.48f, 0.86f, 1.0f), 42, 36, GEngine->GetMediumFont());
    if (Stage && Stage->IsStageReady())
    {
        const auto& Match = Stage->GetMatch();
        const FString Counters = FString::Printf(TEXT("Wave %d   |   %lld coins   |   Core %.0f%%   |   Ships %d"),
            Match.GetWave(), Match.GetCoins(), 100.0 * Stage->GetBaseHealth() / FMath::Max(1.0f, Stage->GetBaseMaxHealth()),
            Stage->GetDeployedCount());
        DrawText(Counters, FLinearColor::White, 42, 63, GEngine->GetSmallFont(), 1.25f);
        const FString Controls = Match.GetPhase() == BTB::Siege::EPhase::Defeat
            ? TEXT("R  Restart siege")
            : FString::Printf(TEXT("1-%d  Deploy at bay     D  Auto-deploy     Space  Start wave"),
                Stage->GetHangarCount());
        DrawText(Controls,
            FLinearColor(0.72f, 0.82f, 0.9f), 42, 91, GEngine->GetSmallFont(), 1.15f);
    }
    const FString& Status = Mode ? Mode->GetCommandStatus() : WorldMode->GetCommandStatus();
    const FString Feedback = !Status.IsEmpty() ? Status : Stage ? Stage->GetStatus() : FString();
    DrawText(Feedback,
        FLinearColor(1.0f, 0.80f, 0.45f), 42, 117, GEngine->GetSmallFont(), 1.15f);
    if (WorldMode && Stage)
    {
        DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.92f), 24, 150, 640, 60);
        DrawText(FString::Printf(TEXT("Salvage held   Parts %d   |   Coins %d   |   Collectors %d"),
            Stage->GetSalvageStoredSpecialCount(), Stage->GetSalvageStoredCoinCount(), Stage->GetSalvageBotCount()),
            FLinearColor::White, 42, 153, GEngine->GetSmallFont(), 1.15f);
        DrawText(TEXT("N  Explore     Esc  Main menu"), FLinearColor::White, 42, 179, GEngine->GetSmallFont(), 1.15f);
    }
}
