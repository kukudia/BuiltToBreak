// Keeps player kill notices in order while bounding the queue in large fights.
#include "UI/BTBCombatHudState.h"

void FBTBPlayerKillNotices::Publish(FString Title, FString Detail)
{
    ++Count;
    if (Pending.Num() < 4)
    {
        Pending.Add({MoveTemp(Title), MoveTemp(Detail)});
    }
    else
    {
        ++Combined;
    }
}

double FBTBPlayerKillNotices::GetDuration() const
{
    return Pending.IsEmpty() && Combined == 0 ? 2.8 : 1.15;
}

void FBTBPlayerKillNotices::Advance(double Now)
{
    if (Current.ShownAt >= 0.0 && Now - Current.ShownAt < GetDuration())
    {
        return;
    }
    if (!Pending.IsEmpty())
    {
        Current = MoveTemp(Pending[0]);
        Pending.RemoveAt(0, EAllowShrinking::No);
        Current.ShownAt = Now;
    }
    else if (Combined > 0)
    {
        Current = {FString::Printf(TEXT("%d ADDITIONAL TARGETS"), Combined), TEXT("DESTROYED"), Now};
        Combined = 0;
    }
}
