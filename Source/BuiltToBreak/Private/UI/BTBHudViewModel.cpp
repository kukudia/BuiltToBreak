#include "UI/BTBHudViewModel.h"
#include "UI/BTBLanguage.h"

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
    return FText::FromString(FString::Format(BTB_LABEL("HudViewModel.Hull"), {FString::Printf(TEXT("%.0f"), Snapshot.HullCurrent),
            FString::Printf(TEXT("%.0f"), FMath::Max(0.0f, Snapshot.HullMax))}));
}

FText UBTBHudViewModel::GetTargetsText() const
{
    return FText::FromString(FString::Format(BTB_LABEL("HudViewModel.Targets"), {FString::Printf(TEXT("%d"), Snapshot.TargetsDestroyed),
            FString::Printf(TEXT("%d"), FMath::Max(1, Snapshot.TargetsToWin))}));
}

FText UBTBHudViewModel::GetHoverText() const
{
    if (Snapshot.bCockpitDestroyed)
    {
        return FText::FromString(BTB_LABEL("HudViewModel.HoverOffline"));
    }
    return FText::FromString(Snapshot.bHoverPowered ? BTB_LABEL("HudViewModel.HoverOn") : BTB_LABEL("HudViewModel.HoverOff"));
}

FText UBTBHudViewModel::GetTargetText() const
{
    if (Snapshot.bCockpitDestroyed)
    {
        return FText::FromString(BTB_LABEL("HudViewModel.TrialFailed"));
    }
    if (Snapshot.bMissionComplete)
    {
        return FText::FromString(BTB_LABEL("HudViewModel.MissionComplete"));
    }
    if (!Snapshot.bHasTarget)
    {
        return FText::FromString(BTB_LABEL("HudViewModel.NextTargetInbound"));
    }
    return FText::FromString(FString::Format(BTB_LABEL("HudViewModel.MHull"), {FString::Printf(TEXT("%s"), Snapshot.bTargetLocked ? BTB_LABEL("HudViewModel.TargetLocked") : BTB_LABEL("HudViewModel.NoLock")),
            FString::Printf(TEXT("%.0f"), Snapshot.TargetDistanceM),
            FString::Printf(TEXT("%.0f"), FMath::Clamp(Snapshot.TargetHullFraction, 0.0f, 1.0f) * 100.0f)}));
}

FText UBTBHudViewModel::GetBannerText() const
{
    if (Snapshot.bCockpitDestroyed)
    {
        return FText::FromString(BTB_LABEL("HudViewModel.ShipLostPressRToRestart"));
    }
    if (Snapshot.bMissionComplete)
    {
        return FText::FromString(BTB_LABEL("HudViewModel.TrialCompletePressRToFlyAgain"));
    }
    return FText::GetEmpty();
}

FText UBTBHudViewModel::GetPromptText() const
{
    return FText::FromString(
        BTB_LABEL("HudViewModel.WasdMoveQEAltitudeSpaceHover"));
}

bool UBTBHudViewModel::IsBannerVisible() const
{
    return Snapshot.bCockpitDestroyed || Snapshot.bMissionComplete;
}
