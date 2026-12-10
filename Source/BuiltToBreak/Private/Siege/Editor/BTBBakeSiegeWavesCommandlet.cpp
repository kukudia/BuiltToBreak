// Seeds the runtime wave asset with the existing Meridian roster and wave rules.
#include "Siege/Editor/BTBBakeSiegeWavesCommandlet.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "Siege/BTBSiegeWaveProfile.h"
#include "UObject/SavePackage.h"
#endif

int32 UBTBBakeSiegeWavesCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    const FString Path = FPackageName::ObjectPathToPackageName(FString(UBTBSiegeWaveProfile::ObjectPath));
    if (FPackageName::DoesPackageExist(Path))
    {
        return LoadObject<UBTBSiegeWaveProfile>(nullptr, UBTBSiegeWaveProfile::ObjectPath) ? 0 : 1;
    }
    auto* Package = CreatePackage(*Path);
    auto* Profile = NewObject<UBTBSiegeWaveProfile>(Package, TEXT("DA_SiegeWaves"), RF_Public | RF_Standalone);
    for (const TCHAR* Name : {TEXT("Finch"), TEXT("Pike"), TEXT("Manta")})
    {
        Profile->EnemyDesigns.AddDefaulted_GetRef().FilePath =
            FString::Printf(TEXT("Docs/Migration/Fixtures/SiegeAttackers/%s.json"), Name);
    }
    FAssetRegistryModule::AssetCreated(Profile);
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension());
    return UPackage::SavePackage(Package, Profile, *Filename, Args) ? 0 : 1;
#else
    return 1;
#endif
}
