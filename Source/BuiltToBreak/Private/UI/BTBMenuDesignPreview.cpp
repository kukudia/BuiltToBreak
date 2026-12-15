// Assemble catalog art in an isolated preview scene, without flight or physics components.
#include "UI/BTBMenuDesignPreview.h"
#include "UI/BTBMenuPreviewMath.h"

#include "Blueprint/WidgetTree.h"
#include "Build/PartArt.h"
#include "Components/Viewport.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Design/Parts/PartCatalog.h"
#include "Design/DesignStore.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Siege/HangarRules.h"

TSharedRef<SWidget> UBTBMenuDesignPreview::RebuildWidget()
{
    if (!Viewport)
    {
        Viewport = WidgetTree->ConstructWidget<UViewport>();
        Viewport->SetBackgroundColor(FLinearColor(0.001f, 0.003f, 0.005f));
        WidgetTree->RootWidget = Viewport;
    }
    return Super::RebuildWidget();
}

void UBTBMenuDesignPreview::Clear()
{
    if (Model.IsValid())
    {
        Model->Destroy();
    }
    Model.Reset();
    Pending.Reset();
    PartCount = 0;
    LastSize = FVector2D::ZeroVector;
    OrbitSeconds = 0;
}

bool UBTBMenuDesignPreview::LoadDesign(const FString& Path)
{
    using namespace BTB::Design;
    FDesignCatalog Catalog;
    FDesignDocument Design;
    FString Error;
    if (Path.IsEmpty() || !LoadPartCatalog(Catalog, Error) ||
        !FDesignStore::Load(Path, Catalog, Design, Error))
    {
        Clear();
        return false;
    }
    SetDesign(Design);
    return PartCount > 0;
}

void UBTBMenuDesignPreview::SetDesign(const BTB::Design::FDesignDocument& Design)
{
    Clear();
    PartCount = Design.Parts.Num();
    Pending = MakeShared<BTB::Design::FDesignDocument>(Design);
}

void UBTBMenuDesignPreview::Assemble()
{
    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    UWorld* Scene = Viewport->GetViewportWorld();
    if (!Scene || !BTB::Design::LoadPartCatalog(Catalog, Error))
    {
        return;
    }
    Model = Scene->SpawnActor<AActor>();
    if (!Model.IsValid())
    {
        return;
    }
    auto* Root = NewObject<USceneComponent>(Model.Get());
    Model->SetRootComponent(Root);
    Root->RegisterComponent();
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    TMap<FString, UInstancedStaticMeshComponent*> Batches;
    TSet<FString> HangarTypes;
    for (const auto& Definition : Catalog)
    {
        if (Definition.bHangar)
        {
            HangarTypes.Add(Definition.Id);
        }
    }
    // ISM render bounds can lag a frame. Fit the camera to the authored grid immediately.
    ModelBounds.Init();
    for (const auto& Part : Pending->Parts)
    {
        const bool bHangar = HangarTypes.Contains(Part.TypeId);
        if (bHangar)
        {
            // The open shell tiles are 1.96 m thick, so the hangar's visual footprint extends ~0.48 m
            // beyond the authored cell box in width/height/depth. Include it so the fit never clips a roof.
            const FVector Scale = Part.LocalTransform.GetScale3D();
            const FVector HalfExtent(50.0 * Scale.X, 50.0 * Scale.Y + 48.0, 50.0 * Scale.Z + 48.0);
            ModelBounds += FBox(-HalfExtent, HalfExtent).TransformBy(
                FTransform(Part.LocalTransform.GetRotation(), Part.LocalTransform.GetLocation()));
        }
        else
        {
            ModelBounds += FBox(FVector(-50), FVector(50)).TransformBy(Part.LocalTransform);
        }
        auto*& Batch = Batches.FindOrAdd(Part.TypeId + TEXT(":") + Part.MaterialId);
        if (!Batch)
        {
            const auto* Definition = Catalog.FindByPredicate([&Part](const auto& D) { return D.Id == Part.TypeId; });
            auto* Mesh = Definition && !bHangar ? BTB::PartArt::LoadMesh(*Definition) : nullptr;
            Batch = NewObject<UInstancedStaticMeshComponent>(Model.Get());
            Batch->SetupAttachment(Root);
            Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Batch->SetStaticMesh(Mesh ? Mesh : Cube);
            if (bHangar)
            {
                Batch->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,
                    TEXT("/Game/BTB/Maps/Materials/M_MeridianHangarShell.M_MeridianHangarShell")));
            }
            else if (auto* Surface = BTB::PartArt::LoadStructuralSurface(Part.MaterialId))
            {
                Batch->SetMaterial(0, Surface);
            }
            Batch->RegisterComponent();
        }
        // A hangar's footprint includes its empty interior. Render the same open shell as deployment.
        if (bHangar)
        {
            const FVector Size = Part.LocalTransform.GetScale3D();
            const auto Dimensions = BTB::Siege::FHangarSize::FromDesignGrid(FIntVector(Size.X, Size.Y, Size.Z));
            const FTransform Frame(Part.LocalTransform.GetRotation(), Part.LocalTransform.GetLocation());
            const auto Entrance = Part.HangarEntrance.Get(BTB::Siege::EHangarEntrance::Front);
            for (auto Tile : BTB::Siege::HangarShellTiles(Dimensions, Entrance))
            {
                Tile.SetScale3D(FVector(1.0, 1.96, 1.96));
                Batch->AddInstance(Tile * Frame);
            }
            continue;
        }
        UStaticMesh* Mesh = Batch->GetStaticMesh();
        Batch->AddInstance(Mesh && Mesh != Cube ? BTB::PartArt::FitMesh(*Mesh, Part.LocalTransform) : Part.LocalTransform);
    }
    auto* Fill = NewObject<UDirectionalLightComponent>(Model.Get());
    Fill->SetupAttachment(Root);
    Fill->SetWorldRotation(FRotator(-24, 135, 0));
    Fill->ForwardShadingPriority = 1;
    Fill->SetIntensity(3.5f);
    Fill->SetCastShadows(false);
    Fill->RegisterComponent();
    Pending.Reset();
    Viewport->SetLightIntensity(bMenuOrbit ? 3.5f : 5.f);
    Viewport->SetSkyIntensity(bMenuOrbit ? 0.85f : 1.5f);
}

void UBTBMenuDesignPreview::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
    Super::NativeTick(Geometry, DeltaSeconds);
    if (Pending && Viewport)
    {
        Assemble();
    }
    const FVector2D Size = Geometry.GetLocalSize();
    if (!Model.IsValid() || (!bMenuOrbit && Size.Equals(LastSize)) || Size.GetMin() < 1)
    {
        return;
    }
    LastSize = Size;
    const FBox& Bounds = ModelBounds;
    if (bMenuOrbit)
    {
        OrbitSeconds += FMath::Min(DeltaSeconds, 0.1f);
        // Look down over the whole Design from above (steeper than the old -23 degree beauty shot) while
        // yawing slowly with a gentle pitch breath. Re-fit every frame from the authored bounds so much
        // larger/taller Base designs stay inside the clean gap between the mode rail and picker column.
        const FRotator Orbit = BTB::UI::MenuPreviewOrbit(OrbitSeconds);
        const FBox2D SafeArea = BTB::UI::MenuPreviewSafeArea(Size);
        FBox FitBounds = Bounds;
        if (!FitBounds.IsValid || FitBounds.GetSize().GetMax() < 1.0)
        {
            FitBounds = FBox(FVector(-100.0), FVector(100.0));
        }
        const BTB::UI::FMenuPreviewCamera Camera =
            BTB::UI::FitMenuPreviewCamera(FitBounds, SafeArea, Size, Orbit);
        Viewport->SetViewRotation(Camera.Rotation);
        Viewport->SetViewLocation(Camera.Location);
        return;
    }
    const FRotator View(-27, 135, 0);
    double Distance = 100;
    // Fit all corners against the horizontal and vertical frustum planes.
    for (int32 I = 0; I < 8; ++I)
    {
        const FVector Point = View.UnrotateVector(Bounds.GetExtent() *
            FVector(I & 1 ? 1 : -1, I & 2 ? 1 : -1, I & 4 ? 1 : -1));
        Distance = FMath::Max(Distance, 0.87 * FMath::Max(FMath::Abs(Point.Y),
            FMath::Abs(Point.Z) * Size.X / Size.Y) - Point.X);
    }
    Viewport->SetViewRotation(View);
    Viewport->SetViewLocation(Bounds.GetCenter() - View.Vector() * Distance);
}
