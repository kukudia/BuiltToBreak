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
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Misc/PackageName.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraSystem.h"
#include "StaticMeshAttributes.h"
#include "UObject/SavePackage.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/Editor/BTBBakeBlockWear.h"
#include "VFX/Editor/BTBBakeDebrisSmoke.h"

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
        !Profile->CockpitExplosion.System || !Profile->LocalExplosion.System || !Profile->DebrisSmokeMesh)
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

bool UpgradeDebrisSmokeProfile(UBTBVfxProfile& Profile)
{
    bool bChanged = false;
    const auto UpgradeFloat = [&bChanged](float& Value, float Old, float New)
    {
        if (FMath::IsNearlyEqual(Value, Old))
        {
            Value = New;
            bChanged = true;
        }
    };
    // Migrate only the stock V3 numbers (header defaults 26/110 and the manually saved 50/200 tuning);
    // custom rates and diameters stay untouched and re-running the bake never compounds the change.
    UpgradeFloat(Profile.DebrisSmokeRate, 26.0f, 100.0f);
    UpgradeFloat(Profile.DebrisSmokeRate, 50.0f, 100.0f);
    UpgradeFloat(Profile.DebrisSmokeDiameter, 110.0f, 400.0f);
    UpgradeFloat(Profile.DebrisSmokeDiameter, 200.0f, 400.0f);
    // 64 was the stock laser pool before staggered base emplacements; 256 is the new default.
    if (Profile.LaserPoolBudget == 64)
    {
        Profile.LaserPoolBudget = 256;
        bChanged = true;
    }
    return bChanged;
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

UStaticMesh* BakeBeamMesh(UMaterial& Material, const FString& Path = FString(Art) + TEXT("/Shared/SM_VfxBeam"), bool bContact = false)
{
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
    for (int32 Card = 0; Card < (bContact ? 1 : 2); ++Card)
    {
        TArray<FVertexInstanceID, TInlineAllocator<4>> Face;
        for (const FVector2f& Coord : UV)
        {
            const FVertexID Vertex = Data.CreateVertex();
            const float Edge = (Coord.Y - 0.5f) * 100.0f;
            Positions[Vertex] = bContact ? FVector3f(0, (Coord.X - 0.5f) * 100, Edge) :
                FVector3f(Coord.X * 100.0f, Card == 0 ? Edge : 0.0f, Card == 1 ? Edge : 0.0f);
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
// Analytic masks keep the beam silhouette readable at gameplay distance without a large translucent quad.
UMaterial* BakeLaserMaterial(bool bContact)
{
    const FString Path = FString(Art) / TEXT("Weapons/Laser") / (bContact ? TEXT("M_LaserContact") : TEXT("M_LaserBeam"));
    if (FPackageName::DoesPackageExist(Path))
    {
        auto* Existing = LoadAsset<UMaterial>(Path);
        if (Existing && !Existing->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes))
        {
            Existing->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
            Existing->PostEditChange();
            if (!SaveVfxAsset(*Existing))
            {
                return nullptr;
            }
        }
        return Existing;
    }
    auto* Material = NewAsset<UMaterial>(Path);
    Material->BlendMode = BLEND_Additive;
    Material->SetShadingModel(MSM_Unlit);
    Material->TwoSided = true;
    Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
    auto& Graph = Material->GetExpressionCollection();
    auto* UV = NewObject<UMaterialExpressionTextureCoordinate>(Material);
    auto* Tint = NewObject<UMaterialExpressionVectorParameter>(Material);
    Tint->ParameterName = TEXT("Tint");
    Tint->DefaultValue = FLinearColor(1, 0.2f, 0.03f);
    auto* Intensity = NewObject<UMaterialExpressionScalarParameter>(Material);
    Intensity->ParameterName = TEXT("Intensity");
    Intensity->DefaultValue = 1;
    auto* TipFade = NewObject<UMaterialExpressionScalarParameter>(Material);
    TipFade->ParameterName = TEXT("TipFade");
    TipFade->DefaultValue = 1;
    auto* Shape = NewObject<UMaterialExpressionCustom>(Material);
    Shape->OutputType = CMOT_Float3;
    Shape->Description = bContact ? TEXT("Surface spot: white core and colored halo") : TEXT("Tapered core and two halos; 13 percent miss fade");
    const FName Names[] = {TEXT("UV"), TEXT("Tint"), TEXT("Intensity"), TEXT("TipFade")};
    UMaterialExpression* Inputs[] = {UV, Tint, Intensity, TipFade};
    Shape->Inputs.SetNum(4);
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Graph.AddExpression(Inputs[Index]);
        Inputs[Index]->MaterialExpressionEditorY = Index * 150;
        Shape->Inputs[Index].InputName = Names[Index];
        Shape->Inputs[Index].Input.Connect(0, Inputs[Index]);
    }
    Shape->Code = bContact ? TEXT(
        "float r=length(UV*2-1); return Intensity*((Tint.rgb*4)*(1-smoothstep(0.15,1,r)) + 8*(1-smoothstep(0.0,0.32,r)));"
    ) : TEXT(
        "float taper=lerp(1,0.55,UV.x); float y=abs(UV.y*2-1)/taper; "
        "float core=1-smoothstep(0.015,0.10,y); float inner=1-smoothstep(0.04,0.38,y); float outer=1-smoothstep(0.10,1,y); "
        "float tip=lerp(1,1-smoothstep(0.87,1,UV.x),saturate(TipFade)); "
        "return Intensity*tip*(7*core + Tint.rgb*(4*inner + outer));"
    );
    Graph.AddExpression(Shape);
    Shape->MaterialExpressionEditorX = 400;
    Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Shape);
    Material->PostEditChange();
    return SaveVfxAsset(*Material) ? Material : nullptr;
}

bool EnsureDebrisAssets(UBTBVfxProfile& Profile)
{
    if (Profile.DebrisDissolveMaterial)
    {
        return true;
    }
    const FString Path = FString(Art) / TEXT("Destruction/Debris/M_DebrisDissolve");
    auto* Material = FPackageName::DoesPackageExist(Path) ? LoadAsset<UMaterial>(Path) : nullptr;
    if (!Material)
    {
        Material = NewAsset<UMaterial>(Path);
        Material->BlendMode = BLEND_Masked;
        Material->SetShadingModel(MSM_DefaultLit);
        Material->TwoSided = true;
        Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
        auto& Graph = Material->GetExpressionCollection();
        auto* Position = NewObject<UMaterialExpressionWorldPosition>(Material);
        auto* Progress = NewObject<UMaterialExpressionScalarParameter>(Material);
        Progress->ParameterName = TEXT("Progress");
        auto* Tint = NewObject<UMaterialExpressionVectorParameter>(Material);
        Tint->ParameterName = TEXT("Tint");
        Tint->DefaultValue = Profile.DebrisDissolveColor;
        auto* Mask = NewObject<UMaterialExpressionCustom>(Material);
        Mask->Description = TEXT("World-space erosion in 12 cm cells; Progress 0 intact, 1 gone");
        Mask->OutputType = CMOT_Float1;
        Mask->Code = TEXT("float3 p=floor(Position/12); float n=frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453); return step(Progress*1.02,n+0.01);");
        Mask->Inputs.SetNum(2);
        Mask->Inputs[0].InputName = TEXT("Position");
        Mask->Inputs[0].Input.Connect(0, Position);
        Mask->Inputs[1].InputName = TEXT("Progress");
        Mask->Inputs[1].Input.Connect(0, Progress);
        auto* Edge = NewObject<UMaterialExpressionCustom>(Material);
        Edge->Description = TEXT("Brief cyan edge at the erosion front");
        Edge->OutputType = CMOT_Float3;
        Edge->Code = TEXT("float3 p=floor(Position/12); float n=frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453)+0.01; return Tint.rgb*(0.15+5*(1-smoothstep(0,0.08,abs(n-Progress*1.02))));");
        Edge->Inputs.SetNum(3);
        Edge->Inputs[0] = Mask->Inputs[0];
        Edge->Inputs[1] = Mask->Inputs[1];
        Edge->Inputs[2].InputName = TEXT("Tint");
        Edge->Inputs[2].Input.Connect(0, Tint);
        UMaterialExpression* Nodes[] = {Position, Progress, Tint, Mask, Edge};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Nodes); ++Index)
        {
            Graph.AddExpression(Nodes[Index]);
            Nodes[Index]->MaterialExpressionEditorX = Index < 3 ? 0 : 400;
            Nodes[Index]->MaterialExpressionEditorY = Index * 150;
        }
        Material->GetEditorOnlyData()->BaseColor.Connect(0, Tint);
        Material->GetEditorOnlyData()->OpacityMask.Connect(0, Mask);
        Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Edge);
        Material->PostEditChange();
        if (!SaveVfxAsset(*Material))
        {
            return false;
        }
    }
    Profile.DebrisDissolveMaterial = Material;
    return SaveVfxAsset(Profile);
}

bool EnsureLaserAssets(UBTBVfxProfile& Profile)
{
    auto* BeamMaterial = BakeLaserMaterial(false);
    auto* ContactMaterial = BakeLaserMaterial(true);
    if (!BeamMaterial || !ContactMaterial)
    {
        return false;
    }
    bool bChanged = false;
    if (!Profile.LaserBeamMesh)
    {
        Profile.LaserBeamMesh = BakeBeamMesh(*BeamMaterial, FString(Art) / TEXT("Weapons/Laser/SM_LaserBeam"));
        bChanged = true;
    }
    if (!Profile.LaserContactMesh)
    {
        Profile.LaserContactMesh = BakeBeamMesh(*ContactMaterial, FString(Art) / TEXT("Weapons/Laser/SM_LaserContact"), true);
        bChanged = true;
    }
    return Profile.LaserBeamMesh && Profile.LaserContactMesh && (!bChanged || SaveVfxAsset(Profile));
}

}
#endif

int32 UBTBBakeGameVfxCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    if (!BakeBTBBlockWear())
    {
        return 1;
    }
    const FString ProfilePath = FPackageName::ObjectPathToPackageName(FString(UBTBVfxProfile::ObjectPath));
    auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    if (FPackageName::DoesPackageExist(ProfilePath))
    {
        auto* Profile = LoadObject<UBTBVfxProfile>(nullptr, UBTBVfxProfile::ObjectPath);
        if (!Profile || !EnsureLaserAssets(*Profile) || !EnsureDebrisAssets(*Profile))
        {
            return 1;
        }
        if (UpgradeDebrisSmokeProfile(*Profile) && !SaveVfxAsset(*Profile))
        {
            return 1;
        }
        // One-time upgrade of the legacy fade-only smoke material to fade + per-instance brightness.
        if (!BakeBTBDebrisSmoke())
        {
            return 1;
        }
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
    Profile->DebrisSmokeMesh = BakeBTBDebrisSmoke();
    return Profile->DebrisSmokeMesh && EnsureLaserAssets(*Profile) && EnsureDebrisAssets(*Profile) &&
        SaveVfxAsset(*Profile) && ValidateArt(Registry) ? 0 : 1;
#else
    return 1;
#endif
}
