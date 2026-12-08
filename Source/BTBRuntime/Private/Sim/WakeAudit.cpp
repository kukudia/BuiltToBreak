// Recomputes wake expectations from raw inputs; used to catch sleeping units that were forgotten.
#include "Sim/WakeAudit.h"

#include "Misc/FileHelper.h"

namespace BTB::Sim
{
namespace
{
// Local copy of the reason order used to decode a pending event mask. Kept separate from the runtime helper
// so the audit does not share its decision code.
EWakeReason DecodePendingReason(uint8 Mask)
{
    for (uint8 Index = 1; Index < static_cast<uint8>(EWakeReason::Count); ++Index)
    {
        if ((Mask & (1u << Index)) != 0)
        {
            return static_cast<EWakeReason>(Index);
        }
    }
    return EWakeReason::None;
}
}

void FWakeAudit::Verify(const FActivationSet& Set, TConstArrayView<FActivationInput> Inputs,
    TArray<FWakeViolation>& OutViolations, TConstArrayView<uint8> PreStepWakeMasks)
{
    OutViolations.Reset();
    const FActivationSettings& Settings = Set.GetSettings();
    for (int32 Slot = 0; Slot < Set.GetCapacity(); ++Slot)
    {
        if (!Set.IsRegistered(Slot) || Set.GetState(Slot) != EUnitState::Sleeping)
        {
            continue;
        }

        const uint8 Pending = PreStepWakeMasks.IsValidIndex(Slot)
            ? PreStepWakeMasks[Slot] : Set.GetPendingWakeMask(Slot);
        EWakeReason Expected = DecodePendingReason(Pending);
        if (Expected == EWakeReason::None && Inputs.IsValidIndex(Slot))
        {
            const FActivationInput& Input = Inputs[Slot];
            if (Input.bDamaged)
            {
                Expected = EWakeReason::Damage;
            }
            else if (Input.DistanceToPlayerCm <= Settings.WakeDistanceCm)
            {
                Expected = EWakeReason::PlayerProximity;
            }
            else if (Input.bInWeaponRange)
            {
                Expected = EWakeReason::WeaponRange;
            }
            else if (Input.bHasPendingOrders)
            {
                Expected = EWakeReason::OrderChange;
            }
        }

        if (Expected != EWakeReason::None)
        {
            OutViolations.Add({Slot, EUnitState::Sleeping, Expected});
        }
    }
}

bool FWakeAudit::WriteCsv(const FString& Path, TConstArrayView<FWakeViolation> Violations)
{
    FString Text = TEXT("slot,state,expectedReason\n");
    for (const FWakeViolation& Violation : Violations)
    {
        Text += FString::Printf(TEXT("%d,%s,%s\n"), Violation.Slot, ToStateName(Violation.State),
            ToReasonName(Violation.ExpectedReason));
    }
    return FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

const TCHAR* FWakeAudit::ToStateName(EUnitState State)
{
    switch (State)
    {
    case EUnitState::Active:
        return TEXT("Active");
    case EUnitState::Sleeping:
        return TEXT("Sleeping");
    case EUnitState::Static:
        return TEXT("Static");
    }
    return TEXT("Unknown");
}

const TCHAR* FWakeAudit::ToReasonName(EWakeReason Reason)
{
    switch (Reason)
    {
    case EWakeReason::None:
        return TEXT("None");
    case EWakeReason::Damage:
        return TEXT("Damage");
    case EWakeReason::PlayerProximity:
        return TEXT("PlayerProximity");
    case EWakeReason::WeaponRange:
        return TEXT("WeaponRange");
    case EWakeReason::OrderChange:
        return TEXT("OrderChange");
    case EWakeReason::NeighborStateChange:
        return TEXT("NeighborStateChange");
    case EWakeReason::TimeSkipEnd:
        return TEXT("TimeSkipEnd");
    case EWakeReason::Count:
        break;
    }
    return TEXT("Unknown");
}
}
