// Validates an editable base draft before deployment and resolves its authored hangars.
#pragma once

#include "Design/DesignStore.h"

namespace BTB::Siege
{
BTBRUNTIME_API bool ValidateBaseDesign(const Design::FDesignDocument& Document, const Design::FDesignCatalog& Catalog,
    TArray<FHangarPlacement>& OutHangars, FString& OutReason);
}
