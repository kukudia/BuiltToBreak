// Defines the per-unit active/sleep/static state machine and its six wake reasons.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Sim
{
enum class EUnitState : uint8
{
    Active = 0,
    Sleeping,
    Static,
};

// Charter 4.3 wake conditions. Every reason must be reachable at runtime and covered by tests.
enum class EWakeReason : uint8
{
    None = 0,
    Damage,
    PlayerProximity,
    WeaponRange,
    OrderChange,
    NeighborStateChange,
    TimeSkipEnd,
    Count,
};

// Thresholds are settings, not gameplay constants, because the distance follows the player's mode (Q3).
struct FActivationSettings
{
    float SleepSpeedCmPerSec = 1.0f;
    float SleepDistanceCm = 30000.0f;
    // 20 m below the sleep distance keeps the sleep/wake edge from flapping.
    float WakeDistanceCm = 28000.0f;
    float SleepDelaySeconds = 1.0f;
};

// Slot-indexed per-unit input. The set never polls parts or runs spatial queries; the caller feeds these flags.
struct FActivationInput
{
    float SpeedCmPerSec = 0.0f;
    float DistanceToPlayerCm = TNumericLimits<float>::Max();
    bool bInWeaponRange = false;
    bool bHasPendingOrders = false;
    bool bDamaged = false;
};

class BTBRUNTIME_API FActivationSet
{
public:
    explicit FActivationSet(int32 Capacity = 1024, const FActivationSettings& InSettings = {});

    // Fixed capacity; released slots are reused. Returns INDEX_NONE when full.
    int32 RegisterUnit();
    bool ReleaseUnit(int32 Slot);
    void Reset();

    // Immediate wake. Empty and static slots ignore it.
    bool Wake(int32 Slot, EWakeReason Reason);
    // Deferred wake applied by the next Step; survives a unit that would otherwise stay asleep.
    bool QueueWake(int32 Slot, EWakeReason Reason);
    // Time-skip end: every non-static unit must catch up.
    void EndTimeSkip();

    // Applies pending wakes, then evaluates each registered unit. Inputs are slot-indexed; omitted slots are skipped.
    void Step(TConstArrayView<FActivationInput> Inputs, float DeltaTime);

    EUnitState GetState(int32 Slot) const;
    bool ShouldSimulate(int32 Slot) const;
    // Static units keep their collision and query data but are never simulated or woken implicitly.
    bool SetStatic(int32 Slot, bool bStatic);

    bool IsRegistered(int32 Slot) const;
    int32 GetCapacity() const { return Entries.Num(); }
    int32 GetRegisteredCount() const { return RegisteredCount; }
    int32 GetActiveCount() const { return ActiveCount; }
    EWakeReason GetLastWakeReason(int32 Slot) const;
    uint8 GetPendingWakeMask(int32 Slot) const;
    int32 GetWakeCount(EWakeReason Reason) const;
    const FActivationSettings& GetSettings() const { return Settings; }

private:
    struct FEntry
    {
        EUnitState State = EUnitState::Active;
        bool bRegistered = false;
        float QuietSeconds = 0.0f;
        EWakeReason LastWakeReason = EWakeReason::None;
        uint8 PendingWakeMask = 0;
    };

    void SetState(int32 Slot, EUnitState NewState);

    TArray<FEntry> Entries;
    FActivationSettings Settings;
    int32 RegisteredCount = 0;
    int32 ActiveCount = 0;
    int32 WakeCounts[static_cast<int32>(EWakeReason::Count)] = {};
};
}
