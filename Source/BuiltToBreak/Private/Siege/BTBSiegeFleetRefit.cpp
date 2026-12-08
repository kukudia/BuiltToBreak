// Quotes and repairs docked siege defenders, during settlement or from the refit panel.
#include "Siege/BTBSiegeStage.h"

#include "Salvage/BTBSalvageSession.h"
#include "Sim/BTBVehicle.h"

int64 ABTBSiegeStage::GetDefenderRepairQuote(int32 Slot) const
{
    if (!Match.CanRefit() || !Bays.IsValidIndex(Slot) || !IsDefenderDocked(Bays[Slot]))
    {
        return 0;
    }
    const FHangarBay& Bay = Bays[Slot];
    return Bay.Defender->GetDockRefitQuote(BaseRepairCoinsPerHealth, Bay.PurchasePrice);
}

bool ABTBSiegeStage::RepairDefender(int32 Slot, FString& OutStatus)
{
    const int64 Price = GetDefenderRepairQuote(Slot);
    if (Price <= 0)
    {
        OutStatus = TEXT("Select a damaged ship docked in its hangar.");
        return false;
    }
    if (!Match.CanAfford(Price))
    {
        OutStatus = FString::Printf(TEXT("Insufficient coins for repair: %lld."), Price);
        return false;
    }
    FHangarBay& Bay = Bays[Slot];
    ABTBVehicle& Ship = *Bay.Defender.Get();
    if (!Ship.RefitAtDock(Bay.Dock, OutStatus))
    {
        return false;
    }
    // The quote and the in-place repair run synchronously after the return reward settles.
    verify(Match.TrySpend(Price));
    if (Salvage)
    {
        Salvage->RestoreRefittedHolds(Ship);
    }
    OutStatus = FString::Printf(TEXT("Repaired ship in %s for %lld coins."), *Bay.Placement.Id, Price);
    return true;
}

FString ABTBSiegeStage::RepairFleetBetweenWaves()
{
    const int32 FirstBay = Bays.IsValidIndex(RefitPriorityBay) ? RefitPriorityBay : 0;
    RefitPriorityBay = INDEX_NONE;
    int32 Repaired = 0;
    const int64 Balance = Match.GetCoins();
    FString FirstFailure;
    for (int32 Offset = 0; Offset < Bays.Num(); ++Offset)
    {
        const int32 Slot = (FirstBay + Offset) % Bays.Num();
        if (GetDefenderRepairQuote(Slot) <= 0)
        {
            continue;
        }
        FString Result;
        if (RepairDefender(Slot, Result))
        {
            ++Repaired;
        }
        else if (FirstFailure.IsEmpty())
        {
            FirstFailure = MoveTemp(Result);
        }
    }
    FString Result = Repaired > 0
        ? FString::Printf(TEXT("Return settled. Repaired %d ship(s) for %lld coins."),
            Repaired, Balance - Match.GetCoins())
        : FString(TEXT("Return settled. Refit is available."));
    if (!FirstFailure.IsEmpty())
    {
        Result += TEXT(" ") + FirstFailure;
    }
    return Result;
}
