// Runs the per-unit active/sleep/static state machine and applies the six wake conditions.
#include "Sim/ActivationSet.h"

namespace BTB::Sim
{
namespace
{
constexpr uint8 kReasonCount = static_cast<uint8>(EWakeReason::Count);

constexpr uint8 ReasonBit(EWakeReason Reason)
{
    return static_cast<uint8>(1u << static_cast<uint8>(Reason));
}

EWakeReason FirstPendingReason(uint8 Mask)
{
    for (uint8 Index = 1; Index < kReasonCount; ++Index)
    {
        const EWakeReason Reason = static_cast<EWakeReason>(Index);
        if ((Mask & ReasonBit(Reason)) != 0)
        {
            return Reason;
        }
    }
    return EWakeReason::None;
}
}

FActivationSet::FActivationSet(int32 Capacity, const FActivationSettings& InSettings)
    : Settings(InSettings)
{
    Entries.SetNum(FMath::Max(0, Capacity));
}

int32 FActivationSet::RegisterUnit()
{
    for (int32 Slot = 0; Slot < Entries.Num(); ++Slot)
    {
        if (Entries[Slot].bRegistered)
        {
            continue;
        }
        Entries[Slot] = FEntry();
        Entries[Slot].bRegistered = true;
        ++RegisteredCount;
        // A newly spawned unit simulates until it has been quiet long enough to sleep.
        ++ActiveCount;
        return Slot;
    }
    return INDEX_NONE;
}

bool FActivationSet::ReleaseUnit(int32 Slot)
{
    if (!IsRegistered(Slot))
    {
        return false;
    }
    if (Entries[Slot].State == EUnitState::Active)
    {
        --ActiveCount;
    }
    Entries[Slot] = FEntry();
    --RegisteredCount;
    return true;
}

void FActivationSet::Reset()
{
    for (FEntry& Entry : Entries)
    {
        Entry = FEntry();
    }
    RegisteredCount = 0;
    ActiveCount = 0;
    for (int32& Count : WakeCounts)
    {
        Count = 0;
    }
}

bool FActivationSet::Wake(int32 Slot, EWakeReason Reason)
{
    if (!IsRegistered(Slot) || Reason == EWakeReason::None || Reason == EWakeReason::Count)
    {
        return false;
    }
    FEntry& Entry = Entries[Slot];
    // Active units need no transition and static units are never simulated implicitly.
    if (Entry.State != EUnitState::Sleeping)
    {
        return false;
    }
    SetState(Slot, EUnitState::Active);
    Entry.QuietSeconds = 0.0f;
    Entry.LastWakeReason = Reason;
    ++WakeCounts[static_cast<int32>(Reason)];
    return true;
}

bool FActivationSet::QueueWake(int32 Slot, EWakeReason Reason)
{
    if (!IsRegistered(Slot) || Reason == EWakeReason::None || Reason == EWakeReason::Count)
    {
        return false;
    }
    FEntry& Entry = Entries[Slot];
    if (Entry.State == EUnitState::Static)
    {
        return false;
    }
    Entry.PendingWakeMask |= ReasonBit(Reason);
    return true;
}

void FActivationSet::EndTimeSkip()
{
    for (FEntry& Entry : Entries)
    {
        if (Entry.bRegistered && Entry.State != EUnitState::Static)
        {
            Entry.PendingWakeMask |= ReasonBit(EWakeReason::TimeSkipEnd);
        }
    }
}

void FActivationSet::Step(TConstArrayView<FActivationInput> Inputs, float DeltaTime)
{
    const float SafeDeltaTime = FMath::Max(0.0f, DeltaTime);
    for (int32 Slot = 0; Slot < Entries.Num(); ++Slot)
    {
        FEntry& Entry = Entries[Slot];
        if (!Entry.bRegistered || Entry.State == EUnitState::Static)
        {
            continue;
        }

        // Queued events win over the quiet check; a unit with a pending wake must simulate this frame.
        if (Entry.PendingWakeMask != 0)
        {
            const EWakeReason Reason = FirstPendingReason(Entry.PendingWakeMask);
            Entry.PendingWakeMask = 0;
            Entry.QuietSeconds = 0.0f;
            if (Entry.State == EUnitState::Sleeping)
            {
                SetState(Slot, EUnitState::Active);
                Entry.LastWakeReason = Reason;
                ++WakeCounts[static_cast<int32>(Reason)];
            }
            continue;
        }

        if (!Inputs.IsValidIndex(Slot))
        {
            continue;
        }
        const FActivationInput& Input = Inputs[Slot];

        // Deterministic precedence follows the enum order so the recorded reason is stable.
        EWakeReason Reason = EWakeReason::None;
        if (Input.bDamaged)
        {
            Reason = EWakeReason::Damage;
        }
        else if (Input.DistanceToPlayerCm <= Settings.WakeDistanceCm)
        {
            Reason = EWakeReason::PlayerProximity;
        }
        else if (Input.bInWeaponRange)
        {
            Reason = EWakeReason::WeaponRange;
        }
        else if (Input.bHasPendingOrders)
        {
            Reason = EWakeReason::OrderChange;
        }

        if (Reason != EWakeReason::None)
        {
            Entry.QuietSeconds = 0.0f;
            if (Entry.State == EUnitState::Sleeping)
            {
                SetState(Slot, EUnitState::Active);
                Entry.LastWakeReason = Reason;
                ++WakeCounts[static_cast<int32>(Reason)];
            }
            continue;
        }

        if (Entry.State == EUnitState::Active && Input.SpeedCmPerSec < Settings.SleepSpeedCmPerSec &&
            Input.DistanceToPlayerCm >= Settings.SleepDistanceCm)
        {
            Entry.QuietSeconds += SafeDeltaTime;
            if (Settings.SleepDelaySeconds <= 0.0f || Entry.QuietSeconds >= Settings.SleepDelaySeconds)
            {
                SetState(Slot, EUnitState::Sleeping);
                Entry.QuietSeconds = 0.0f;
            }
        }
        else
        {
            Entry.QuietSeconds = 0.0f;
        }
    }
}

EUnitState FActivationSet::GetState(int32 Slot) const
{
    return IsRegistered(Slot) ? Entries[Slot].State : EUnitState::Sleeping;
}

bool FActivationSet::ShouldSimulate(int32 Slot) const
{
    return IsRegistered(Slot) && Entries[Slot].State == EUnitState::Active;
}

bool FActivationSet::SetStatic(int32 Slot, bool bStatic)
{
    if (!IsRegistered(Slot))
    {
        return false;
    }
    FEntry& Entry = Entries[Slot];
    if (bStatic)
    {
        if (Entry.State == EUnitState::Static)
        {
            return false;
        }
        SetState(Slot, EUnitState::Static);
        Entry.PendingWakeMask = 0;
        Entry.QuietSeconds = 0.0f;
        return true;
    }
    if (Entry.State != EUnitState::Static)
    {
        return false;
    }
    // Clearing static means the owner registers the body for simulation again.
    SetState(Slot, EUnitState::Active);
    Entry.QuietSeconds = 0.0f;
    return true;
}

bool FActivationSet::IsRegistered(int32 Slot) const
{
    return Entries.IsValidIndex(Slot) && Entries[Slot].bRegistered;
}

EWakeReason FActivationSet::GetLastWakeReason(int32 Slot) const
{
    return IsRegistered(Slot) ? Entries[Slot].LastWakeReason : EWakeReason::None;
}

uint8 FActivationSet::GetPendingWakeMask(int32 Slot) const
{
    return IsRegistered(Slot) ? Entries[Slot].PendingWakeMask : 0;
}

int32 FActivationSet::GetWakeCount(EWakeReason Reason) const
{
    const int32 Index = static_cast<int32>(Reason);
    return Index >= 0 && Index < static_cast<int32>(EWakeReason::Count) ? WakeCounts[Index] : 0;
}

void FActivationSet::SetState(int32 Slot, EUnitState NewState)
{
    FEntry& Entry = Entries[Slot];
    if (Entry.State == NewState)
    {
        return;
    }
    if (Entry.State == EUnitState::Active)
    {
        --ActiveCount;
    }
    if (NewState == EUnitState::Active)
    {
        ++ActiveCount;
    }
    Entry.State = NewState;
}
}
