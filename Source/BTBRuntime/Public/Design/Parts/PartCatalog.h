// Builds a validated runtime snapshot from the UE part DataTable and its part assets.
#pragma once

#include "Design/DesignStore.h"

#include "Design/Parts/PartCatalog.h"

class UDataTable;

namespace BTB::Design
{
inline constexpr TCHAR PartStatsPath[] = TEXT("/Game/BTB/Data/Parts/DT_PartStats.DT_PartStats");

BTBRUNTIME_API bool LoadPartCatalog(FDesignCatalog& OutCatalog, FString& OutError);
BTBRUNTIME_API bool ResolvePartCatalog(const UDataTable& Table, FDesignCatalog& OutCatalog, FString& OutError);
}
