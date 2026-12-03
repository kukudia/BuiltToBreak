// Shows deployment and wave feedback for the siege overview.
#include "Siege/UI/BTBSiegeHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Siege/BTBSiegeGameMode.h"
#include "Siege/BTBSiegeStage.h"

void ABTBSiegeHUD::DrawHUD()
{
    Super::DrawHUD();

    const ABTBSiegeGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBSiegeGameMode>();
    if (!Canvas || !Mode)
    {
        return;
    }

    const ABTBSiegeStage* Stage = Mode->GetStage();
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
            : FString::Printf(TEXT("1-%d  Deploy at bay     D  Deploy Finch     Space  Start wave"),
                Stage->GetHangarCount());
        DrawText(Controls,
            FLinearColor(0.72f, 0.82f, 0.9f), 42, 91, GEngine->GetSmallFont(), 1.15f);
    }
    const FString& Status = Mode->GetCommandStatus();
    DrawText(Status.IsEmpty() && Stage ? Stage->GetStatus() : Status,
        FLinearColor(1.0f, 0.80f, 0.45f), 42, 117, GEngine->GetSmallFont(), 1.15f);
}
