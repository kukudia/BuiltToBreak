// Independently re-checks whether sleeping units should already be awake, without reusing the runtime rule.
#pragma once

#include "CoreMinimal.h"
#include "Sim/ActivationSet.h"

namespace BTB::Sim
{
struct FWakeViolation
{
    int32 Slot = INDEX_NONE;
    EUnitState State = EUnitState::Sleeping;
    EWakeReason ExpectedReason = EWakeReason::None;
};

class BTBRUNTIME_API FWakeAudit
{
public:
    // Re-derives "should this sleeping unit be awake?" from the raw inputs and the set's own pending events.
    // Pass pre-step masks when auditing after Step has consumed the pending events.
    static void Verify(const FActivationSet& Set, TConstArrayView<FActivationInput> Inputs,
        TArray<FWakeViolation>& OutViolations, TConstArrayView<uint8> PreStepWakeMasks = {});

    // Writes slot,state,expectedReason rows for the audit report. Returns false when the file cannot be written.
    static bool WriteCsv(const FString& Path, TConstArrayView<FWakeViolation> Violations);

    static const TCHAR* ToStateName(EUnitState State);
    static const TCHAR* ToReasonName(EWakeReason Reason);
};
}
