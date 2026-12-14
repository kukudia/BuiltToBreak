// Assemble catalog art in an isolated preview scene, without flight or physics components.
#include "UI/BTBMenuDesignPreview.h"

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
}

bool UBTBMenuDesignPreview::LoadDesign(const FString& Path)
{
    using namespace BTB::Design;
    FDesignCatalog Catalog;
    FDesignDocument Design;
    FString Error;
    if (!LoadPartCatalog(Catalog, Error) ||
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
    for (const auto& Part : Pending->Parts)
    {
        auto*& Batch = Batches.FindOrAdd(Part.TypeId + TEXT(":") + Part.MaterialId);
        if (!Batch)
        {
            const auto* Definition = Catalog.FindByPredicate([&Part](const auto& D) { return D.Id == Part.TypeId; });
            auto* Mesh = Definition ? BTB::PartArt::LoadMesh(*Definition) : nullptr;
            Batch = NewObject<UInstancedStaticMeshComponent>(Model.Get());
            Batch->SetupAttachment(Root);
            Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Batch->SetStaticMesh(Mesh ? Mesh : Cube);
            if (auto* Surface = BTB::PartArt::LoadStructuralSurface(Part.MaterialId))
            {
                Batch->SetMaterial(0, Surface);
            }
            Batch->RegisterComponent();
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
    Viewport->SetLightIntensity(5.f);
    Viewport->SetSkyIntensity(1.5f);
}

void UBTBMenuDesignPreview::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
    Super::NativeTick(Geometry, DeltaSeconds);
    if (Pending && Viewport)
    {
        Assemble();
    }
    const FVector2D Size = Geometry.GetLocalSize();
    if (!Model.IsValid() || Size.Equals(LastSize) || Size.GetMin() < 1)
    {
        return;
    }
    LastSize = Size;
    const FBox Bounds = Model->GetComponentsBoundingBox(true);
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
