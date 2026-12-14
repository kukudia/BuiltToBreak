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
    return FText::FromString(BTB_FORMAT("HULL  %.0f / %.0f", "船体  %.0f / %.0f", Snapshot.HullCurrent,
        FMath::Max(0.0f, Snapshot.HullMax)));
}

FText UBTBHudViewModel::GetTargetsText() const
{
    return FText::FromString(BTB_FORMAT("TARGETS  %d / %d", "目标  %d / %d", Snapshot.TargetsDestroyed,
        FMath::Max(1, Snapshot.TargetsToWin)));
}

FText UBTBHudViewModel::GetHoverText() const
{
    if (Snapshot.bCockpitDestroyed)
    {
        return FText::FromString(BTB_TEXT("HOVER  OFFLINE", "悬停  离线"));
    }
    return FText::FromString(Snapshot.bHoverPowered ? BTB_TEXT("HOVER  ON", "悬停  开") : BTB_TEXT("HOVER  OFF", "悬停  关"));
}

FText UBTBHudViewModel::GetTargetText() const
{
    if (Snapshot.bCockpitDestroyed)
    {
        return FText::FromString(BTB_TEXT("TRIAL FAILED", "试飞失败"));
    }
    if (Snapshot.bMissionComplete)
    {
        return FText::FromString(BTB_TEXT("MISSION COMPLETE", "任务完成"));
    }
    if (!Snapshot.bHasTarget)
    {
        return FText::FromString(BTB_TEXT("NEXT TARGET INBOUND", "下一个目标正在接近"));
    }
    return FText::FromString(BTB_FORMAT("%s   %.0f m   HULL %.0f%%", "%s   %.0f 米   船体 %.0f%%",
        Snapshot.bTargetLocked ? BTB_TEXT("TARGET LOCKED", "已锁定目标") : BTB_TEXT("NO LOCK", "未锁定"), Snapshot.TargetDistanceM,
        FMath::Clamp(Snapshot.TargetHullFraction, 0.0f, 1.0f) * 100.0f));
}

FText UBTBHudViewModel::GetBannerText() const
{
    if (Snapshot.bCockpitDestroyed)
    {
        return FText::FromString(BTB_TEXT("SHIP LOST  |  PRESS R TO RESTART", "载具损毁  |  R 重新开始"));
    }
    if (Snapshot.bMissionComplete)
    {
        return FText::FromString(BTB_TEXT("TRIAL COMPLETE  |  PRESS R TO FLY AGAIN", "试飞完成  |  R 再次试飞"));
    }
    return FText::GetEmpty();
}

FText UBTBHudViewModel::GetPromptText() const
{
    return FText::FromString(
        BTB_TEXT("WASD MOVE   Q/E ALTITUDE   SPACE HOVER   SHIFT BRAKE   RMB VIEW   LMB FIRE   R RESTART   ESC MENU", "WASD 移动   Q/E 升降   空格 悬停   Shift 制动   右键 视角   左键 开火   R 重试   Esc 菜单"));
}

bool UBTBHudViewModel::IsBannerVisible() const
{
    return Snapshot.bCockpitDestroyed || Snapshot.bMissionComplete;
}
