// Reads the workshop's saved buildings or the bundled fallback once per exploration session.
#pragma once

#include "Build/BuildLibrary.h"

namespace BTB::World
{
struct FWorldBuildingTemplate
{
    Design::FDesignDocument Design;
    // Tight module bounds plus the original one-meter margin. The floor is local Z=0.
    FBox FootprintCm = FBox(ForceInit);
};

class BTBRUNTIME_API FWorldBuildingLibrary
{
public:
    // Uses the workshop's stable ordering. A rejected file does not invalidate other entries.
    void Load(const Build::FBuildLibrary& Workshop, const Design::FDesignCatalog& Catalog);
    void LoadBundledIfEmpty(const Design::FDesignCatalog& Catalog);
    const TArray<FWorldBuildingTemplate>& GetTemplates() const { return Templates; }
    const TArray<FString>& GetErrors() const { return Errors; }

private:
    TArray<FWorldBuildingTemplate> Templates;
    TArray<FString> Errors;
};
}
