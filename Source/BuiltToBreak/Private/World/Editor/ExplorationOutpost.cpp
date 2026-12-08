// Authors an industrial navigation landmark using reusable static-mesh batches and shared material packages.
#include "World/Editor/ExplorationOutpost.h"

#if WITH_EDITOR
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "World/BTBWorldStage.h"
#include "World/Editor/OutpostSignalHousing.h"
#include "World/VoxelWorldData.h"

namespace
{
const FName ApproachMarkersTag(TEXT("OutpostApproachMarkers"));

double GroundHeight(const ABTBWorldStage& Stage, const BTB::World::FTerrainNoise& Noise, double X, double Y)
{
    const int32 CellX = FMath::FloorToInt(X / Stage.CellSizeCm);
    const int32 CellY = FMath::FloorToInt(Y / Stage.CellSizeCm);
    return (Noise.SurfaceHeight(CellX, CellY, Stage.WorldHeight) + 1) * Stage.CellSizeCm;
}

UMaterial* OutpostMaterial(const TCHAR* Name, FLinearColor Color, float Roughness, float Metalness,
    float EmissiveStrength = 0.0f, bool bVertexColor = false)
{
    const FString Path = FString(TEXT("/Game/BTB/World/Outpost/Materials/")) + Name;
    if (FPackageName::DoesPackageExist(Path))
    {
        return LoadObject<UMaterial>(nullptr, *(Path + TEXT(".") + Name));
    }
    UPackage* Package = CreatePackage(*Path);
    UMaterial* Material = NewObject<UMaterial>(Package, Name, RF_Public | RF_Standalone);
    auto& Expressions = Material->GetExpressionCollection();
    auto* Data = Material->GetEditorOnlyData();
    auto* Tint = NewObject<UMaterialExpressionConstant3Vector>(Material);
    Tint->Constant = Color;
    Expressions.AddExpression(Tint);
    UMaterialExpression* BaseColor = Tint;
    if (bVertexColor)
    {
        auto* VertexColor = NewObject<UMaterialExpressionVertexColor>(Material);
        auto* TintVertexColor = NewObject<UMaterialExpressionMultiply>(Material);
        Expressions.AddExpression(VertexColor);
        Expressions.AddExpression(TintVertexColor);
        TintVertexColor->A.Connect(0, VertexColor);
        TintVertexColor->B.Connect(0, Tint);
        BaseColor = TintVertexColor;
    }
    Data->BaseColor.Connect(0, BaseColor);
    auto AddConstant = [&](float Value)
    {
        auto* Constant = NewObject<UMaterialExpressionConstant>(Material);
        Constant->R = Value;
        Expressions.AddExpression(Constant);
        return Constant;
    };
    Data->Roughness.Connect(0, AddConstant(Roughness));
    Data->Metallic.Connect(0, AddConstant(Metalness));
    Material->SetMaterialUsage(MATUSAGE_InstancedStaticMeshes);
    if (EmissiveStrength > 0.0f)
    {
        auto* Emission = NewObject<UMaterialExpressionMultiply>(Material);
        Emission->A.Connect(0, Tint);
        Emission->B.Connect(0, AddConstant(EmissiveStrength));
        Expressions.AddExpression(Emission);
        Data->EmissiveColor.Connect(0, Emission);
    }
    Material->PostEditChange();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString File = FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension());
    return UPackage::SavePackage(Package, Material, *File, Args) ? Material : nullptr;
}

UInstancedStaticMeshComponent& AddMeshBatch(AActor& Actor, const TCHAR* Name, UStaticMesh& Mesh, UMaterial& Material,
    bool bCastShadow)
{
    auto* Component = NewObject<UInstancedStaticMeshComponent>(&Actor, Name, RF_Transactional);
    Actor.AddInstanceComponent(Component);
    Component->SetupAttachment(Actor.GetRootComponent());
    Component->SetMobility(EComponentMobility::Static);
    Component->SetStaticMesh(&Mesh);
    Component->SetMaterial(0, &Material);
    Component->SetCollisionProfileName(TEXT("NoCollision"));
    Component->SetGenerateOverlapEvents(false);
    Component->SetCastShadow(bCastShadow);
    Component->RegisterComponent();
    return *Component;
}

AActor& PlaceGroup(UWorld& World, const TCHAR* Label, const FVector& Origin)
{
    AActor* Actor = World.SpawnActor<AActor>();
    auto* Root = NewObject<USceneComponent>(Actor, TEXT("SceneRoot"), RF_Transactional);
    Actor->AddInstanceComponent(Root);
    Actor->SetRootComponent(Root);
    Root->SetMobility(EComponentMobility::Static);
    Root->SetWorldLocation(Origin);
    Root->RegisterComponent();
    Actor->SetActorLabel(Label);
    Actor->SetFolderPath(TEXT("Exploration Outpost"));
    return *Actor;
}

void Place(UInstancedStaticMeshComponent& Batch, FVector OffsetCm, FVector Scale, FRotator Rotation = FRotator::ZeroRotator)
{
    Batch.AddInstance(FTransform(Rotation, OffsetCm, Scale));
}

void AuthorAtmosphere(UWorld& World)
{
    World.SpawnActor<ASkyAtmosphere>()->SetActorLabel(TEXT("Cold Mineral Sky"));
    auto* Sun = World.SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-28.0, -35.0, 0.0));
    Sun->SetActorLabel(TEXT("Low Sun"));
    Sun->GetComponent()->SetMobility(EComponentMobility::Movable);
    Sun->GetComponent()->SetIntensity(5.3f);
    Sun->GetComponent()->SetLightColor(FLinearColor(1.0f, 0.89f, 0.74f));
    Sun->GetComponent()->SetAtmosphereSunLight(true);
    Sun->GetComponent()->SetForwardShadingPriority(10);

    auto* Ambient = World.SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-52.0, 135.0, 0.0));
    Ambient->SetActorLabel(TEXT("Cool Sky Fill"));
    Ambient->GetComponent()->SetMobility(EComponentMobility::Movable);
    Ambient->GetComponent()->SetCastShadows(false);
    Ambient->GetComponent()->SetIntensity(1.45f);
    Ambient->GetComponent()->SetLightColor(FLinearColor(0.60f, 0.76f, 1.0f));
    Ambient->GetComponent()->SetAtmosphereSunLight(false);
    Ambient->GetComponent()->SetForwardShadingPriority(-1);

    auto* Sky = World.SpawnActor<ASkyLight>();
    Sky->SetActorLabel(TEXT("Diffuse Sky"));
    Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    Sky->GetLightComponent()->SetRealTimeCapture(false);
    Sky->GetLightComponent()->SetIntensity(0.8f);

    auto* Fog = World.SpawnActor<AExponentialHeightFog>();
    Fog->SetActorLabel(TEXT("Mineral Dust"));
    Fog->GetComponent()->SetFogInscatteringColor(FLinearColor(0.48f, 0.57f, 0.64f));
    Fog->GetComponent()->SetFogDensity(0.035f);
    Fog->GetComponent()->SetFogHeightFalloff(0.16f);
    Fog->GetComponent()->SetStartDistance(4500.0f);
    Fog->GetComponent()->SetVolumetricFog(false);

    auto* Post = World.SpawnActor<APostProcessVolume>();
    Post->SetActorLabel(TEXT("Outpost Exposure"));
    Post->bUnbound = true;
    Post->Settings.bOverride_AutoExposureMinBrightness = true;
    Post->Settings.bOverride_AutoExposureMaxBrightness = true;
    Post->Settings.AutoExposureMinBrightness = 0.0f;
    Post->Settings.AutoExposureMaxBrightness = 0.0f;
    Post->Settings.bOverride_AutoExposureBias = true;
    Post->Settings.AutoExposureBias = 0.24f;
    Post->Settings.bOverride_BloomIntensity = true;
    Post->Settings.BloomIntensity = 0.21f;
}

void AuthorRelay(UWorld& World, const FVector& Origin, UStaticMesh& Cube, UStaticMesh& Cylinder, UStaticMesh& Cone,
    UMaterial& Frame, UMaterial& Panel, UMaterial& Signal)
{
    AActor& Station = PlaceGroup(World, TEXT("01 | Rangefinding Relay"), Origin);
    auto& Frames = AddMeshBatch(Station, TEXT("Frame"), Cube, Frame, true);
    auto& Panels = AddMeshBatch(Station, TEXT("MetalPanels"), Cube, Panel, true);
    auto& Hardware = AddMeshBatch(Station, TEXT("Hardware"), Cylinder, Panel, true);
    auto& Lamps = AddMeshBatch(Station, TEXT("SignalStrips"), Cube, Signal, false);
    auto& Antenna = AddMeshBatch(Station, TEXT("Antenna"), Cone, Panel, true);

    Place(Frames, {0, 0, -130}, {9.6, 6.8, 3.0});
    Place(Panels, {0, 0, 45}, {9.8, 7.0, 0.55});
    Place(Frames, {190, 0, 197}, {4.6, 5.4, 3.0});
    Place(Panels, {195, 0, 349}, {5.0, 5.9, 0.55});
    Place(Panels, {-250, 175, 108}, {2.25, 1.7, 1.2});
    Place(Panels, {-250, -175, 108}, {2.25, 1.7, 1.2});
    for (double Y : {-280.0, 280.0})
    {
        Place(Lamps, {197, Y, 288}, {3.8, 0.13, 0.14});
        Place(Frames, {-475, Y, 85}, {0.24, 0.32, 1.25});
    }
    for (double Y : {-155.0, 0.0, 155.0})
    {
        Place(Lamps, {-45, Y, 220}, {0.13, 0.95, 0.16});
    }
    Place(Hardware, {190, 0, 535}, {0.50, 0.50, 3.5});
    Place(Hardware, {190, 0, 680}, {1.80, 1.80, 0.52});
    Place(Antenna, {170, 0, 738}, {2.4, 2.4, 0.37}, FRotator(22, 180, 0));
    Place(Lamps, {70, 0, 733}, {0.18, 1.32, 0.13}, FRotator(0, 0, 22));
}

void AuthorServicePad(UWorld& World, const FVector& Origin, UStaticMesh& Cube, UStaticMesh& Cylinder,
    UMaterial& Frame, UMaterial& Panel, UMaterial& Signal)
{
    AActor& Pad = PlaceGroup(World, TEXT("02 | Maintenance Pad"), Origin);
    auto& Deck = AddMeshBatch(Pad, TEXT("Deck"), Cylinder, Frame, true);
    auto& Equipment = AddMeshBatch(Pad, TEXT("Equipment"), Cube, Panel, true);
    auto& Paint = AddMeshBatch(Pad, TEXT("PaintAndMarkers"), Cube, Signal, false);
    Place(Deck, {0, 0, -112}, {8.6, 8.6, 2.35});
    Place(Equipment, {275, 0, 39}, {1.4, 3.5, 0.65});
    for (double Y : {-225.0, 225.0})
    {
        Place(Paint, {0, Y, 10}, {3.8, 0.14, 0.03});
        Place(Paint, {-187, Y, 10}, {0.14, 1.15, 0.03});
        Place(Equipment, {257, Y, 72}, {0.5, 0.52, 1.42});
        Place(Paint, {257, Y, 144}, {0.52, 0.54, 0.06});
    }
    Place(Paint, {-12, 0, 10}, {1.8, 0.15, 0.03});
    Place(Paint, {-12, 0, 10}, {0.15, 1.8, 0.03});
}

void AuthorApproachMarkers(UWorld& World, const ABTBWorldStage& Stage, UStaticMesh& Cube, UStaticMesh& Housing, UMaterial& Frame,
    UMaterial& Panel, UMaterial& Signal)
{
    AActor& Markers = PlaceGroup(World, TEXT("04 | Maintenance Approach Markers"), FVector::ZeroVector);
    Markers.Tags.Add(ApproachMarkersTag);
    auto& Bases = AddMeshBatch(Markers, TEXT("BasesAndMasts"), Cube, Frame, true);
    auto& Panels = AddMeshBatch(Markers, TEXT("PanelHousings"), Housing, Panel, true);
    auto& Signals = AddMeshBatch(Markers, TEXT("SignalStrips"), Cube, Signal, false);

    const auto Noise = BTB::World::FTerrainNoise::FromSeed(Stage.Seed);
    // A pair frames the entrance from spawn. The third marker leads left toward the maintenance pad.
    const FVector2D Positions[] = {{1700, -1150}, {1700, 1150}, {2750, -1550}};
    for (const FVector2D& Position : Positions)
    {
        const FVector Ground(Position.X, Position.Y, GroundHeight(Stage, Noise, Position.X, Position.Y));
        Place(Bases, Ground + FVector(0, 0, -38), {1.6, 1.6, 1.0});
        Place(Bases, Ground + FVector(0, 0, 144), {0.44, 0.70, 3.1});
        Place(Panels, Ground + FVector(-24, 0, 304), {0.8, 1.62, 0.74});
        Place(Signals, Ground + FVector(-66, 0, 304), {0.05, 1.42, 0.38});
        Place(Signals, Ground + FVector(18, 0, 304), {0.05, 1.42, 0.38});
    }
}
}

bool BTB::Editor::AuthorExplorationOutpost(UWorld& World)
{
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterial* Terrain = OutpostMaterial(TEXT("M_OutpostTerrain"), FLinearColor::White, 0.92f, 0.0f, 0.0f, true);
    UMaterial* Frame = OutpostMaterial(TEXT("M_OutpostFrame"), {0.029f, 0.047f, 0.059f}, 0.68f, 0.35f);
    UMaterial* Panel = OutpostMaterial(TEXT("M_OutpostPanel"), {0.31f, 0.41f, 0.45f}, 0.53f, 0.25f);
    UMaterial* Signal = OutpostMaterial(TEXT("M_OutpostSignal"), {0.95f, 0.33f, 0.032f}, 0.55f, 0.0f, 0.55f);
    UMaterial* Horizon = OutpostMaterial(TEXT("M_OutpostHorizon"), {0.16f, 0.119f, 0.082f}, 1.0f, 0.0f);
    if (!Cube || !Cylinder || !Cone || !Plane || !Terrain || !Frame || !Panel || !Signal || !Horizon)
    {
        return false;
    }

    auto* Stage = World.SpawnActor<ABTBWorldStage>();
    Stage->SetActorLabel(TEXT("Exploration World Stage"));
    Stage->TerrainMaterial = Terrain;

    const BTB::World::FTerrainNoise Noise = BTB::World::FTerrainNoise::FromSeed(Stage->Seed);
    AuthorRelay(World, {4620, 2440, GroundHeight(*Stage, Noise, 4620, 2440) + 60},
        *Cube, *Cylinder, *Cone, *Frame, *Panel, *Signal);
    AuthorServicePad(World, {3420, -2170, GroundHeight(*Stage, Noise, 3420, -2170) + 80},
        *Cube, *Cylinder, *Frame, *Panel, *Signal);
    UStaticMesh* Housing = LoadOrBakeOutpostSignalHousing(*Panel);
    if (!Housing)
    {
        return false;
    }
    AuthorApproachMarkers(World, *Stage, *Cube, *Housing, *Frame, *Panel, *Signal);

    AActor& DistantGround = PlaceGroup(World, TEXT("03 | Dust Basin"), {0, 0, 300});
    DistantGround.Tags.Add(TEXT("ExplorationBackdrop"));
    auto& GroundPlane = AddMeshBatch(DistantGround, TEXT("BasinFloor"), *Plane, *Horizon, false);
    GroundPlane.SetAffectDistanceFieldLighting(false);
    Place(GroundPlane, FVector::ZeroVector, {1800, 1800, 1});

    AuthorAtmosphere(World);
    return true;
}

bool BTB::Editor::AddMissingOutpostApproachMarkers(UWorld& World, bool& bAdded)
{
    bAdded = false;
    ABTBWorldStage* Stage = nullptr;
    for (TActorIterator<AActor> It(&World); It; ++It)
    {
        if (It->ActorHasTag(ApproachMarkersTag))
        {
            return true;
        }
        if (auto* Found = Cast<ABTBWorldStage>(*It))
        {
            Stage = Found;
        }
    }

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterial* Frame = LoadObject<UMaterial>(nullptr,
        TEXT("/Game/BTB/World/Outpost/Materials/M_OutpostFrame.M_OutpostFrame"));
    UMaterial* Panel = LoadObject<UMaterial>(nullptr,
        TEXT("/Game/BTB/World/Outpost/Materials/M_OutpostPanel.M_OutpostPanel"));
    UMaterial* Signal = LoadObject<UMaterial>(nullptr,
        TEXT("/Game/BTB/World/Outpost/Materials/M_OutpostSignal.M_OutpostSignal"));
    if (!Stage || Stage->CellSizeCm <= 0.0f || !Cube || !Frame || !Panel || !Signal)
    {
        return false;
    }

    UStaticMesh* Housing = LoadOrBakeOutpostSignalHousing(*Panel);
    if (!Housing)
    {
        return false;
    }
    AuthorApproachMarkers(World, *Stage, *Cube, *Housing, *Frame, *Panel, *Signal);
    bAdded = true;
    return true;
}

bool BTB::Editor::UpgradeOutpostSignalHousings(UWorld& World, bool& bChanged)
{
    bChanged = false;
    for (TActorIterator<AActor> It(&World); It; ++It)
    {
        if (!It->ActorHasTag(ApproachMarkersTag))
        {
            continue;
        }
        TInlineComponentArray<UInstancedStaticMeshComponent*> Batches(*It);
        for (UInstancedStaticMeshComponent* Batch : Batches)
        {
            if (Batch->GetFName() != TEXT("PanelHousings"))
            {
                continue;
            }
            UMaterialInterface* Surface = Batch->GetMaterial(0);
            UMaterial* Panel = Surface ? Surface->GetMaterial() : nullptr;
            UStaticMesh* Housing = Panel ? LoadOrBakeOutpostSignalHousing(*Panel) : nullptr;
            if (!Housing)
            {
                return false;
            }
            if (Batch->GetStaticMesh() != Housing)
            {
                if (Batch->GetStaticMesh() != LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
                {
                    UE_LOG(LogTemp, Warning, TEXT("Preserved custom signal housing mesh on %s."), *It->GetActorLabel());
                    return true;
                }
                bChanged = Batch->SetStaticMesh(Housing);
                return bChanged;
            }
            return true;
        }
    }
    return false;
}

bool BTB::Editor::RefreshExplorationOutpostMaterials()
{
    static const TCHAR* Names[] = {
        TEXT("M_OutpostTerrain"), TEXT("M_OutpostFrame"), TEXT("M_OutpostPanel"),
        TEXT("M_OutpostSignal"), TEXT("M_OutpostHorizon")};
    bool bSuccess = true;
    for (const TCHAR* Name : Names)
    {
        const FString Path = FString(TEXT("/Game/BTB/World/Outpost/Materials/")) + Name;
        UMaterial* Material = LoadObject<UMaterial>(nullptr, *(Path + TEXT(".") + Name));
        if (!Material)
        {
            bSuccess = false;
            continue;
        }
        Material->SetMaterialUsage(MATUSAGE_InstancedStaticMeshes);
        Material->PostEditChange();
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        bSuccess &= UPackage::SavePackage(Material->GetPackage(), Material,
            *FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension()), Args);
    }
    return bSuccess;
}
#endif
