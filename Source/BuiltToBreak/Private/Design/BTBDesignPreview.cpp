// Validates a design and replaces the preview only after every new component is registered.
#include "Design/BTBDesignPreview.h"

#include "Build/PartArt.h"
#include "Components/StaticMeshComponent.h"
#include "Design/DesignStore.h"
#include "Engine/StaticMesh.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_EDITOR
#include "ScopedTransaction.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogBTBDesignPreview, Log, All);

ABTBDesignPreview::ABTBDesignPreview()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("DesignRoot"));
    DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    PartCatalogFile.FilePath = TEXT("Config/DesignParts.json");
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    GrayboxMesh = Cube.Object;
}

void ABTBDesignPreview::RebuildPreview()
{
    FString Error;
    if (!TryRebuildPreview(Error))
    {
        UE_LOG(LogBTBDesignPreview, Warning, TEXT("%s"), *Error);
    }
}

bool ABTBDesignPreview::TryRebuildPreview(FString& OutError)
{
    using namespace BTB::Design;
    if (!GetWorld() || !IsValid(GrayboxMesh) || DesignFile.FilePath.IsEmpty() || PartCatalogFile.FilePath.IsEmpty())
    {
        OutError = TEXT("Design preview requires a world, mesh, design file and part catalog");
        return false;
    }

    const FString ProjectDir = FPaths::ProjectDir();
    FDesignCatalog Catalog;
    FDesignDocument Design;
    if (!FDesignStore::LoadCatalog(FPaths::ConvertRelativePathToFull(ProjectDir, PartCatalogFile.FilePath), Catalog, OutError) ||
        !FDesignStore::Load(FPaths::ConvertRelativePathToFull(ProjectDir, DesignFile.FilePath), Catalog, Design, OutError))
    {
        return false;
    }

#if WITH_EDITOR
    const bool bEditLevel = GetWorld()->WorldType == EWorldType::Editor;
    FScopedTransaction Transaction(NSLOCTEXT("BTBDesign", "RebuildPreview", "Rebuild Design Preview"), bEditLevel);
    if (bEditLevel)
    {
        Modify();
    }
#endif

    TArray<TObjectPtr<UStaticMeshComponent>> Candidate;
    Candidate.Reserve(Design.Parts.Num());
    for (const FDesignPart& Part : Design.Parts)
    {
        const FName PartName = MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(), TEXT("DesignPart"));
        auto* Mesh = NewObject<UStaticMeshComponent>(this, PartName, RF_Transactional);
        Candidate.Add(Mesh);
        Mesh->SetupAttachment(GetRootComponent());
        UStaticMesh* Art = BTB::PartArt::LoadMesh(Part.ResourcePath);
        Mesh->SetStaticMesh(Art ? Art : GrayboxMesh.Get());
        Mesh->SetRelativeTransform(Art ? BTB::PartArt::FitMesh(*Art, Part.LocalTransform) : Part.LocalTransform);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->ComponentTags.Emplace(*Part.Id);
        Mesh->ComponentTags.Emplace(*Part.TypeId);
        if (Part.bTurret)
        {
            Mesh->ComponentTags.Emplace(TEXT("DesignTurret"));
        }
        Mesh->SetVisibility(false);
        Mesh->RegisterComponent();
        if (!Mesh->IsRegistered())
        {
            OutError = FString::Printf(TEXT("Could not register preview instance %s"), *Part.Id);
            for (UStaticMeshComponent* Staged : Candidate)
            {
                Staged->DestroyComponent();
            }
#if WITH_EDITOR
            if (bEditLevel)
            {
                Transaction.Cancel();
            }
#endif
            return false;
        }
    }

    // Each component is an instance component so the level can save it and expose its transform for editing.
    for (UStaticMeshComponent* Previous : Parts)
    {
        if (IsValid(Previous))
        {
            Previous->Modify();
            RemoveInstanceComponent(Previous);
            Previous->DestroyComponent();
        }
    }
    for (UStaticMeshComponent* Mesh : Candidate)
    {
        AddInstanceComponent(Mesh);
        Mesh->SetVisibility(true);
    }
    Parts = MoveTemp(Candidate);
#if WITH_EDITOR
    if (bEditLevel)
    {
        MarkPackageDirty();
    }
#endif
    OutError.Reset();
    return true;
}
