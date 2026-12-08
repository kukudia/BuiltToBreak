// Reproduces the diagnostic palette without overwriting authored assets.
#include "BTBImportPartStatusIconsCommandlet.h"

#if WITH_EDITOR
#include "Factories/TextureFactory.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Sim/Presentation/BTBPartStatusIcons.h"
#include "UObject/SavePackage.h"

namespace
{
bool SaveAsset(UObject& Asset)
{
    UPackage* Package = Asset.GetOutermost();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(),
        FPackageName::GetAssetPackageExtension());
    return UPackage::SavePackage(Package, &Asset, *Filename, Args);
}

UTexture2D* ImportIcon(UTextureFactory& Factory, const FString& Status)
{
    const FString Name = TEXT("T_Status") + Status;
    const FString PackagePath = FPaths::GetPath(UBTBPartStatusIcons::PackagePath) / Name;
    if (FPackageName::DoesPackageExist(PackagePath))
    {
        return LoadObject<UTexture2D>(nullptr, *(PackagePath + TEXT(".") + Name));
    }

    const FString Source = FPaths::Combine(FPaths::ProjectDir(), TEXT("ArtSource/UI/Status"), Status + TEXT(".png"));
    bool bCancelled = false;
    auto* Texture = Cast<UTexture2D>(Factory.ImportObject(UTexture2D::StaticClass(), CreatePackage(*PackagePath),
        FName(*Name), RF_Public | RF_Standalone, Source, nullptr, bCancelled));
    if (!Texture)
    {
        UE_LOG(LogTemp, Error, TEXT("Could not import status icon %s"), *Source);
        return nullptr;
    }
    return SaveAsset(*Texture) ? Texture : nullptr;
}
}
#endif

UBTBImportPartStatusIconsCommandlet::UBTBImportPartStatusIconsCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBTBImportPartStatusIconsCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    const FString PackagePath = UBTBPartStatusIcons::PackagePath;
    const FString Name = FPackageName::GetShortName(PackagePath);
    const bool bExistingPalette = FPackageName::DoesPackageExist(PackagePath);
    auto* Palette = bExistingPalette
        ? LoadObject<UBTBPartStatusIcons>(nullptr, *(PackagePath + TEXT(".") + Name))
        : NewObject<UBTBPartStatusIcons>(CreatePackage(*PackagePath), FName(*Name), RF_Public | RF_Standalone);
    if (!Palette)
    {
        return 1;
    }

    auto* Factory = NewObject<UTextureFactory>();
    Factory->CompressionSettings = TC_EditorIcon;
    Factory->LODGroup = TEXTUREGROUP_UI;
    Factory->MipGenSettings = TMGS_NoMipmaps;
    Factory->NoAlpha = false;
    Factory->bCreateMaterial = false;
    const UEnum* StatusEnum = StaticEnum<EBTBPartStatus>();
    bool bChanged = !bExistingPalette;
    for (int32 Index = 0; Index < StatusEnum->NumEnums() - 1; ++Index)
    {
        const auto Status = static_cast<EBTBPartStatus>(StatusEnum->GetValueByIndex(Index));
        if (Palette->Icons.FindRef(Status))
        {
            continue;
        }
        UTexture2D* Texture = ImportIcon(*Factory, StatusEnum->GetNameStringByIndex(Index));
        if (!Texture)
        {
            return 1;
        }
        Palette->Icons.Add(Status, Texture);
        bChanged = true;
    }
    return !bChanged || SaveAsset(*Palette) ? 0 : 1;
#else
    return 1;
#endif
}
