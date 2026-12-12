// Copies the Unity-matched pack assets and renders workshop icons in an isolated preview scene.
#include "Build/Editor/BTBBakePartArtCommandlet.h"

#include "Design/Parts/PartCatalog.h"

#if WITH_EDITOR
#include "Algo/Find.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Animation/Skeleton.h"
#include "Build/PartArt.h"
#include "Design/DesignStore.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "AssetCompilingManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "PreviewScene.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "UnrealClient.h"
#include "ContentStreaming.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Serialization/ArchiveReplaceObjectRef.h"
#include "StaticMeshAttributes.h"
#include "UObject/SavePackage.h"

namespace
{
constexpr TCHAR SourceRoot[] = TEXT("/Game/PolygonSciFiSpace/");
constexpr TCHAR SharedPartMaterial[] = TEXT("Materials/MAT_PolygonSciFiSpace_01_A");
using BTB::PartArt::UniversalThrusterRigPath;

FString CopiedPackPackage(const FString& RelativePath)
{
    return BTB::PartArt::CopiedPackPackage(RelativePath);
}
struct FPartSource
{
    const TCHAR* Prefab;
    const TCHAR* Mesh;
};
constexpr FPartSource Sources[] = {
    {TEXT("Cockpit"), TEXT("Meshes/Vehicles/SM_Veh_Part_Cockpit_03")},
    {TEXT("HoverFlightController"), TEXT("Meshes/Props/SM_Prop_Radar_Panel_02")},
    {TEXT("HoverThruster"), TEXT("Meshes/Props/SM_Prop_AirVent_Large_01")},
    {TEXT("HoverThrusterBig"), TEXT("Meshes/Props/SM_Prop_AirVent_Large_01")},
    {TEXT("PowerGeneratingUnit"), TEXT("Meshes/Props/SM_Prop_Battery_03")},
    {TEXT("PowerTransmissionDevice"), TEXT("Meshes/Props/SM_Prop_EnergyPort_01")},
    {TEXT("ProjectileTurretDouble"), TEXT("Meshes/Weapons/SK_Prop_Turret_Base_Double_01")},
    {TEXT("ProjectileTurretSingle"), TEXT("Meshes/Weapons/SK_Prop_Turret_Base_Single_01")},
    {TEXT("Rack"), TEXT("Meshes/Props/SM_Prop_Crate_Wide_01")},
    {TEXT("Stairs"), TEXT("Meshes/Props/SM_Prop_Stairs_03")},
    {TEXT("Turret"), TEXT("Meshes/Weapons/SK_Prop_Turret_Large_01")},
    {TEXT("UniversalThruster"), UniversalThrusterRigPath},
    {TEXT("UniversalThrusterBig"), UniversalThrusterRigPath},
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

bool HasMatchingGraph(UMaterial& Source, UMaterial& Copy)
{
    if (!Source.GetEditorOnlyData() || !Copy.GetEditorOnlyData())
    {
        return false;
    }
    const auto OriginalExpressions = Source.GetExpressions();
    const auto CopiedExpressions = Copy.GetExpressions();
    if (OriginalExpressions.Num() != CopiedExpressions.Num())
    {
        return false;
    }
    for (int32 Index = 0; Index < OriginalExpressions.Num(); ++Index)
    {
        const auto* Original = OriginalExpressions[Index].Get();
        const auto* Duplicated = CopiedExpressions[Index].Get();
        if (!Original || !Duplicated || Original->GetClass() != Duplicated->GetClass() ||
            !Duplicated->IsIn(&Copy))
        {
            return false;
        }
        const auto OriginalTextures = Original->GetReferencedTextures();
        const auto CopiedTextures = Duplicated->GetReferencedTextures();
        if (OriginalTextures.Num() != CopiedTextures.Num())
        {
            return false;
        }
        for (int32 TextureIndex = 0; TextureIndex < OriginalTextures.Num(); ++TextureIndex)
        {
            const auto* OriginalTexture = OriginalTextures[TextureIndex];
            const auto* DuplicatedTexture = CopiedTextures[TextureIndex];
            if (OriginalTexture && OriginalTexture->GetOutermost()->GetName().StartsWith(SourceRoot))
            {
                if (!DuplicatedTexture || OriginalTexture->GetFName() != DuplicatedTexture->GetFName() ||
                    !DuplicatedTexture->GetOutermost()->GetName().StartsWith(BTB::PartArt::ArtRoot))
                {
                    return false;
                }
            }
            else if (OriginalTexture != DuplicatedTexture)
            {
                return false;
            }
        }
    }
    for (int32 Index = 0; Index < MP_MAX; ++Index)
    {
        const auto Property = static_cast<EMaterialProperty>(Index);
        const auto* OriginalInput = Source.GetExpressionInputForProperty(Property);
        const auto* CopiedInput = Copy.GetExpressionInputForProperty(Property);
        if (OriginalInput && OriginalInput->Expression &&
            (!CopiedInput || !CopiedInput->Expression ||
                CopiedInput->Expression->GetFName() != OriginalInput->Expression->GetFName() ||
                CopiedInput->OutputIndex != OriginalInput->OutputIndex))
        {
            return false;
        }
    }
    return true;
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
        const FString Destination = BTB::PartArt::CopiedPackPackage(Package.RightChop(FCString::Strlen(SourceRoot)));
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

bool FixRigPreviewLinks(USkeletalMesh& Rig)
{
    // Pack preview links are soft back-references, outside the hard dependency copy.
    if (auto* Physics = Rig.GetPhysicsAsset(); Physics && Physics->GetPreviewMesh() != &Rig &&
        Physics->GetOutermost()->GetName().StartsWith(BTB::PartArt::ArtRoot))
    {
        Physics->SetPreviewMesh(&Rig);
        if (!SaveAsset(*Physics))
        {
            return false;
        }
    }
    if (auto* Skeleton = Rig.GetSkeleton(); Skeleton && Skeleton->GetPreviewMesh() != &Rig &&
        Skeleton->GetOutermost()->GetName().StartsWith(BTB::PartArt::ArtRoot))
    {
        Skeleton->SetPreviewMesh(&Rig);
        if (!SaveAsset(*Skeleton))
        {
            return false;
        }
    }
    return true;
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
        const bool bHover = BTB::PartArt::IsHoverMesh(Mesh);
        MeshComponent->SetRelativeTransform(bHover ? BTB::PartArt::FitMesh(Mesh, FTransform::Identity) :
            FTransform(BTB::PartArt::StaticMeshArtRotation(Mesh)));
        // Light the underside for Hover; the default studio light illuminates the top of other parts.
        Scene.SetLightDirection(bHover ? FRotator(55, 32, 0) : FRotator(-45, -35, 0));
        FAssetCompilingManager::Get().FinishAllCompilation();
        // A capture has no settled viewport to request mips before the first frame.
        UTexture::ForceUpdateTextureStreaming();
        IStreamingManager::Get().StreamAllResources();
        const FBoxSphereBounds Bounds = Mesh.GetBounds().TransformBy(MeshComponent->GetComponentTransform());
        const FVector Direction = FRotator(bHover ? -48.0 : 24.0, 40.0, 0.0).Vector();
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
    if (!Design::LoadPartCatalog(Catalog, Error))
    {
        UE_LOG(LogTemp, Error, TEXT("%s"), *Error);
        return 1;
    }
    if (FParse::Param(*Params, TEXT("VerifyOnly")))
    {
        if (!PartArt::LoadUniversalThrusterRig())
        {
            UE_LOG(LogTemp, Error, TEXT("The articulated universal thruster mesh is missing"));
            return 1;
        }
        auto* OriginalMaterial = LoadObject<UMaterial>(nullptr,
            *ObjectPath(FString(SourceRoot) + SharedPartMaterial));
        auto* CopiedMaterial = LoadObject<UMaterial>(nullptr, *ObjectPath(CopiedPackPackage(SharedPartMaterial)));
        if (!OriginalMaterial || !CopiedMaterial || !HasMatchingGraph(*OriginalMaterial, *CopiedMaterial) ||
            !CopiedMaterial->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes))
        {
            UE_LOG(LogTemp, Error, TEXT("The copied part material is missing source graph, textures or instanced mesh usage"));
            return 1;
        }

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
            // UE-only entries such as Base Core have no imported icon contract.
            if (Definition.Icon.IsNull())
            {
                continue;
            }
            const FString Prefab = FPaths::GetBaseFilename(Definition.UnityPath);
            const auto* Match = Algo::FindByPredicate(Sources,
                [&Prefab](const auto& Entry) { return Prefab == Entry.Prefab; });
            const UTexture2D* Icon = PartArt::LoadPartIcon(Definition);
            const UStaticMesh* Mesh = Match ? PartArt::LoadMesh(Definition) : nullptr;
            if (!Icon || Icon->Source.GetSizeX() != 128 || Icon->Source.GetSizeY() != 128 ||
                (Match && (!Mesh || !Mesh->GetRenderData() || Mesh->GetBounds().SphereRadius <= 0 ||
                    Mesh->GetMaterial(0) != CopiedMaterial)))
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
    auto* Rig = Cast<USkeletalMesh>(Pack.Copy(FString(SourceRoot) + UniversalThrusterRigPath));
    if (!Rig || !FixRigPreviewLinks(*Rig))
    {
        return 1;
    }
    // All matched models use this atlas. Visit it even when the meshes already exist on disk.
    auto* PartMaterial = Cast<UMaterial>(Pack.Copy(FString(SourceRoot) + SharedPartMaterial));
    if (!PartMaterial)
    {
        return 1;
    }
    const bool bRestoredUsage = !PartMaterial->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes);
    // Workshop and vehicle parts use ISMs. Standalone will substitute the default material without this permutation.
    if (bRestoredUsage)
    {
        if (!PartMaterial->SetMaterialUsage(MATUSAGE_InstancedStaticMeshes))
        {
            UE_LOG(LogTemp, Error, TEXT("Could not enable instanced mesh usage for %s"),
                *PartMaterial->GetPathName());
            return 1;
        }
        FAssetCompilingManager::Get().FinishAllCompilation();
        if (!SaveAsset(*PartMaterial))
        {
            return 1;
        }
    }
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
    if (FParse::Param(*Params, TEXT("PreviewHoverNozzle")))
    {
        auto* Mesh = PartArt::LoadMesh(TEXT("HoverThruster.prefab"));
        TArray<FColor> Pixels;
        if (!Mesh || !Studio.Render(*Mesh, Pixels))
        {
            return 1;
        }
        TArray64<uint8> Png;
        FImageUtils::PNGCompressImageArray(FPartIconStudio::Size, FPartIconStudio::Size, Pixels, Png);
        return FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("HoverNozzle.png"))) ? 0 : 1;
    }
    const bool bRebake = FParse::Param(*Params, TEXT("RebakeIcons")) ||
        bRestoredUsage;
    const bool bRebakeHover = FParse::Param(*Params, TEXT("RebakeHoverIcons"));
    const bool bRebakeSpaceKit = FParse::Param(*Params, TEXT("RebakeSpaceKitIcons"));
    int32 MatchCount = 0;
    for (const auto& Definition : Catalog)
    {
        if (Definition.Icon.IsNull())
        {
            continue;
        }
        const FString IconPath = Definition.Icon.ToSoftObjectPath().GetLongPackageName();
        // Only this tool's own output packages may be overwritten by an icon rebake.
        if (IconPath != PartArt::IconPackage(Definition.UnityPath))
        {
            continue;
        }
        const FString Prefab = FPaths::GetBaseFilename(Definition.UnityPath);
        const auto* Match = Algo::FindByPredicate(Sources, [&Prefab](const auto& Entry) { return Prefab == Entry.Prefab; });
        if (Definition.bTurret && Match)
        {
            auto* Turret = Cast<USkeletalMesh>(Pack.Copy(FString(SourceRoot) + Match->Mesh));
            if (!Turret || !FixRigPreviewLinks(*Turret))
            {
                UE_LOG(LogTemp, Error, TEXT("Cannot prepare articulated turret art for %s"), *Prefab);
                return 1;
            }
        }
        UStaticMesh* Mesh = PartArt::LoadMesh(Definition);
        if (!Mesh)
        {
            Mesh = PartArt::LoadMesh(Definition.UnityPath);
        }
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
            if (!bRebake && FPackageName::DoesPackageExist(IconPath))
            {
                continue;
            }
            auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
            Mesh = Cube ? MakeBlockThumbnailMesh(*Cube, Definition.GridSizeCells) : nullptr;
        }
        if (!Mesh || !BakeIcon(Studio, *Mesh, IconPath,
            bRebake || (bRebakeSpaceKit && Match) || (bRebakeHover && PartArt::IsHoverMesh(*Mesh))))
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
