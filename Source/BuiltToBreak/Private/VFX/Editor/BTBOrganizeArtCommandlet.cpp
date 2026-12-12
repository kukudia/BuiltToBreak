// Renames legacy art through AssetTools, fixes serialized references, then upgrades known stock VFX values.
#include "VFX/Editor/BTBOrganizeArtCommandlet.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Build/PartArt.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/ObjectRedirector.h"
#include "UObject/LinkerLoad.h"
#include "UObject/SavePackage.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/Editor/BTBBakeDebrisSmoke.h"

namespace
{
FString Destination(const FString& Package)
{
    const FString Root = TEXT("/Game/BTB/Art/");
    const FString Name = FPackageName::GetShortName(Package);
    if (Package.StartsWith(Root + TEXT("Parts/")))
    {
        return Root / BTB::PartArt::FeatureFolder(Name.RightChop(3)) / Name;
    }
    if (Package.StartsWith(Root + TEXT("Workshop/")))
    {
        return Root / BTB::PartArt::FeatureFolder(Name.RightChop(7)) / TEXT("Icons") / Name;
    }
    const FString Pack = Root + TEXT("PolygonSciFiSpace/");
    if (Package.StartsWith(Pack))
    {
        return BTB::PartArt::CopiedPackPackage(Package.RightChop(Pack.Len()));
    }
    const FString Explosions = Root + TEXT("VFX/NiagaraExplosion01/");
    if (Package.StartsWith(Explosions))
    {
        return Root / TEXT("VFX/Destruction") / Package.RightChop(Explosions.Len());
    }
    const FString Weapons = Root + TEXT("VFX/WeaponBulletVFX/");
    if (Package.StartsWith(Weapons))
    {
        return Root / TEXT("VFX/Weapons") / Package.RightChop(Weapons.Len());
    }
    if (Package == Root + TEXT("VFX/SM_VfxBeam") || Package == Root + TEXT("VFX/M_VfxBeam"))
    {
        return Root / TEXT("VFX/Shared") / Name;
    }
    return Package;
}

bool Organize(IAssetRegistry& Registry, IAssetTools& Tools)
{
    Registry.SearchAllAssets(true);
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(TEXT("/Game/BTB/Art"), Assets, true);
    TArray<FAssetRenameData> Moves;
    FString Manifest = TEXT("OldPackage,NewPackage\n");
    for (const auto& Asset : Assets)
    {
        if (Asset.IsRedirector())
        {
            continue;
        }
        const FString Old = Asset.PackageName.ToString();
        const FString New = Destination(Old);
        if (New != Old)
        {
            if (FPackageName::DoesPackageExist(New))
            {
                UE_LOG(LogTemp, Error, TEXT("Art migration collision: %s"), *New);
                return false;
            }
            UObject* Object = Asset.GetAsset();
            if (!Object)
            {
                return false;
            }
            Moves.Emplace(Object, FPackageName::GetLongPackagePath(New), FPackageName::GetShortName(New));
            Manifest += Old + TEXT(",") + New + TEXT("\n");
        }
    }
    if (!Moves.IsEmpty())
    {
        FFileHelper::SaveStringToFile(Manifest, *(FPaths::ProjectSavedDir() / TEXT("ArtAssetMoves.csv")));
        if (!Tools.RenameAssets(Moves))
        {
            return false;
        }
    }
    Registry.ScanPathsSynchronous({TEXT("/Game/BTB/Art")}, true);
    Assets.Reset();
    Registry.GetAssetsByPath(TEXT("/Game/BTB/Art"), Assets, true);
    TArray<UObjectRedirector*> Redirectors;
    for (const auto& Asset : Assets)
    {
        if (Asset.IsRedirector())
        {
            Redirectors.Add(CastChecked<UObjectRedirector>(Asset.GetAsset()));
        }
    }
    // UE's interactive FixupReferencers requires Slate. Load all owned referencers before saving
    // so hard references resolve to the renamed objects, then explicitly rewrite soft paths.
    TMap<FSoftObjectPath, FSoftObjectPath> Replacements;
    for (auto* Redirector : Redirectors)
    {
        if (!Redirector->DestinationObject)
        {
            return false;
        }
        Replacements.Add(FSoftObjectPath(Redirector), FSoftObjectPath(Redirector->DestinationObject));
    }
    Registry.GetAssetsByPath(TEXT("/Game/BTB"), Assets, true);
    // Some legacy catalog soft paths predate the on-disk Workshop/Textures organization,
    // and optional meshes may not yet be baked. Migrate those inputs without requiring an old file.
    for (const auto& Asset : Assets)
    {
        TArray<FName> Dependencies;
        Registry.GetDependencies(Asset.PackageName, Dependencies);
        for (const FName Dependency : Dependencies)
        {
            const FString Old = Dependency.ToString();
            const FString New = Destination(Old);
            if (Old != New)
            {
                Replacements.Add(FSoftObjectPath(Old + TEXT(".") + FPackageName::GetShortName(Old)),
                    FSoftObjectPath(New + TEXT(".") + FPackageName::GetShortName(New)));
            }
        }
    }
    TArray<UPackage*> Packages;
    for (const auto& Asset : Assets)
    {
        if (!Asset.IsRedirector())
        {
            UObject* Object = Asset.GetAsset();
            if (!Object)
            {
                UE_LOG(LogTemp, Error, TEXT("Cannot reload art referencer: %s"), *Asset.PackageName.ToString());
                return false;
            }
            Packages.AddUnique(Object->GetPackage());
        }
    }
    Tools.RenameReferencingSoftObjectPaths(Packages, Replacements);
    for (UPackage* Package : Packages)
    {
        // Include already-saved assets whose import tables still mention a redirector.
        bool bNeedsSave = Package->IsDirty() || Package->GetName().StartsWith(TEXT("/Game/BTB/Data/"));
        TArray<FName> Dependencies;
        Registry.GetDependencies(Package->GetFName(), Dependencies);
        for (auto* Redirector : Redirectors)
        {
            bNeedsSave |= Dependencies.Contains(Redirector->GetPackage()->GetFName());
        }
        if (!bNeedsSave)
        {
            continue;
        }
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        const FString Extension = Package->ContainsMap() ? TEXT(".umap") : TEXT(".uasset");
        if (!UPackage::SavePackage(Package, nullptr,
            *FPackageName::LongPackageNameToFilename(Package->GetName(), Extension), Args))
        {
            return false;
        }
    }
    // All owned referencers are now saved against the destination objects. Only redirector files
    // are removed; actual asset movement was performed above by UE AssetTools.
    for (auto* Redirector : Redirectors)
    {
        const FString Filename = FPackageName::LongPackageNameToFilename(Redirector->GetPackage()->GetName(), TEXT(".uasset"));
        ResetLoaders(Redirector->GetPackage());
        if (!IFileManager::Get().Delete(*Filename, false, true))
        {
            return false;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("Art organization: %d moves; %d redirectors fixed; %d owned packages reloaded."),
        Moves.Num(), Redirectors.Num(), Packages.Num());
    return true;
}
}
#endif

int32 UBTBOrganizeArtCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    auto& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
    if (!Organize(Registry, Tools))
    {
        return 1;
    }
    auto* Profile = LoadObject<UBTBVfxProfile>(nullptr, UBTBVfxProfile::ObjectPath);
    auto* Smoke = BakeBTBDebrisSmoke();
    if (!Profile || !Smoke)
    {
        return 1;
    }
    // Migrate stock values once; custom values remain intact. Re-running never compounds scaling.
    const auto Upgrade = [](float& Value, float Old, float New)
    {
        if (FMath::IsNearlyEqual(Value, Old))
        {
            Value = New;
        }
    };
    Upgrade(Profile->CannonMuzzle.Scale, 1.25f, 2.0f);
    Upgrade(Profile->LaserMuzzle.Scale, 1.0f, 1.5f);
    Upgrade(Profile->CockpitExplosion.Scale, 2.0f, 3.5f);
    Upgrade(Profile->LocalExplosion.Scale, 0.7f, 1.4f);
    Upgrade(Profile->TracerLength, 115.0f, 300.0f);
    Upgrade(Profile->TracerWidth, 20.0f, 45.0f);
    Upgrade(Profile->LaserWidth, 27.0f, 65.0f);
    Upgrade(Profile->LaserLifetime, 0.16f, 0.24f);
    if (!Profile->DebrisSmokeMesh)
    {
        Profile->DebrisSmokeMesh = Smoke;
    }
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(Profile->GetPackage(), Profile,
        *FPackageName::LongPackageNameToFilename(Profile->GetPackage()->GetName(), TEXT(".uasset")), Args) ? 0 : 1;
#else
    return 1;
#endif
}
