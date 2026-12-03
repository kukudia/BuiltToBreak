#include "UI/BTBHudViewModel.h"

void UBTBHudViewModel::Refresh(const FBTBHudSnapshot& InSnapshot)
{
    Snapshot = InSnapshot;
    MarkChanged();
}

float UBTBHudViewModel::GetHullFraction() const
{
    return Snapshot.HullMax > 0.0f ? FMath::Clamp(Snapshot.HullCurrent / Snapshot.HullMax, 0.0f, 1.0f) : 0.0f;
}

FText UBTBHudViewModel::GetHullText() const
{
    return FText::FromString(FString::Printf(TEXT("HULL  %.0f / %.0f"), Snapshot.HullCurrent,
        FMath::Max(0.0f, Snapshot.HullMax)));
}

FText UBTBHudViewModel::GetTargetsText() const
{
    return FText::FromString(FString::Printf(TEXT("TARGETS  %d / %d"), Snapshot.TargetsDestroyed,
        FMath::Max(1, Snapshot.TargetsToWin)));
}

FText UBTBHudViewModel::GetHoverText() const
{
    if (Snapshot.bCockpitDestroyed)
    {
        return FText::FromString(TEXT("HOVER  OFFLINE"));
    }
    return FText::FromString(Snapshot.bHoverPowered ? TEXT("HOVER  ON") : TEXT("HOVER  OFF"));
}

FText UBTBHudViewModel::GetTargetText() const
{
    if (Snapshot.bCockpitDestroyed)
    {
        return FText::FromString(TEXT("TRIAL FAILED"));
    }
    if (Snapshot.bMissionComplete)
    {
        return FText::FromString(TEXT("MISSION COMPLETE"));
    }
    if (!Snapshot.bHasTarget)
    {
        return FText::FromString(TEXT("NEXT TARGET INBOUND"));
    }
    return FText::FromString(FString::Printf(TEXT("%s   %.0f m   HULL %.0f%%"),
        Snapshot.bTargetLocked ? TEXT("TARGET LOCKED") : TEXT("NO LOCK"), Snapshot.TargetDistanceM,
        FMath::Clamp(Snapshot.TargetHullFraction, 0.0f, 1.0f) * 100.0f));
}

FText UBTBHudViewModel::GetBannerText() const
{
    if (Snapshot.bCockpitDestroyed)
    {
        return FText::FromString(TEXT("SHIP LOST  |  PRESS R TO RESTART"));
    }
    if (Snapshot.bMissionComplete)
    {
        return FText::FromString(TEXT("TRIAL COMPLETE  |  PRESS R TO FLY AGAIN"));
    }
    return FText::GetEmpty();
}

FText UBTBHudViewModel::GetPromptText() const
{
    return FText::FromString(
        TEXT("WASD MOVE   Q/E ALTITUDE   SPACE HOVER   SHIFT BRAKE   RMB VIEW   LMB FIRE   R RESTART   ESC MENU"));
}

bool UBTBHudViewModel::IsBannerVisible() const
{
    return Snapshot.bCockpitDestroyed || Snapshot.bMissionComplete;
}
