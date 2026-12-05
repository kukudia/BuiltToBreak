// Copies the Unity-matched pack assets and renders workshop icons using the editor thumbnail renderer.
#include "Build/Editor/BTBBakePartArtCommandlet.h"

#if WITH_EDITOR
#include "Algo/Find.h"
#include "Materials/MaterialInterface.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Build/PartArt.h"
#include "Design/DesignStore.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "AssetCompilingManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "PreviewScene.h"
#include "UnrealClient.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/ArchiveReplaceObjectRef.h"
#include "StaticMeshAttributes.h"
#include "UObject/SavePackage.h"

namespace
{
constexpr TCHAR SourceRoot[] = TEXT("/Game/PolygonSciFiSpace/");
struct FPartSource
{
    const TCHAR* Prefab;
    const TCHAR* Mesh;
};
constexpr FPartSource Sources[] = {
    {TEXT("Cockpit"), TEXT("Meshes/Vehicles/SM_Veh_Part_Cockpit_03")},
    {TEXT("HoverFlightController"), TEXT("Meshes/Props/SM_Prop_Radar_Panel_02")},
    {TEXT("HoverThrusterBig"), TEXT("Meshes/Props/SM_Prop_AirVent_Large_01")},
    {TEXT("PowerGeneratingUnit"), TEXT("Meshes/Props/SM_Prop_Battery_03")},
    {TEXT("PowerTransmissionDevice"), TEXT("Meshes/Props/SM_Prop_EnergyPort_01")},
    {TEXT("ProjectileTurretDouble"), TEXT("Meshes/Weapons/SK_Prop_Turret_Base_Double_01")},
    {TEXT("ProjectileTurretSingle"), TEXT("Meshes/Weapons/SK_Prop_Turret_Base_Single_01")},
    {TEXT("Rack"), TEXT("Meshes/Props/SM_Prop_Crate_Wide_01")},
    {TEXT("Stairs"), TEXT("Meshes/Props/SM_Prop_Stairs_03")},
    {TEXT("Turret"), TEXT("Meshes/Weapons/SK_Prop_Turret_Large_01")},
    {TEXT("UniversalThruster"), TEXT("Meshes/Weapons/SK_Prop_Turret_Base_Double_010")},
    {TEXT("UniversalThrusterBig"), TEXT("Meshes/Weapons/SK_Prop_Turret_Base_Double_010")},
    {TEXT("RepairBotContianer"), TEXT("Meshes/Props/SM_Prop_Battery_01")},
    {TEXT("CollectionBotContainer"), TEXT("Meshes/Props/SM_Prop_Battery_01")},
    {TEXT("MainThruster"), TEXT("Meshes/Vehicles/SM_Veh_Part_Engine_03")},
    {TEXT("MainThrusterBig"), TEXT("Meshes/Vehicles/SM_Veh_Part_Engine_03")},
};

FString ObjectPath(const FString& Package)
{
    return Package + TEXT(".") + FPackageName::GetLongPackageAssetName(Package);
}

bool SaveAsset(UObject& Asset)
{
    auto* Package = Asset.GetOutermost();
    const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(),
        FPackageName::GetAssetPackageExtension());
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(Package, &Asset, *File, Args);
}

// Copy a dependency before saving its consumer so no BTB asset points back to the ignored import.
class FPackCopy
{
public:
    explicit FPackCopy(IAssetRegistry& InRegistry) : Registry(InRegistry) {}

    UObject* Copy(const FString& Package)
    {
        if (!Package.StartsWith(SourceRoot))
        {
            return nullptr;
        }
        if (auto* Existing = Copies.Find(Package))
        {
            return *Existing;
        }
        auto* Source = LoadObject<UObject>(nullptr, *ObjectPath(Package));
        if (!Source)
        {
            UE_LOG(LogTemp, Error, TEXT("Cannot load pack asset %s"), *Package);
            return nullptr;
        }
        const FString Destination = FString(BTB::PartArt::ArtRoot) / TEXT("PolygonSciFiSpace") /
            Package.RightChop(FCString::Strlen(SourceRoot));
        if (FPackageName::DoesPackageExist(Destination))
        {
            UObject* Existing = LoadObject<UObject>(nullptr, *ObjectPath(Destination));
            Copies.Add(Package, Existing);
            return Existing;
        }
        auto* Duplicate = StaticDuplicateObject(Source, CreatePackage(*Destination), Source->GetFName());
        Copies.Add(Package, Duplicate);
        TArray<FName> Dependencies;
        Registry.GetDependencies(FName(*Package), Dependencies, UE::AssetRegistry::EDependencyCategory::Package,
            UE::AssetRegistry::EDependencyQuery::Hard);
        TMap<UObject*, UObject*> Replacements;
        for (const FName Dependency : Dependencies)
        {
            const FString Path = Dependency.ToString();
            if (Path.StartsWith(SourceRoot))
            {
                auto* CopyObject = Copy(Path);
                auto* Original = LoadObject<UObject>(nullptr, *ObjectPath(Path));
                if (!CopyObject || !Original)
                {
                    return nullptr;
                }
                Replacements.Add(Original, CopyObject);
            }
        }
        FArchiveReplaceObjectRef<UObject> Replace(Duplicate, Replacements,
            EArchiveReplaceObjectFlags::IgnoreOuterRef | EArchiveReplaceObjectFlags::IgnoreArchetypeRef);
        FAssetRegistryModule::AssetCreated(Duplicate);
        return SaveAsset(*Duplicate) ? Duplicate : nullptr;
    }

private:
    IAssetRegistry& Registry;
    TMap<FString, UObject*> Copies;
};

UStaticMesh* BakeSkeletal(USkeletalMesh& Source, const FString& Package, FPackCopy& Pack)
{
    const FMeshDescription* SourceDescription = Source.GetMeshDescription(0);
    if (!SourceDescription)
    {
        return nullptr;
    }
    // Keep the imported rest pose. Art meshes do not supply collision or modify turret aim behavior.
    FMeshDescription Description = *SourceDescription;
    FStaticMeshAttributes Attributes(Description);
    Attributes.Register();
    auto* Mesh = NewObject<UStaticMesh>(CreatePackage(*Package),
        *FPackageName::GetLongPackageAssetName(Package), RF_Public | RF_Standalone);
    for (const auto& Slot : Source.GetMaterials())
    {
        auto* Material = Slot.MaterialInterface.Get();
        if (Material && Material->GetOutermost()->GetName().StartsWith(SourceRoot))
        {
            Material = Cast<UMaterialInterface>(Pack.Copy(Material->GetOutermost()->GetName()));
            if (!Material)
            {
                return nullptr;
            }
        }
        Mesh->GetStaticMaterials().Emplace(Material, Slot.MaterialSlotName, Slot.ImportedMaterialSlotName);
    }
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bBuildSimpleCollision = false;
    Params.bFastBuild = true;
    if (!Mesh->BuildFromMeshDescriptions({&Description}, Params))
    {
        return nullptr;
    }
    FAssetRegistryModule::AssetCreated(Mesh);
    return SaveAsset(*Mesh) ? Mesh : nullptr;
}

UStaticMesh* MakeBlockThumbnailMesh(UStaticMesh& Cube, const FIntVector& GridSize)
{
    const FMeshDescription* CubeDescription = Cube.GetMeshDescription(0);
    if (!CubeDescription)
    {
        return nullptr;
    }
    FMeshDescription Description = *CubeDescription;
    FStaticMeshAttributes Attributes(Description);
    auto Positions = Attributes.GetVertexPositions();
    for (const FVertexID Index : Description.Vertices().GetElementIDs())
    {
        Positions[Index] *= FVector3f(GridSize.X, GridSize.Y, GridSize.Z);
    }
    auto* Mesh = NewObject<UStaticMesh>();
    Mesh->GetStaticMaterials() = Cube.GetStaticMaterials();
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bFastBuild = true;
    return Mesh->BuildFromMeshDescriptions({&Description}, Params) ? Mesh : nullptr;
}

class FPartIconStudio
{
public:
    static constexpr int32 Size = 128;

    FPartIconStudio()
        : Scene(FPreviewScene::ConstructionValues().SetCreatePhysicsScene(false).SetTransactional(false)
            .SetLightRotation(FRotator(-45, -35, 0)).SetLightBrightness(4.0f))
    {
        MeshComponent = NewObject<UStaticMeshComponent>();
        MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Scene.AddComponent(MeshComponent, FTransform::Identity);
        Target = NewObject<UTextureRenderTarget2D>();
        Target->ClearColor = FLinearColor::Black;
        Target->InitCustomFormat(Size, Size, PF_B8G8R8A8, false);
        Target->UpdateResourceImmediate(true);
        Capture = NewObject<USceneCaptureComponent2D>();
        Capture->TextureTarget = Target;
        Capture->CaptureSource = SCS_FinalColorLDR;
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->FOVAngle = 30;
        Capture->ShowFlags.SetEyeAdaptation(false);
        Scene.AddComponent(Capture, FTransform::Identity);
    }

    bool Render(UStaticMesh& Mesh, TArray<FColor>& Pixels)
    {
        MeshComponent->SetStaticMesh(&Mesh);
        FAssetCompilingManager::Get().FinishAllCompilation();
        const FBoxSphereBounds Bounds = Mesh.GetBounds();
        const FVector Direction = FRotator(24, 40, 0).Vector();
        Capture->SetWorldLocationAndRotation(Bounds.Origin + Direction * Bounds.SphereRadius * 4.4,
            (-Direction).Rotation());
        Scene.GetWorld()->SendAllEndOfFrameUpdates();
        Capture->CaptureScene();
        if (!Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels) || Pixels.Num() != Size * Size)
        {
            return false;
        }
        bool bHasVisiblePixels = false;
        for (FColor& Pixel : Pixels)
        {
            bHasVisiblePixels |= FMath::Max3(Pixel.R, Pixel.G, Pixel.B) > 16;
            Pixel.A = 255;
        }
        return bHasVisiblePixels;
    }

private:
    FPreviewScene Scene;
    UStaticMeshComponent* MeshComponent;
    UTextureRenderTarget2D* Target;
    USceneCaptureComponent2D* Capture;
};

bool BakeIcon(FPartIconStudio& Studio, UStaticMesh& Mesh, const FString& Path, bool bRebake)
{
    if (FPackageName::DoesPackageExist(Path) && !bRebake)
    {
        return true;
    }
    TArray<FColor> Pixels;
    if (!Studio.Render(Mesh, Pixels))
    {
        return false;
    }
    UTexture2D* Icon = FPackageName::DoesPackageExist(Path)
        ? LoadObject<UTexture2D>(nullptr, *ObjectPath(Path))
        : NewObject<UTexture2D>(CreatePackage(*Path), *FPackageName::GetLongPackageAssetName(Path),
            RF_Public | RF_Standalone);
    if (!Icon)
    {
        return false;
    }
    Icon->Source.Init(FPartIconStudio::Size, FPartIconStudio::Size, 1, 1, TSF_BGRA8,
        reinterpret_cast<const uint8*>(Pixels.GetData()));
    Icon->CompressionSettings = TC_EditorIcon;
    Icon->LODGroup = TEXTUREGROUP_UI;
    Icon->MipGenSettings = TMGS_NoMipmaps;
    Icon->NeverStream = true;
    Icon->SRGB = true;
    Icon->PostEditChange();
    FAssetRegistryModule::AssetCreated(Icon);
    return SaveAsset(*Icon);
}
}
#endif

UBTBBakePartArtCommandlet::UBTBBakePartArtCommandlet()
{
    // UE only allocates a renderable scene for client commandlets with an active RHI.
    IsClient = true;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBTBBakePartArtCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    using namespace BTB;
    auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    Registry.ScanPathsSynchronous({SourceRoot, PartArt::ArtRoot});
    Design::FDesignCatalog Catalog;
    FString Error;
    if (!Design::FDesignStore::LoadCatalog(FPaths::ProjectConfigDir() / TEXT("DesignParts.json"), Catalog, Error))
    {
        UE_LOG(LogTemp, Error, TEXT("%s"), *Error);
        return 1;
    }
    if (FParse::Param(*Params, TEXT("VerifyOnly")))
    {
        TArray<FAssetData> Assets;
        Registry.GetAssetsByPath(FName(PartArt::ArtRoot), Assets, true);
        for (const FAssetData& Asset : Assets)
        {
            TArray<FName> Dependencies;
            Registry.GetDependencies(Asset.PackageName, Dependencies, UE::AssetRegistry::EDependencyCategory::Package);
            for (const FName Dependency : Dependencies)
            {
                if (Dependency.ToString().StartsWith(SourceRoot))
                {
                    UE_LOG(LogTemp, Error, TEXT("%s still depends on %s"), *Asset.PackageName.ToString(),
                        *Dependency.ToString());
                    return 1;
                }
            }
        }
        for (const auto& Definition : Catalog)
        {
            const FString Prefab = FPaths::GetBaseFilename(Definition.UnityPath);
            const auto* Match = Algo::FindByPredicate(Sources,
                [&Prefab](const auto& Entry) { return Prefab == Entry.Prefab; });
            const UTexture2D* Icon = PartArt::LoadIcon(Definition.UnityPath);
            const UStaticMesh* Mesh = Match ? PartArt::LoadMesh(Definition.UnityPath) : nullptr;
            if (!Icon || Icon->Source.GetSizeX() != 128 || Icon->Source.GetSizeY() != 128 ||
                (Match && (!Mesh || !Mesh->GetRenderData() || Mesh->GetBounds().SphereRadius <= 0)))
            {
                UE_LOG(LogTemp, Error, TEXT("Missing or invalid baked art for %s"), *Prefab);
                return 1;
            }
        }
        UE_LOG(LogTemp, Display, TEXT("BTBBakePartArt: verified %d catalog icons and %d asset packages"),
            Catalog.Num(), Assets.Num());
        return 0;
    }

    FPackCopy Pack(Registry);
    // The generators and containers have a separate light/drone mesh in the source prefab.
    for (const TCHAR* Extra : {TEXT("Meshes/Props/SM_Prop_Light_Small_01"),
        TEXT("Meshes/Props/SM_Prop_Detail_Struts_01"), TEXT("Meshes/Vehicles/SM_Veh_Drone_Repair_01")})
    {
        if (!Pack.Copy(FString(SourceRoot) + Extra))
        {
            return 1;
        }
    }
    FPartIconStudio Studio;
    const bool bRebake = FParse::Param(*Params, TEXT("RebakeIcons"));
    int32 MatchCount = 0;
    for (const auto& Definition : Catalog)
    {
        const FString Prefab = FPaths::GetBaseFilename(Definition.UnityPath);
        const auto* Match = Algo::FindByPredicate(Sources, [&Prefab](const auto& Entry) { return Prefab == Entry.Prefab; });
        UStaticMesh* Mesh = PartArt::LoadMesh(Definition.UnityPath);
        if (Match && !Mesh)
        {
            const FString Source = FString(SourceRoot) + Match->Mesh;
            const FString Destination = PartArt::MeshPackage(Definition.UnityPath);
            if (auto* Skeletal = Cast<USkeletalMesh>(LoadObject<UObject>(nullptr, *ObjectPath(Source))))
            {
                Mesh = BakeSkeletal(*Skeletal, Destination, Pack);
            }
            else if (auto* Static = Cast<UStaticMesh>(Pack.Copy(Source)))
            {
                Mesh = Cast<UStaticMesh>(StaticDuplicateObject(Static, CreatePackage(*Destination),
                    *FPackageName::GetLongPackageAssetName(Destination)));
                FAssetRegistryModule::AssetCreated(Mesh);
                if (!SaveAsset(*Mesh))
                {
                    return 1;
                }
            }
            if (!Mesh)
            {
                UE_LOG(LogTemp, Error, TEXT("Cannot prepare art for %s from %s"), *Prefab, *Source);
                return 1;
            }
        }
        MatchCount += Match != nullptr;
        if (!Mesh)
        {
            const FString Path = PartArt::IconPackage(Definition.UnityPath);
            if (!bRebake && FPackageName::DoesPackageExist(Path))
            {
                continue;
            }
            auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
            Mesh = Cube ? MakeBlockThumbnailMesh(*Cube, Definition.GridSizeCells) : nullptr;
        }
        if (!Mesh || !BakeIcon(Studio, *Mesh, PartArt::IconPackage(Definition.UnityPath), bRebake))
        {
            UE_LOG(LogTemp, Error, TEXT("Cannot render the workshop icon for %s"), *Prefab);
            return 1;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("BTBBakePartArt: %d matched parts, %d workshop icons"), MatchCount, Catalog.Num());
    return 0;
#else
    return 1;
#endif
}
