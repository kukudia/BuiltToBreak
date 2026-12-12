// Copies curated VFX and their dependency closure. Existing authored profiles are never overwritten.
#include "VFX/Editor/BTBBakeGameVfxCommandlet.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "IAssetTools.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Misc/PackageName.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraSystem.h"
#include "StaticMeshAttributes.h"
#include "UObject/SavePackage.h"
#include "VFX/BTBVfxProfile.h"

namespace
{
constexpr const TCHAR* Art = TEXT("/Game/BTB/Art/VFX");
constexpr const TCHAR* Cannon = TEXT("/Game/WeaponBulletVFX/NS/VFX_SmgBig");
constexpr const TCHAR* Laser = TEXT("/Game/WeaponBulletVFX/NS/VFX_Laser");
constexpr const TCHAR* Trail = TEXT("/Game/WeaponBulletVFX/__GenericSource/Texture/T_Energy_trail_04");
constexpr const TCHAR* Air = TEXT("/Game/NiagaraExplosion01/Niagaras/Air/N_ExplosionAir_005");

bool IsSourcePack(const FString& Path)
{
    return Path.StartsWith(TEXT("/Game/WeaponBulletVFX/")) || Path.StartsWith(TEXT("/Game/NiagaraExplosion01/"));
}

FString ArtPath(const FString& Source)
{
    if (Source.StartsWith(TEXT("/Game/NiagaraExplosion01/")))
    {
        return FString(Art) / TEXT("Destruction") / Source.RightChop(FCString::Strlen(TEXT("/Game/NiagaraExplosion01/")));
    }
    return FString(Art) / TEXT("Weapons") / Source.RightChop(FCString::Strlen(TEXT("/Game/WeaponBulletVFX/")));
}

template<class T>
T* LoadAsset(const FString& Package)
{
    const FString ObjectName = Package + TEXT(".") + FPackageName::GetShortName(Package);
    return LoadObject<T>(nullptr, *ObjectName);
}

template<class T>
T* NewAsset(const FString& Package)
{
    return NewObject<T>(CreatePackage(*Package), FName(*FPackageName::GetShortName(Package)),
        RF_Public | RF_Standalone);
}

bool SaveVfxAsset(UObject& Asset)
{
    FAssetRegistryModule::AssetCreated(&Asset);
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(Asset.GetOutermost()->GetName(),
        FPackageName::GetAssetPackageExtension());
    return UPackage::SavePackage(Asset.GetOutermost(), &Asset, *Filename, Args);
}

bool CopyArt(IAssetRegistry& Registry)
{
    TArray<FName> Pending{Cannon, Laser, Trail, Air};
    TMap<FString, FString> Copies;
    while (!Pending.IsEmpty())
    {
        const FName Name = Pending.Pop();
        const FString Source = Name.ToString();
        if (Copies.Contains(Source) || !IsSourcePack(Source))
        {
            continue;
        }
        if (!FPackageName::DoesPackageExist(Source))
        {
            UE_LOG(LogTemp, Error, TEXT("Missing VFX dependency: %s"), *Source);
            return false;
        }
        Copies.Add(Source, ArtPath(Source));
        TArray<FName> Dependencies;
        Registry.GetDependencies(Name, Dependencies);
        Pending.Append(Dependencies);
    }
    // One transitive copy lets AssetTools retarget references between all copied packages.
    auto& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
    FDuplicatedObjects Duplicates;
    if (!AssetTools.AdvancedCopyPackages(Copies, false, false, &Duplicates))
    {
        return false;
    }
    TArray<UPackage*> Packages;
    TMap<FSoftObjectPath, FSoftObjectPath> Redirects;
    for (const auto& PackageObjects : Duplicates)
    {
        for (const auto& Pair : PackageObjects)
        {
            if (UObject* Copy = Pair.Value.Get())
            {
                Packages.AddUnique(Copy->GetOutermost());
                Redirects.Add(Pair.Key.ToSoftObjectPath(), Pair.Value.ToSoftObjectPath());
            }
        }
    }
    AssetTools.RenameReferencingSoftObjectPaths(Packages, Redirects);

    // Explicit saves are required in commandlets, where the interactive autosave can do nothing.
    for (const auto& Pair : Copies)
    {
        UObject* Copy = LoadAsset<UObject>(Pair.Value);
        if (!Copy || !SaveVfxAsset(*Copy))
        {
            return false;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("Saved %d selected VFX and dependency packages."), Copies.Num());
    return true;
}

bool ValidateArt(IAssetRegistry& Registry)
{
    Registry.ScanPathsSynchronous({Art}, true, false);
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(FName(Art), Assets, true, true);
    TArray<FName> Dependencies;
    for (const FAssetData& Asset : Assets)
    {
        Dependencies.Reset();
        Registry.GetDependencies(Asset.PackageName, Dependencies);
        for (const FName Dependency : Dependencies)
        {
            const FString Path = Dependency.ToString();
            if (IsSourcePack(Path) || (Path.StartsWith(TEXT("/Game/")) && !FPackageName::DoesPackageExist(Path)))
            {
                UE_LOG(LogTemp, Error, TEXT("Unmigrated VFX reference: %s -> %s"),
                    *Asset.PackageName.ToString(), *Path);
                return false;
            }
        }
    }
    const auto* Profile = LoadObject<UBTBVfxProfile>(nullptr, UBTBVfxProfile::ObjectPath);
    if (!Profile || !Profile->BeamMesh || !Profile->CannonMuzzle.System || !Profile->LaserMuzzle.System ||
        !Profile->CockpitExplosion.System || !Profile->LocalExplosion.System)
    {
        return false;
    }
    for (auto* System : {Profile->CannonMuzzle.System.Get(), Profile->LaserMuzzle.System.Get(),
        Profile->CockpitExplosion.System.Get(), Profile->LocalExplosion.System.Get()})
    {
        System->WaitForCompilationComplete();
        if (!System->IsValid() || (FApp::CanEverRender() && !System->IsReadyToRun()))
        {
            UE_LOG(LogTemp, Error, TEXT("VFX system failed validation: %s"), *System->GetPathName());
            return false;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("Validated the profile and %d independent VFX packages."), Assets.Num());
    return true;
}

UNiagaraSystem* PrepareMuzzle(const TCHAR* Source)
{
    auto* System = LoadAsset<UNiagaraSystem>(ArtPath(Source));
    if (!System)
    {
        return nullptr;
    }
    for (FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
    {
        const FString Name = Handle.GetName().ToString();
        UE_LOG(LogTemp, Display, TEXT("%s emitter: %s"), Source, *Name);
        if (Name.Contains(TEXT("bullet")) || Name.Contains(TEXT("beam")) || Name.Contains(TEXT("audio")) ||
            Name.Contains(TEXT("sound")) || Name.Contains(TEXT("light")))
        {
            Handle.SetIsEnabled(false, *System, false);
        }
    }
    auto& Parameters = System->GetExposedParameters();
    Parameters.SetParameterValue(FNiagaraBool(false),
        FNiagaraVariable(FNiagaraTypeDefinition::GetBoolDef(), TEXT("User.AudioOn")));
    System->RequestCompile(false);
    System->WaitForCompilationComplete();
    return SaveVfxAsset(*System) ? System : nullptr;
}

UMaterial* BakeBeamMaterial()
{
    const FString Path = FString(Art) + TEXT("/Shared/M_VfxBeam");
    if (FPackageName::DoesPackageExist(Path))
    {
        return LoadAsset<UMaterial>(Path);
    }
    auto* Texture = LoadAsset<UTexture2D>(ArtPath(Trail));
    if (!Texture)
    {
        return nullptr;
    }
    auto* Material = NewAsset<UMaterial>(Path);
    Material->BlendMode = BLEND_Additive;
    Material->SetShadingModel(MSM_Unlit);
    Material->TwoSided = true;
    auto& Graph = Material->GetExpressionCollection();
    auto* UV = NewObject<UMaterialExpressionTextureCoordinate>(Material);
    auto* Tint = NewObject<UMaterialExpressionVectorParameter>(Material);
    Tint->ParameterName = TEXT("Tint");
    Tint->DefaultValue = FLinearColor::White;
    auto* Sample = NewObject<UMaterialExpressionTextureSample>(Material);
    Sample->Texture = Texture;
    Sample->AutoSetSampleType();
    Sample->Coordinates.Connect(0, UV);
    auto* Glow = NewObject<UMaterialExpressionCustom>(Material);
    Glow->Description = TEXT("Soft colored beam using the imported energy trail");
    Glow->OutputType = CMOT_Float3;
    const FName Names[] = {TEXT("UV"), TEXT("Tint"), TEXT("Trail")};
    UMaterialExpression* Inputs[] = {UV, Tint, Sample};
    Glow->Inputs.SetNum(3);
    for (int32 Index = 0; Index < 3; ++Index)
    {
        Inputs[Index]->MaterialExpressionEditorY = Index * 150;
        Graph.AddExpression(Inputs[Index]);
        Glow->Inputs[Index].InputName = Names[Index];
        Glow->Inputs[Index].Input.Connect(0, Inputs[Index]);
    }
    Glow->MaterialExpressionEditorX = 350;
    Glow->Code = TEXT("float y = abs(UV.y * 2 - 1);\n"
        "float edge = (1 - smoothstep(0.25, 1, y)) * smoothstep(0, 0.10, UV.x) * (1 - smoothstep(0.90, 1, UV.x));\n"
        "float art = dot(Trail.rgb, float3(0.33, 0.34, 0.33));\n"
        "return edge * (Tint.rgb * (1.5 + 4 * art) + 1.8 * (1 - smoothstep(0, 0.18, y)));");
    Graph.AddExpression(Glow);
    Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Glow);
    Material->PostEditChange();
    return SaveVfxAsset(*Material) ? Material : nullptr;
}

UStaticMesh* BakeBeamMesh(UMaterial& Material)
{
    const FString Path = FString(Art) + TEXT("/Shared/SM_VfxBeam");
    if (FPackageName::DoesPackageExist(Path))
    {
        return LoadAsset<UStaticMesh>(Path);
    }

    FMeshDescription Data;
    FStaticMeshAttributes Attributes(Data);
    Attributes.Register();
    auto Positions = Attributes.GetVertexPositions();
    auto UVs = Attributes.GetVertexInstanceUVs();
    UVs.SetNumChannels(1);
    const FName Slot(TEXT("Energy"));
    const auto Group = Data.CreatePolygonGroup();
    Attributes.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
    const FVector2f UV[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    // Two cards keep a clear beam from an orbiting camera while preserving exact endpoints.
    for (int32 Card = 0; Card < 2; ++Card)
    {
        TArray<FVertexInstanceID, TInlineAllocator<4>> Face;
        for (const FVector2f& Coord : UV)
        {
            const FVertexID Vertex = Data.CreateVertex();
            const float Edge = (Coord.Y - 0.5f) * 100.0f;
            Positions[Vertex] = {Coord.X * 100.0f, Card == 0 ? Edge : 0.0f, Card == 1 ? Edge : 0.0f};
            const FVertexInstanceID Instance = Data.CreateVertexInstance(Vertex);
            UVs.Set(Instance, 0, Coord);
            Face.Add(Instance);
        }
        Data.CreatePolygon(Group, Face);
    }
    auto* Mesh = NewAsset<UStaticMesh>(Path);
    Mesh->GetStaticMaterials().Add(FStaticMaterial(&Material, Slot, Slot));
    const TArray<const FMeshDescription*> Lods{&Data};
    if (!Mesh->BuildFromMeshDescriptions(Lods, UStaticMesh::FBuildMeshDescriptionsParams{}))
    {
        return nullptr;
    }
    Mesh->GetSourceModel(0).BuildSettings.bGenerateLightmapUVs = false;
    Mesh->PostEditChange();
    return SaveVfxAsset(*Mesh) ? Mesh : nullptr;
}
}
#endif

int32 UBTBBakeGameVfxCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    const FString ProfilePath = FPackageName::ObjectPathToPackageName(FString(UBTBVfxProfile::ObjectPath));
    auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    if (FPackageName::DoesPackageExist(ProfilePath))
    {
        return ValidateArt(Registry) ? 0 : 1;
    }
    Registry.ScanPathsSynchronous({TEXT("/Game/WeaponBulletVFX"), TEXT("/Game/NiagaraExplosion01")}, true);
    if (!CopyArt(Registry))
    {
        return 1;
    }
    auto* CannonSystem = PrepareMuzzle(Cannon);
    auto* LaserSystem = PrepareMuzzle(Laser);
    auto* AirSystem = LoadAsset<UNiagaraSystem>(ArtPath(Air));
    auto* Material = BakeBeamMaterial();
    auto* Mesh = Material ? BakeBeamMesh(*Material) : nullptr;
    if (!CannonSystem || !LaserSystem || !AirSystem || !Mesh)
    {
        UE_LOG(LogTemp, Error, TEXT("Default VFX require three Niagara systems and a beam mesh."));
        return 1;
    }
    auto* Profile = NewAsset<UBTBVfxProfile>(ProfilePath);
    Profile->CannonMuzzle = {CannonSystem, 2.0f};
    Profile->LaserMuzzle = {LaserSystem, 1.5f};
    Profile->CockpitExplosion = {AirSystem, 3.5f};
    Profile->LocalExplosion = {AirSystem, 1.4f};
    Profile->BeamMesh = Mesh;
    return SaveVfxAsset(*Profile) && ValidateArt(Registry) ? 0 : 1;
#else
    return 1;
#endif
}
