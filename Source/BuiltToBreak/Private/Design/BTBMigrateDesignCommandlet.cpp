// Runs the production design store with a specified catalog and optional output path.
#include "BTBMigrateDesignCommandlet.h"

#include "Design/DesignStore.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogBTBDesign, Log, All);

UBTBMigrateDesignCommandlet::UBTBMigrateDesignCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBTBMigrateDesignCommandlet::Main(const FString& Params)
{
    using namespace BTB::Design;
    FString Input;
    FString Output;
    FString CatalogPath = FPaths::ProjectConfigDir() / TEXT("DesignParts.json");
    if (!FParse::Value(*Params, TEXT("Input="), Input) || Input.IsEmpty())
    {
        UE_LOG(LogBTBDesign, Error, TEXT("Usage: -run=BTBMigrateDesign -Input=<path> [-Output=<path>] [-Catalog=<path>]"));
        return 1;
    }
    FParse::Value(*Params, TEXT("Output="), Output);
    FParse::Value(*Params, TEXT("Catalog="), CatalogPath);

    FDesignCatalog Catalog;
    FDesignDocument Design;
    FString Error;
    if (!FDesignStore::LoadCatalog(CatalogPath, Catalog, Error) || !FDesignStore::Load(Input, Catalog, Design, Error) ||
        (!Output.IsEmpty() && !FDesignStore::Save(Output, Catalog, Design, Error)))
    {
        UE_LOG(LogBTBDesign, Error, TEXT("%s"), *Error);
        return 1;
    }

    TSet<FString> Types;
    int32 Turrets = 0;
    for (const FDesignPart& Part : Design.Parts)
    {
        Types.Add(Part.TypeId);
        Turrets += Part.bTurret ? 1 : 0;
    }
    UE_LOG(LogBTBDesign, Display, TEXT("Design %s: %d parts, %d types, %d turrets"),
        *Design.Id, Design.Parts.Num(), Types.Num(), Turrets);
    return 0;
}
