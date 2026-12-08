// Ports Unity's CargoPersistence: surviving player holds write their contents back into the named design.
// Cargo is replaced per part id, never appended, so a return-plus-reload cannot double count.
#pragma once

#include "CoreMinimal.h"
#include "Design/DesignStore.h"
#include "Salvage/Cargo.h"

namespace BTB::Salvage
{
// One live hold as seen by the return writer. OwnerId is the unit identity, not the part id.
struct BTBRUNTIME_API FCargoOwnerRecord
{
    FString PartId;
    FString OwnerId;
    bool bPlayerOwned = true;
    bool bHasCockpit = true;
    const FCargoHold* Hold = nullptr;
};

using FCargoContentsByPart = TMap<FString, TArray<FCargoItem>>;

// Surviving player holds with a cockpit bring contents back; a lost run captures nothing, matching death reset.
BTBRUNTIME_API FCargoContentsByPart CapturePlayerContents(const TArray<FCargoOwnerRecord>& Holds,
    bool bSurvived);

// Writes captured contents into DesignPath atomically. A missing named design, damaged JSON or failed write all
// return false without changing the destination, so the session can keep running and retry.
BTBRUNTIME_API bool SaveReturnCargo(const FString& DesignPath, const Design::FDesignCatalog& Catalog,
    bool bSurvived, const TArray<FCargoOwnerRecord>& Holds, FString& OutFailureReason, FString& OutDetail);
}
