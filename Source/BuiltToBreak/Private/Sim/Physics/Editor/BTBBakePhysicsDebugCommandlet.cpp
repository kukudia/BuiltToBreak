// Creates a real editable physics Data Asset; repeat runs preserve authored values.
#include "Sim/Physics/Editor/BTBBakePhysicsDebugCommandlet.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "Sim/Physics/BTBPhysicsDebugProfile.h"
#include "UObject/SavePackage.h"
#endif

int32 UBTBBakePhysicsDebugCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    const TCHAR* Path = UBTBPhysicsDebugProfile::PackagePath;
    if (FPackageName::DoesPackageExist(Path))
    {
        return LoadObject<UBTBPhysicsDebugProfile>(nullptr, UBTBPhysicsDebugProfile::ObjectPath) ? 0 : 1;
    }

    UPackage* Package = CreatePackage(Path);
    auto* Profile = NewObject<UBTBPhysicsDebugProfile>(Package, FName(*FPackageName::GetShortName(FString(Path))),
        RF_Public | RF_Standalone);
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
