// Workshop presentation. The actor never edits the construct: it mirrors the core session, draws the
// grid/ghost/connectors/selection through DrawDebug and plays build audio plus transient wire pulses.
#include "Build/BTBBuildStage.h"
#include "Design/StructuralMaterials.h"
#include "Build/PartArt.h"
#include "Siege/HangarRules.h"

#include "BTBAudioSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Build/BTBBuildAxisHandles.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogBTBBuildStage, Log, All);

namespace
{
constexpr float GridExtentCm = 3000.0f;
constexpr float GridStepCm = 100.0f;
constexpr int32 MaxConnectorHints = 512;

FColor ColorForKind(BTB::Build::EBuildTargetKind Kind)
{
    switch (Kind)
    {
    case BTB::Build::EBuildTargetKind::PlayerDesign: return FColor(80, 220, 120);
    case BTB::Build::EBuildTargetKind::EnemyDesign: return FColor(235, 90, 80);
    case BTB::Build::EBuildTargetKind::BuildingDesign: return FColor(240, 170, 70);
    case BTB::Build::EBuildTargetKind::BaseDesign: return FColor(90, 190, 240);
    default: return FColor::White;
    }
}

FLinearColor LinearForKind(BTB::Build::EBuildTargetKind Kind)
{
    return FLinearColor::FromSRGBColor(ColorForKind(Kind));
}

void AddHangarShell(UInstancedStaticMeshComponent& Batch, const FTransform& Pose, const FIntVector& Dimensions,
    TOptional<BTB::Siege::EHangarEntrance> Entrance)
{
    const auto Size = BTB::Siege::FHangarSize::FromDesignGrid(Dimensions);
    const FTransform Frame(Pose.GetRotation(), Pose.GetLocation());
    for (auto Tile : BTB::Siege::HangarShellTiles(Size, Entrance.Get(BTB::Siege::EHangarEntrance::Front)))
    {
        Tile.SetScale3D(FVector(1.0, 1.96, 1.96));
        Batch.AddInstance(Tile * Frame, true);
    }
}
}

ABTBBuildStage::ABTBBuildStage()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;

    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    RootComponent = SceneRoot;

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

    Floor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BuildFloor"));
    Floor->SetupAttachment(SceneRoot);
    Floor->SetMobility(EComponentMobility::Movable);
    Floor->SetStaticMesh(Cube.Object);
    Floor->SetRelativeLocation(FVector(0.0f, 0.0f, -10.0f));
    Floor->SetRelativeScale3D(FVector(120.0f, 120.0f, 0.2f));
    Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Floor->SetCastShadow(false);

    Parts = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ConstructParts"));
    Parts->SetupAttachment(SceneRoot);
    Parts->SetMobility(EComponentMobility::Movable);
    Parts->SetStaticMesh(Cube.Object);
    Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Parts->SetCastShadow(true);

    Ghost = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BuildGhost"));
    Ghost->SetupAttachment(SceneRoot);
    Ghost->SetMobility(EComponentMobility::Movable);
    Ghost->SetStaticMesh(Cube.Object);
    Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Ghost->SetCastShadow(false);
    Ghost->SetVisibility(false);

    Selection = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BuildSelection"));
    Selection->SetupAttachment(SceneRoot);
    Selection->SetMobility(EComponentMobility::Movable);
    Selection->SetStaticMesh(Cube.Object);
    Selection->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Selection->SetCastShadow(false);
    Selection->SetVisibility(false);

    HangarShell = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WorkshopHangarShell"));
    HangarGhost = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WorkshopHangarGhost"));
    CoreParts = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WorkshopBaseCores"));
    for (auto* Batch : {HangarShell.Get(), HangarGhost.Get(), CoreParts.Get()})
    {
        Batch->SetupAttachment(SceneRoot);
        Batch->SetMobility(EComponentMobility::Movable);
        Batch->SetStaticMesh(Cube.Object);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetCastShadow(false);
    }

    Foundation = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BuildFoundation"));
    Foundation->SetupAttachment(SceneRoot);
    Foundation->SetMobility(EComponentMobility::Movable);
    Foundation->SetStaticMesh(Cube.Object);
    Foundation->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Foundation->SetCastShadow(false);
    Foundation->SetVisibility(false);
}

void ABTBBuildStage::BeginPlay()
{
    Super::BeginPlay();
    EnsureMaterials();
    if (Workshop)
    {
        ApplyTargetPalette();
        RefreshBlocks();
        UpdateSelection();
    }
}

void ABTBBuildStage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (Workshop)
    {
        Workshop->OnChanged.RemoveAll(this);
        Workshop->OnAction.RemoveAll(this);
    }
    Workshop = nullptr;
    Super::EndPlay(EndPlayReason);
}

void ABTBBuildStage::EnsureMaterials()
{
    if (!Floor || !Parts || !Ghost || !Selection || !Foundation)
    {
        return;
    }
    if (BaseMaterial)
    {
        return;
    }
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube)
    {
        if (!Floor->GetStaticMesh())
        {
            Floor->SetStaticMesh(Cube);
        }
        if (!Parts->GetStaticMesh())
        {
            Parts->SetStaticMesh(Cube);
        }
        if (!Ghost->GetStaticMesh())
        {
            Ghost->SetStaticMesh(Cube);
        }
        if (!Selection->GetStaticMesh())
        {
            Selection->SetStaticMesh(Cube);
        }
        if (!Foundation->GetStaticMesh())
        {
            Foundation->SetStaticMesh(Cube);
        }
    }

    // WorldGridMaterial keeps the 1 m build cells readable in the graybox; BasicShapeMaterial is the
    // fallback and the color-parameter base for ghost/selection.
    if (UMaterialInterface* GridMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial")))
    {
        Floor->SetMaterial(0, GridMaterial);
    }
    BaseMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (BaseMaterial)
    {
        if (!Floor->GetMaterial(0))
        {
            Floor->SetMaterial(0, BaseMaterial);
        }
        PartsMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        GhostMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        // The preview replaces the selected mesh's materials for the duration of selection.
        UMaterialInterface* SelectionBase = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/BTB/Art/Structure/M_Structure_glass.M_Structure_glass"));
        if (SelectionBase)
        {
            SelectionMaterial = UMaterialInstanceDynamic::Create(SelectionBase, this);
        }
        FoundationMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        if (PartsMaterial)
        {
            Parts->SetMaterial(0, PartsMaterial);
        }
        if (GhostMaterial)
        {
            Ghost->SetMaterial(0, GhostMaterial);
            HangarGhost->SetMaterial(0, GhostMaterial);
        }
        HangarShell->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/BTB/Maps/Materials/M_MeridianHangarShell.M_MeridianHangarShell")));
        CoreParts->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/BTB/Maps/Materials/M_MeridianCore.M_MeridianCore")));
        if (FoundationMaterial)
        {
            FoundationMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.12f, 0.15f, 0.18f, 1.0f));
            Foundation->SetMaterial(0, FoundationMaterial);
        }
    }
    ApplyTargetPalette();
}

void ABTBBuildStage::ApplyTargetPalette()
{
    if (!Workshop)
    {
        return;
    }
    const FLinearColor Color = LinearForKind(Workshop->GetTargetKind());
    if (PartsMaterial)
    {
        // Keep hulls readable against the grid: a desaturated faction tint, not a neon overlay.
        PartsMaterial->SetVectorParameterValue(TEXT("Color"), Color * 0.45f + FLinearColor(0.16f, 0.18f, 0.2f, 1.0f));
    }
    if (SelectionMaterial)
    {
        SelectionMaterial->SetVectorParameterValue(TEXT("Color"), Color * 0.8f + FLinearColor(0.2f, 0.2f, 0.2f, 1.0f));
        SelectionMaterial->SetVectorParameterValue(TEXT("BaseColor"),
            Color * 0.8f + FLinearColor(0.2f, 0.2f, 0.2f, 1.0f));
        SelectionMaterial->SetScalarParameterValue(TEXT("Opacity"), 0.45f);
    }
    if (GhostMaterial)
    {
        const FLinearColor GhostColor = LastPreview.bValid
            ? FLinearColor(0.15f, 1.0f, 0.45f, 1.0f)
            : FLinearColor(1.0f, 0.18f, 0.12f, 0.7f);
        GhostMaterial->SetVectorParameterValue(TEXT("Color"), GhostColor);
    }
}

void ABTBBuildStage::InitializeStage(BTB::Build::FBuildWorkshop* InWorkshop)
{
    bDiagnosticsDirty = true;
    if (Workshop)
    {
        Workshop->OnChanged.RemoveAll(this);
        Workshop->OnAction.RemoveAll(this);
    }
    Workshop = InWorkshop;
    if (Workshop)
    {
        Workshop->OnChanged.AddUObject(this, &ABTBBuildStage::HandleWorkshopChanged);
        Workshop->OnAction.AddUObject(this, &ABTBBuildStage::HandleWorkshopAction);
    }
    EnsureMaterials();
    ApplyTargetPalette();
    RefreshBlocks();
    UpdateSelection();
    bInitialized = true;
}

void ABTBBuildStage::HandleWorkshopChanged()
{
    bDiagnosticsDirty = true;
    ApplyTargetPalette();
    RefreshBlocks();
    UpdateSelection();
}

void ABTBBuildStage::HandleWorkshopAction(BTB::Build::EBuildAction Action, int32 BlockId)
{
    PlayBuildFeedback(Action, BlockId);
}

void ABTBBuildStage::RefreshBlocks()
{
    if (!Parts || !Foundation)
    {
        return;
    }
    DesignReveal.Reset();
    ResetBlockVisuals();
    if (!Workshop || !Workshop->HasSession())
    {
        return;
    }
    AppendBlockVisuals(Workshop->GetSession().GetBlockCount());
    UpdateFoundation(GetConstructBounds());
}

void ABTBBuildStage::ResetBlockVisuals()
{
    Parts->ClearInstances();
    HangarShell->ClearInstances();
    CoreParts->ClearInstances();
    BTB::PartArt::ClearBatches(ArtBatches);
    BTB::PartArt::ClearStructuralInstances(*Parts);
    RevealMeshesByType.Reset();
    RenderedBlockCount = 0;
    RenderedMassKg = 0.0;
    RenderedRequiredPower = 0.0f;
    RenderedGeneratorOutput = 0.0f;
    Foundation->SetVisibility(false);
}

void ABTBBuildStage::AppendBlockVisuals(int32 EndIndex)
{
    const auto Blocks = MakeArrayView(Workshop->GetSession().GetBlocks());
    const auto* Selected = SelectionMaterial ? Workshop->GetSelectedBlock() : nullptr;
    for (; RenderedBlockCount < EndIndex; ++RenderedBlockCount)
    {
        const auto& Block = Blocks[RenderedBlockCount];
        const FVector Scale(Block.Dimensions.X, Block.Dimensions.Y, Block.Dimensions.Z);
        const auto* Definition = Workshop->FindPart(Block.PartTypeId);
        UStaticMesh** Cached = Definition ? RevealMeshesByType.Find(Definition->Id) : nullptr;
        UStaticMesh* Mesh = Cached ? *Cached : nullptr;
        if (Definition && !Cached)
        {
            Mesh = RevealMeshesByType.Add(Definition->Id, BTB::PartArt::LoadMesh(*Definition));
        }
        const FTransform Pose(Block.Rotation, Block.CenterCm, Scale);
        if (&Block != Selected)
        {
            if (Definition && Definition->bHangar)
            {
                AddHangarShell(*HangarShell, Pose, Block.Dimensions, Block.HangarEntrance);
            }
            else if (Definition && Definition->bBaseCore)
            {
                CoreParts->AddInstance(Pose, true);
            }
            else if (Block.MaterialId.IsEmpty())
            {
                BTB::PartArt::AddInstance(*Parts, ArtBatches, Mesh, Pose);
            }
            else
            {
                BTB::PartArt::AddStructuralInstance(*Parts, Block.MaterialId, Pose);
            }
        }
        if (Definition)
        {
            RenderedMassKg += BTB::Design::ResolveStructuralProperties(*Definition, Block.MaterialId, Scale).MassKg;
            if (Definition->Power.IsSet())
            {
                const auto& Power = Definition->Power.GetValue();
                if (Power.Role == BTB::Power::EPowerRole::Load)
                {
                    RenderedRequiredPower += FMath::Max(0.0f, Power.StandardWorkingPower);
                }
                else if (Power.Role == BTB::Power::EPowerRole::Generator)
                {
                    RenderedGeneratorOutput += FMath::Max(0.0f, Power.OutputPower);
                }
            }
        }
    }
}

void ABTBBuildStage::UpdateFoundation(const FBox& Bounds)
{
    const bool bShowFoundation = Workshop->GetTarget().IsStructure() && Bounds.IsValid && RenderedBlockCount > 0;
    Foundation->SetVisibility(bShowFoundation);
    if (bShowFoundation)
    {
        const FBox Footprint = BTB::Design::FDesignFoundation::FromModuleBounds(Bounds).GetLocalBoundsCm();
        const FVector Center = Footprint.GetCenter();
        const FVector Size = Footprint.GetSize();
        Foundation->SetWorldLocation(FVector(Center.X, Center.Y, -5.0));
        Foundation->SetWorldScale3D(FVector(Size.X / 100.0, Size.Y / 100.0, 0.1));
    }
}

void ABTBBuildStage::UpdateSelection()
{
    if (!Selection)
    {
        return;
    }
    const BTB::Build::FPlacedBlock* Selected = Workshop ? Workshop->GetSelectedBlock() : nullptr;
    if (!Selected || !SelectionMaterial)
    {
        Selection->ClearInstances();
        Selection->SetVisibility(false);
        return;
    }
    LastSelectionCenterCm = Selected->CenterCm;
    const FTransform GridPose(Selected->Rotation, Selected->CenterCm,
        FVector(Selected->Dimensions.X, Selected->Dimensions.Y, Selected->Dimensions.Z));

    // Match the ordinary mesh and pose, including imported pivots.
    UStaticMesh* Mesh = Parts ? Parts->GetStaticMesh() : nullptr;
    FTransform Pose = GridPose;
    const auto* PartDefinition = Workshop->FindPart(Selected->PartTypeId);
    if (PartDefinition && !PartDefinition->bHangar && !PartDefinition->bBaseCore &&
        Selected->MaterialId.IsEmpty())
    {
        UStaticMesh** Cached = RevealMeshesByType.Find(PartDefinition->Id);
        UStaticMesh* Art = Cached ? *Cached : BTB::PartArt::LoadMesh(*PartDefinition);
        if (Art)
        {
            Mesh = Art;
            Pose = BTB::PartArt::FitMesh(*Art, GridPose);
        }
    }
    if (!Mesh)
    {
        Selection->ClearInstances();
        Selection->SetVisibility(false);
        return;
    }
    Selection->ClearInstances();
    Selection->SetStaticMesh(Mesh);
    Selection->EmptyOverrideMaterials();
    for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
    {
        Selection->SetMaterial(Slot, SelectionMaterial);
    }
    if (PartDefinition && PartDefinition->bHangar)
    {
        AddHangarShell(*Selection, GridPose, Selected->Dimensions, Selected->HangarEntrance);
    }
    else
    {
        Selection->AddInstance(Pose, true);
    }
    Selection->SetVisibility(true);
    if (SelectionMaterial)
    {
        const FLinearColor Color = Workshop->GetTool() == BTB::Build::EBuildTool::Rotate
            ? FLinearColor(0.2f, 0.85f, 1.0f, 1.0f)
            : FLinearColor(1.0f, 0.82f, 0.25f, 1.0f);
        SelectionMaterial->SetVectorParameterValue(TEXT("Color"), Color);
        SelectionMaterial->SetVectorParameterValue(TEXT("BaseColor"), Color);
        SelectionMaterial->SetScalarParameterValue(TEXT("Opacity"), 0.45f);
    }
}

void ABTBBuildStage::SetGhost(const BTB::Build::FBuildPreviewResult& Preview)
{
    LastPreview = Preview;
    HangarGhost->ClearInstances();
    // Draw the same exposed ports the placement query accepts, only while the cursor is in the world.
    for (const auto& Connector : Preview.AvailableConnectors)
    {
        FVector Right, Up;
        Connector.Normal.FindBestAxisVectors(Right, Up);
        DrawDebugCircle(GetWorld(), Connector.PositionCm + Connector.Normal * 1.5, 35.0f, 16,
            FColor(100, 240, 200), false, 0.0f, 0, 1.5f, Right, Up, false);
    }
    if (!Ghost)
    {
        return;
    }
    if (!Preview.bHit)
    {
        Ghost->SetVisibility(false);
        return;
    }
    const FVector Scale(Preview.Dimensions.X, Preview.Dimensions.Y, Preview.Dimensions.Z);
    const auto* Definition = Workshop ? Workshop->FindPart(Preview.PartTypeId) : nullptr;
    const FTransform GridPose(Preview.Rotation, Preview.CenterCm, Scale);
    if (Definition && Definition->bHangar)
    {
        AddHangarShell(*HangarGhost, GridPose, Preview.Dimensions, Preview.HangarEntrance);
        Ghost->SetVisibility(false);
    }
    else
    {
        auto* Art = Definition ? BTB::PartArt::LoadMesh(*Definition) : nullptr;
        UStaticMesh* Fallback = Parts->GetStaticMesh();
        if (UStaticMesh* Mesh = Art ? Art : Fallback; Ghost->GetStaticMesh() != Mesh)
        {
            Ghost->SetStaticMesh(Mesh);
            Ghost->EmptyOverrideMaterials();
            if (Mesh && GhostMaterial)
            {
                for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
                {
                    Ghost->SetMaterial(Slot, GhostMaterial);
                }
            }
        }
        Ghost->SetWorldTransform(Art ? BTB::PartArt::FitMesh(*Art, GridPose) : GridPose);
        Ghost->SetVisibility(true);
    }
    if (GhostMaterial)
    {
        GhostMaterial->SetVectorParameterValue(TEXT("Color"), Preview.bValid
            ? FLinearColor(0.15f, 1.0f, 0.45f, 1.0f)
            : FLinearColor(1.0f, 0.16f, 0.10f, 0.7f));
    }
}

void ABTBBuildStage::ClearGhost()
{
    LastPreview = BTB::Build::FBuildPreviewResult();
    HangarGhost->ClearInstances();
    if (Ghost)
    {
        Ghost->SetVisibility(false);
    }
}

FBox ABTBBuildStage::GetConstructBounds() const
{
    FBox Bounds(ForceInit);
    if (Workshop && Workshop->HasSession())
    {
        for (const BTB::Build::FPlacedBlock& Block : Workshop->GetSession().GetBlocks())
        {
            Bounds += Workshop->GetSession().GetGeometry().GetBounds(Block.CenterCm, Block.Rotation,
                Block.Dimensions);
        }
    }
    if (!Bounds.IsValid)
    {
        Bounds = FBox(FVector(-500.0f, -500.0f, 0.0f), FVector(500.0f, 500.0f, 300.0f));
    }
    return Bounds;
}

void ABTBBuildStage::FocusCameraOnConstruct(APawn* Pawn) const
{
    if (!Pawn)
    {
        return;
    }
    const FBox Bounds = GetConstructBounds();
    const FVector Center = Bounds.GetCenter();
    const double Radius = FMath::Max(700.0, Bounds.GetExtent().Size() * 1.8);
    const FVector Location = Center + FVector(-Radius * 0.85, -Radius * 1.15, Radius * 0.75);
    Pawn->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
    const FRotator Facing = (Center - Location).Rotation();
    if (AController* Controller = Pawn->GetController())
    {
        Controller->SetControlRotation(Facing);
    }
    else
    {
        Pawn->SetActorRotation(Facing);
    }
}

void ABTBBuildStage::BeginDesignReveal(const APawn& Pawn)
{
    if (!Workshop || !Workshop->HasSession() || Workshop->GetSession().GetBlockCount() < 2 ||
        InitialRevealInterval <= 0.0f)
    {
        return;
    }
    auto& Reveal = DesignReveal.Emplace();
    Reveal.Bounds = GetConstructBounds();
    Reveal.StartCamera = Pawn.GetActorLocation();
    Reveal.StartRotation = Pawn.GetViewRotation().Quaternion();
    Reveal.StartYaw = (Reveal.StartCamera - Reveal.Bounds.GetCenter()).Rotation().Yaw;
    Reveal.NextBlockAt = InitialRevealInterval;
    ClearGhost();
    ResetBlockVisuals();
    AppendBlockVisuals(1);
    UpdateFoundation(Reveal.Bounds);
}

void ABTBBuildStage::TickDesignReveal(APawn& Pawn, float DeltaSeconds)
{
    if (!DesignReveal)
    {
        return;
    }
    auto& Reveal = DesignReveal.GetValue();
    Reveal.Elapsed += DeltaSeconds;
    const int32 Total = Workshop->GetSession().GetBlockCount();
    int32 EndIndex = RenderedBlockCount;
    while (EndIndex < Total && Reveal.Elapsed >= Reveal.NextBlockAt)
    {
        ++EndIndex;
        const double Decay = FMath::Exp2(-Reveal.NextBlockAt / RevealIntervalHalfLife);
        Reveal.NextBlockAt += FMath::Max(static_cast<double>(MinimumRevealInterval), InitialRevealInterval * Decay);
    }
    AppendBlockVisuals(EndIndex);
    UpdateRevealCamera(Pawn, Total);
    if (EndIndex == Total)
    {
        DesignReveal.Reset();
    }
}

void ABTBBuildStage::UpdateRevealCamera(APawn& Pawn, int32 Total) const
{
    if (Total < MinimumOrbitBlocks)
    {
        return;
    }
    const auto& Reveal = DesignReveal.GetValue();
    const FVector Center = Reveal.Bounds.GetCenter();
    const double Sweep = 360.0 * Reveal.Elapsed / (OrbitSecondsPerBlock * (Total - 1));
    const double Yaw = Reveal.StartYaw + Sweep;
    const double Wave = FMath::Sin(FMath::DegreesToRadians(Yaw * 360.0 / OrbitRadiusWaveDegrees));
    const double Radius = FMath::Max(700.0, Reveal.Bounds.GetExtent().Size() * 1.8) *
        (1.0 + Wave * OrbitRadiusVariation);
    const FVector Orbit = Center + FRotator(OrbitElevation, Yaw, 0).Vector() * Radius;
    const double Blend = FMath::SmoothStep(0.0, static_cast<double>(OrbitBlendSeconds), Reveal.Elapsed);
    const FVector Camera = FMath::Lerp(Reveal.StartCamera, Orbit, Blend);
    Pawn.SetActorLocation(Camera, false, nullptr, ETeleportType::TeleportPhysics);
    if (AController* Controller = Pawn.GetController())
    {
        const FQuat Facing = (Center - Camera).Rotation().Quaternion();
        Controller->SetControlRotation(FQuat::Slerp(Reveal.StartRotation, Facing, Blend).Rotator());
    }
}

void ABTBBuildStage::FinishDesignReveal()
{
    if (DesignReveal)
    {
        AppendBlockVisuals(Workshop->GetSession().GetBlockCount());
        DesignReveal.Reset();
    }
}

void ABTBBuildStage::SetDebugDrawEnabled(bool bEnabled)
{
    bDrawDebug = bEnabled;
}

void ABTBBuildStage::ToggleDebugDraw()
{
    bDrawDebug = !bDrawDebug;
}

void ABTBBuildStage::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Workshop && !DesignReveal)
    {
        DrawAxisHandles();
        DrawDiagnostics();
        if (bDrawDebug)
        {
            DrawDebugScene();
        }
    }
}

void ABTBBuildStage::DrawAxisHandles()
{
    using namespace BTB::Build;
    const auto* Block = Workshop->GetSelectedBlock();
    const auto Tool = Workshop->GetTool();
    if (!Block || (Tool != EBuildTool::Move && Tool != EBuildTool::Rotate))
    {
        return;
    }
    const FVector Extent = Workshop->GetSession().GetGeometry().GetBounds(
        Block->CenterCm, Block->Rotation, Block->Dimensions).GetExtent();
    const FColor Colors[] = {FColor(230, 70, 60), FColor(70, 220, 90), FColor(70, 140, 240)};
    for (int32 Index = 0; Index < 3; ++Index)
    {
        if (Tool == EBuildTool::Move)
        {
            DrawDebugDirectionalArrow(GetWorld(), AxisHandles::Point(*Block, Extent, false, Index, 0),
                AxisHandles::Point(*Block, Extent, false, Index, 1), 24.0f, Colors[Index], false, -1.0f, 1, 3.0f);
            continue;
        }
        for (int32 Step = 0; Step < AxisHandles::Segments; ++Step)
        {
            DrawDebugLine(GetWorld(), AxisHandles::Point(*Block, Extent, true, Index, Step),
                AxisHandles::Point(*Block, Extent, true, Index, Step + 1), Colors[Index], false, -1.0f, 1, 2.0f);
        }
    }
}

void ABTBBuildStage::DrawDebugScene()
{
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }
    const FColor KindColor = ColorForKind(Workshop->GetTargetKind());
    const FVector Camera = Workshop->GetCameraLocation();
    const float Range = Workshop->GetBuildRangeCm();

    // Build floor grid. Major lines every 5 cells stay visible while minor cells guide snapping.
    for (int32 Offset = -static_cast<int32>(GridExtentCm); Offset <= static_cast<int32>(GridExtentCm);
         Offset += static_cast<int32>(GridStepCm))
    {
        const bool bMajor = Offset % 500 == 0;
        const FColor Color = bMajor ? FColor(110, 125, 145) : FColor(55, 65, 78);
        const float Thickness = bMajor ? 1.5f : 0.8f;
        DrawDebugLine(World, FVector(Offset, -GridExtentCm, 0.5f), FVector(Offset, GridExtentCm, 0.5f), Color,
            false, -1.0f, 0, Thickness);
        DrawDebugLine(World, FVector(-GridExtentCm, Offset, 0.5f), FVector(GridExtentCm, Offset, 0.5f), Color,
            false, -1.0f, 0, Thickness);
    }
    DrawDebugLine(World, FVector(-GridExtentCm, 0, 1.0f), FVector(GridExtentCm, 0, 1.0f), FColor(180, 60, 60),
        false, -1.0f, 0, 2.0f);
    DrawDebugLine(World, FVector(0, -GridExtentCm, 1.0f), FVector(0, GridExtentCm, 1.0f), FColor(60, 180, 80),
        false, -1.0f, 0, 2.0f);

    // Build range. The source draws a range gizmo but hides it while browsing UI; our HUD owns the cursor,
    // so the ring stays visible as a faint boundary while debug draw is on.
    DrawDebugCircle(World, FVector(Camera.X, Camera.Y, 1.0f), Range, 64, FColor(50, 70, 90), false, -1.0f, 0,
        1.0f, FVector::ForwardVector, FVector::RightVector, false);

    const BTB::Build::FBuildSession& Session = Workshop->GetSession();

    // Occupied cells and nearby connectors.
    int32 ConnectorHints = 0;
    for (const BTB::Build::FPlacedBlock& Block : Session.GetBlocks())
    {
        const FBox Bounds = Session.GetGeometry().GetBounds(Block.CenterCm, Block.Rotation, Block.Dimensions);
        DrawDebugBox(World, Bounds.GetCenter(), Bounds.GetExtent(), KindColor, false, -1.0f, 0, 0.8f);

        if (ConnectorHints >= MaxConnectorHints || FVector::DistSquared(Block.CenterCm, Camera) > 900.0 * 900.0)
        {
            continue;
        }
        const BTB::Design::FDesignPartDefinition* Definition = Workshop->FindPart(Block.PartTypeId);
        if (!Definition || !Definition->Connection.IsSet())
        {
            continue;
        }
        for (const BTB::Design::FDesignConnector& Connector : Definition->Connection->Connectors)
        {
            if (ConnectorHints++ >= MaxConnectorHints)
            {
                break;
            }
            const FVector WorldPosition = Block.CenterCm + Block.Rotation.RotateVector(Connector.PositionCm);
            const FVector WorldNormal = Block.Rotation.RotateVector(Connector.Normal);
            DrawDebugPoint(World, WorldPosition, 4.0f, FColor(255, 220, 90), false, -1.0f, 0);
            DrawDebugLine(World, WorldPosition, WorldPosition + WorldNormal * 25.0f, FColor(255, 120, 60), false,
                -1.0f, 0, 1.0f);
        }
    }

    // Selection and its camera-aligned manipulation axes.
    // The selected block is highlighted by tinting its own mesh. A debug box around it would add a
    // second, opaque-looking overlay on top of that material cue, so only the ghost keeps a box.

    // Ghost validity box; the solid ghost mesh covers the same cell when the material is available.
    if (LastPreview.bHit)
    {
        const FVector GhostExtent(LastPreview.Dimensions.X, LastPreview.Dimensions.Y, LastPreview.Dimensions.Z);
        DrawDebugBox(World, LastPreview.CenterCm, GhostExtent * 50.0f, LastPreview.Rotation,
            LastPreview.bValid ? FColor(40, 255, 120) : FColor(255, 50, 40), false, -1.0f, 0, 2.5f);
    }

    // Only the rejection reason is drawn in world space; block/action statistics live in the HUD panel so
    // debug text cannot cover the palette or the toolbar.
    if (LastPreview.bHit && !LastPreview.bValid && !LastPreview.Reason.IsEmpty())
    {
        DrawDebugString(World, LastPreview.CenterCm + FVector(0, 0, 120.0), LastPreview.Reason, nullptr,
            FColor(255, 90, 70), 0.0f, true, 1.1f);
    }
}

void ABTBBuildStage::PlayBuildFeedback(BTB::Build::EBuildAction Action, int32 BlockId)
{
    FVector Location = LastFeedbackLocationCm;
    BTB::Audio::EBTBSfx Sfx = BTB::Audio::EBTBSfx::UI;

    if (Workshop && Workshop->HasSession())
    {
        if (const BTB::Build::FPlacedBlock* Block = Workshop->GetSession().FindBlock(BlockId))
        {
            Location = Block->CenterCm;
            LastFeedbackLocationCm = Location;
        }
        else if (BlockId == INDEX_NONE && Action == BTB::Build::EBuildAction::Placed &&
            !Workshop->GetSession().GetBlocks().IsEmpty())
        {
            Location = Workshop->GetSession().GetBlocks().Last().CenterCm;
            LastFeedbackLocationCm = Location;
        }
    }

    switch (Action)
    {
    case BTB::Build::EBuildAction::Placed:
        Sfx = BTB::Audio::EBTBSfx::BuildPlace;
        break;
    case BTB::Build::EBuildAction::Deleted:
        Sfx = BTB::Audio::EBTBSfx::BuildDelete;
        Location = LastSelectionCenterCm;
        break;
    case BTB::Build::EBuildAction::Moved:
    case BTB::Build::EBuildAction::Rotated:
    case BTB::Build::EBuildAction::Resized:
        Sfx = BTB::Audio::EBTBSfx::BuildRotate;
        break;
    case BTB::Build::EBuildAction::Undone:
    case BTB::Build::EBuildAction::Redone:
        Sfx = BTB::Audio::EBTBSfx::UI;
        Location = LastSelectionCenterCm;
        break;
    case BTB::Build::EBuildAction::Saved:
    case BTB::Build::EBuildAction::Loaded:
    case BTB::Build::EBuildAction::TargetChanged:
        // These are document-level events; a world pulse at a stale block location would be noise.
        LastFeedback = BTB::Build::BuildActionName(Action);
        PlaySfx(BTB::Audio::EBTBSfx::UI, Location);
        return;
    default:
        break;
    }

    // Per-operation VFX are disabled: the edit already changes the construct, and a transient world
    // pulse on every click reads as noise rather than feedback. Audio is kept.
    LastFeedback = BTB::Build::BuildActionName(Action);
    PlaySfx(Sfx, Location);
}

void ABTBBuildStage::PlayRejectedFeedback(const FVector& PositionCm)
{
    LastFeedbackLocationCm = PositionCm;
    LastFeedback = TEXT("Rejected");
    PlaySfx(BTB::Audio::EBTBSfx::BuildError, PositionCm);
}

void ABTBBuildStage::PlaySfx(BTB::Audio::EBTBSfx Sfx, const FVector& LocationCm)
{
    UWorld* World = GetWorld();
    UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
    if (!GameInstance)
    {
        return;
    }
    if (UBTBAudioSubsystem* Audio = GameInstance->GetSubsystem<UBTBAudioSubsystem>())
    {
        if (Audio->PlaySfx(Sfx, LocationCm, true, 0.8f))
        {
            ++FeedbackSoundCount;
        }
    }
}
