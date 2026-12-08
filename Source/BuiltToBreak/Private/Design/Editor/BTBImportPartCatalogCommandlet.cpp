// Bakes the legacy v1 data into UE packages, leaving existing authored catalogs untouched.
#include "BTBImportPartCatalogCommandlet.h"

#if WITH_EDITOR
#include "LegacyPartCatalog.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Build/PartArt.h"
#include "Design/Parts/PartCatalog.h"
#include "Design/Parts/PartCatalogAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"

namespace
{
using namespace BTB::Design;

template <typename T>
TSoftObjectPtr<T> Reference(const FString& Package)
{
    return TSoftObjectPtr<T>(FSoftObjectPath(Package + TEXT(".") + FPackageName::GetLongPackageAssetName(Package)));
}

template <typename T>
T* CreateAsset(const FString& Package)
{
    return NewObject<T>(CreatePackage(*Package), *FPackageName::GetLongPackageAssetName(Package),
        RF_Public | RF_Standalone);
}

bool SaveAsset(UObject& Asset)
{
    UPackage* Package = Asset.GetPackage();
    FAssetRegistryModule::AssetCreated(&Asset);
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(Package, &Asset,
        *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
}

TSoftObjectPtr<USkeletalMesh> FindArticulatedReference(const FString& Prefab)
{
    using namespace BTB::PartArt;
    const FString Kit = FString(ArtRoot) / TEXT("PolygonSciFiSpace");
    if (Prefab == TEXT("UniversalThruster") || Prefab == TEXT("UniversalThrusterBig"))
    {
        return Reference<USkeletalMesh>(Kit / UniversalThrusterRigPath);
    }

    const TCHAR* Mesh = Prefab == TEXT("Turret") ? TEXT("SK_Prop_Turret_Large_01") :
        Prefab == TEXT("ProjectileTurretSingle") ? TEXT("SK_Prop_Turret_Base_Single_01") :
        Prefab == TEXT("ProjectileTurretDouble") ? TEXT("SK_Prop_Turret_Base_Double_01") : nullptr;
    return Mesh ? Reference<USkeletalMesh>(Kit / TEXT("Meshes/Weapons") / Mesh) : TSoftObjectPtr<USkeletalMesh>();
}

void Populate(UBTBPartAsset& Asset, const FDesignPartDefinition& Part, const FString& Prefab)
{
    using namespace BTB::PartArt;
    Asset.PartId = Part.Id;
    Asset.LegacyPrefabPath = Part.UnityPath;
    Asset.Role = Part.bTurret ? EBTBPartRole::Turret : Part.bCockpit ? EBTBPartRole::Cockpit :
        Part.bHangar ? EBTBPartRole::Hangar : EBTBPartRole::Block;
    const FString MeshPath = MeshPackage(Part.UnityPath);
    if (FPackageName::DoesPackageExist(MeshPath))
    {
        Asset.Mesh = Reference<UStaticMesh>(MeshPath);
    }
    Asset.Icon = Reference<UTexture2D>(IconPackage(Part.UnityPath));
    Asset.ArticulatedMesh = FindArticulatedReference(Prefab);
    Asset.bHasConnections = Part.Connection.IsSet();
    Asset.Connection = Part.Connection.Get(FDesignConnectionDefinition());
    Asset.bHasPower = Part.Power.IsSet();
    Asset.Power = Part.Power.Get(FPowerPartDefinition());
    Asset.bHasThrust = Part.Thrust.IsSet();
    Asset.Thrust = Part.Thrust.Get(FDesignThrustDefinition());
    Asset.bHasHoverController = Part.Hover.IsSet();
    Asset.HoverController = Part.Hover.Get(FDesignHoverDefinition());
    Asset.Explosion = Part.Explosion;
}

bool EqualConnections(const FDesignConnectionDefinition& A, const FDesignConnectionDefinition& B)
{
    if (A.ProbeCenterCm != B.ProbeCenterCm || A.bAutoOrient != B.bAutoOrient || A.Connectors.Num() != B.Connectors.Num())
    {
        return false;
    }
    for (int32 Index = 0; Index < A.Connectors.Num(); ++Index)
    {
        if (A.Connectors[Index].PositionCm != B.Connectors[Index].PositionCm ||
            !A.Connectors[Index].Normal.Equals(B.Connectors[Index].Normal, UE_DOUBLE_SMALL_NUMBER))
        {
            return false;
        }
    }
    return true;
}

template <typename T>
bool EqualOptional(const TOptional<T>& A, const TOptional<T>& B)
{
    return A.IsSet() == B.IsSet() && (!A.IsSet() || T::StaticStruct()->CompareScriptStruct(&*A, &*B, 0));
}

bool EqualDefinitions(const FDesignPartDefinition& A, const FDesignPartDefinition& B)
{
    return A.Id.Equals(B.Id, ESearchCase::CaseSensitive) && A.UnityPath.Equals(B.UnityPath, ESearchCase::CaseSensitive) &&
        A.bTurret == B.bTurret && A.bCockpit == B.bCockpit && A.bHangar == B.bHangar &&
        A.MassKg == B.MassKg && A.MaxDurability == B.MaxDurability && A.GridSizeCells == B.GridSizeCells &&
        A.Collision.SizeCm == B.Collision.SizeCm &&
        A.Collision.SpeedThresholdCmPerSec == B.Collision.SpeedThresholdCmPerSec &&
        A.Collision.DamagePerJoule == B.Collision.DamagePerJoule &&
        FDesignExplosionDefinition::StaticStruct()->CompareScriptStruct(&A.Explosion, &B.Explosion, 0) &&
        EqualOptional(A.Power, B.Power) && EqualOptional(A.Thrust, B.Thrust) && EqualOptional(A.Hover, B.Hover) &&
        A.Connection.IsSet() == B.Connection.IsSet() && (!A.Connection || EqualConnections(*A.Connection, *B.Connection));
}

bool VerifyParity(const FDesignCatalog& Legacy, const FDesignCatalog& New, FString& Error)
{
    if (Legacy.Num() != New.Num())
    {
        Error = TEXT("The UE table and legacy catalog have different row counts");
        return false;
    }
    for (int32 Index = 0; Index < Legacy.Num(); ++Index)
    {
        if (!EqualDefinitions(Legacy[Index], New[Index]))
        {
            Error = FString::Printf(TEXT("Catalog parity differs at row %d: %s"), Index, *Legacy[Index].UnityPath);
            return false;
        }
    }
    return true;
}

bool Import(const FDesignCatalog& Legacy, FString& Error)
{
    const FString TablePackage = FSoftObjectPath(PartStatsPath).GetLongPackageName();
    if (FPackageName::DoesPackageExist(TablePackage))
    {
        Error = TEXT("The destination DataTable already exists. Use VerifyOnly to check it.");
        return false;
    }

    const FString Directory = FPackageName::GetLongPackagePath(TablePackage) / TEXT("Definitions");
    TSet<FName> RowNames;
    for (const auto& Part : Legacy)
    {
        const FString Name = FPaths::GetBaseFilename(Part.UnityPath);
        const FString Package = Directory / (TEXT("DA_Part_") + Name);
        if (!FPackageName::IsValidLongPackageName(Package) || RowNames.Contains(FName(*Name)) ||
            FPackageName::DoesPackageExist(Package))
        {
            Error = FString::Printf(TEXT("Invalid or existing part asset: %s"), *Package);
            return false;
        }
        RowNames.Add(FName(*Name));
    }

    auto* Table = CreateAsset<UDataTable>(TablePackage);
    Table->RowStruct = FBTBPartStatsRow::StaticStruct();
    TArray<UBTBPartAsset*> Parts;
    for (const auto& Part : Legacy)
    {
        const FString Prefab = FPaths::GetBaseFilename(Part.UnityPath);
        auto* Asset = CreateAsset<UBTBPartAsset>(Directory / (TEXT("DA_Part_") + Prefab));
        Populate(*Asset, Part, Prefab);
        FBTBPartStatsRow Row;
        Row.Part = Asset;
        Row.SortOrder = Parts.Num();
        Row.MassKg = Part.MassKg;
        Row.MaxDurability = Part.MaxDurability;
        Row.GridSizeCells = Part.GridSizeCells;
        Row.CollisionSizeCm = Part.Collision.SizeCm;
        Row.CollisionSpeedThresholdCmPerSec = Part.Collision.SpeedThresholdCmPerSec;
        Row.CollisionDamagePerJoule = Part.Collision.DamagePerJoule;
        Table->AddRow(FName(*Prefab), Row);
        Parts.Add(Asset);
    }

    FDesignCatalog Resolved;
    if (!ResolvePartCatalog(*Table, Resolved, Error) || !VerifyParity(Legacy, Resolved, Error))
    {
        return false;
    }
    // Publish the table last so gameplay never discovers a partly saved catalog.
    for (UBTBPartAsset* Asset : Parts)
    {
        if (!SaveAsset(*Asset))
        {
            Error = FString::Printf(TEXT("Could not save %s"), *Asset->GetPathName());
            return false;
        }
    }
    if (!SaveAsset(*Table))
    {
        Error = FString::Printf(TEXT("Could not save %s"), *Table->GetPathName());
        return false;
    }
    return true;
}
}
#endif

UBTBImportPartCatalogCommandlet::UBTBImportPartCatalogCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBTBImportPartCatalogCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    FString Input;
    FString Error;
    FDesignCatalog Legacy;
    FDesignCatalog Resolved;
    const bool bVerify = FParse::Param(*Params, TEXT("VerifyOnly"));
    FParse::Value(*Params, TEXT("Input="), Input);
    if ((!bVerify && Input.IsEmpty()) ||
        (!Input.IsEmpty() && !ReadLegacyPartCatalog(Input, Legacy, Error)) ||
        (bVerify && (!LoadPartCatalog(Resolved, Error) || (!Input.IsEmpty() && !VerifyParity(Legacy, Resolved, Error)))) ||
        (!bVerify && !Import(Legacy, Error)))
    {
        UE_LOG(LogTemp, Error, TEXT("BTB part catalog: %s"), Error.IsEmpty()
            ? TEXT("Usage: -run=BTBImportPartCatalog -Input=<v1 JSON> or -VerifyOnly [-Input=<v1 JSON>]") : *Error);
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("BTB part catalog: %s %d entries%s"), bVerify ? TEXT("verified") : TEXT("imported"),
        bVerify ? Resolved.Num() : Legacy.Num(), bVerify && !Input.IsEmpty() ? TEXT(" against legacy v1 JSON") : TEXT(""));
    return 0;
#else
    return 1;
#endif
}
