// Declares the editor-only reader for one-time v1 catalog conversions.
#pragma once

#include "Design/DesignStore.h"

#if WITH_EDITOR
namespace BTB::Design
{
bool ReadLegacyPartCatalog(const FString& Path, FDesignCatalog& OutCatalog, FString& OutError);
}
#endif
