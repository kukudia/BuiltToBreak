// Creates the base-only part from the standard one-cell connector layout.
#include "Build/Editor/BTBAddBaseCoreCommandlet.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Design/Parts/PartCatalog.h"
#include "Design/Parts/PartCatalogAsset.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"
#endif

int32 UBTBAddBaseCoreCommandlet::Main(const FString&)
{
#if WITH_EDITOR
    auto* Table = LoadObject<UDataTable>(nullptr, BTB::Design::PartStatsPath);
    if (!Table)
    {
        return 1;
    }
    const FName RowName(TEXT("BaseCore"));
    if (Table->FindRow<FBTBPartStatsRow>(RowName, TEXT("Base Core"), false))
    {
        return 0;
    }
    const FBTBPartStatsRow* Template = nullptr;
    for (const auto& Pair : Table->GetRowMap())
    {
        const auto* Row = reinterpret_cast<const FBTBPartStatsRow*>(Pair.Value);
        if (Row->Part && FPaths::GetBaseFilename(Row->Part->LegacyPrefabPath) == TEXT("1x1x1"))
        {
            Template = Row;
            break;
        }
    }
    if (!Template)
    {
        return 1;
    }
    auto* Package = CreatePackage(TEXT("/Game/BTB/Data/Parts/Definitions/DA_Part_BaseCore"));
    auto* Core = NewObject<UBTBPartAsset>(Package, TEXT("DA_Part_BaseCore"), RF_Public | RF_Standalone);
    Core->PartId = TEXT("btb.base-core");
    Core->Role = EBTBPartRole::BaseCore;
    Core->bHasConnections = Template->Part->bHasConnections;
    Core->Connection = Template->Part->Connection;
    FBTBPartStatsRow Row = *Template;
    Row.Part = Core;
    Row.MaxDurability = 1200.0f;
    FAssetRegistryModule::AssetCreated(Core);
    const auto Save = [](UObject& Asset)
    {
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        auto* Outer = Asset.GetPackage();
        const FString Path = FPackageName::LongPackageNameToFilename(Outer->GetName(),
            FPackageName::GetAssetPackageExtension());
        return UPackage::SavePackage(Outer, &Asset, *Path, Args);
    };
    Table->AddRow(RowName, Row);
    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    if (!BTB::Design::ResolvePartCatalog(*Table, Catalog, Error))
    {
        UE_LOG(LogTemp, Error, TEXT("Cannot add Base Core: %s"), *Error);
        return 1;
    }
    return Save(*Core) && Save(*Table) ? 0 : 1;
#else
    return 1;
#endif
}
