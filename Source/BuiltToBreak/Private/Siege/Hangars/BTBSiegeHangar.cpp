// Authors hangar placement/preview and doors; deployed bricks belong to the ordinary Base module graph.
#include "Siege/Hangars/BTBSiegeHangar.h"
#include "Siege/BTBStructureActor.h"
#include "Design/StructuralMaterials.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Siege/HangarRules.h"
#include "UObject/ConstructorHelpers.h"

ABTBSiegeHangar::ABTBSiegeHangar()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> ShellFinder(
        TEXT("/Game/BTB/Maps/Materials/M_MeridianHangarShell.M_MeridianHangarShell"));
    ShellMaterial = ShellFinder.Get();

    // Keep legacy panel identities for serialized maps, but collision belongs to destructible bricks.
    const FName ShellNames[] = {TEXT("Floor"), TEXT("Ceiling"), TEXT("Left"), TEXT("Right"), TEXT("Back")};
    for (const FName Name : ShellNames)
    {
        UStaticMeshComponent* Panel = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Panel->SetupAttachment(RootComponent);
        Panel->SetStaticMesh(Cube.Object);
        Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Panel->SetVisibility(false);
        Shell.Add(Panel);
    }

    ShellBricks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ShellBricks"));
    ShellBricks->SetupAttachment(RootComponent);
    ShellBricks->SetMobility(EComponentMobility::Movable);
    ShellBricks->SetStaticMesh(Cube.Object);
    ShellBricks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ShellBricks->SetCanEverAffectNavigation(false);
    ShellBricks->SetCastShadow(true);
    if (ShellMaterial)
    {
        ShellBricks->SetMaterial(0, ShellMaterial);
    }

    ShellCollision = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ShellCollision"));
    ShellCollision->SetupAttachment(RootComponent);
    ShellCollision->SetMobility(EComponentMobility::Movable);
    ShellCollision->SetStaticMesh(Cube.Object);
    ShellCollision->SetVisibility(false);
    ShellCollision->SetCollisionProfileName(TEXT("BlockAll"));
    ShellCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ShellCollision->SetGenerateOverlapEvents(false);
    ShellCollision->SetCanEverAffectNavigation(false);

    const FName DoorNames[] = {TEXT("LeftDoor"), TEXT("RightDoor")};
    for (const FName Name : DoorNames)
    {
        UStaticMeshComponent* Leaf = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Leaf->SetupAttachment(RootComponent);
        Leaf->SetStaticMesh(Cube.Object);
        // Service maneuvers own their swept corridor. The leaves cannot trap a departing ship.
        Leaf->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Doors.Add(Leaf);
    }
}

void ABTBSiegeHangar::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    ApplyGeometry();
    ApplyRoofFinish();
}

void ABTBSiegeHangar::BeginPlay()
{
    Super::BeginPlay();
    // Serialized preview collision never participates in gameplay; deployment creates ordinary Base modules.
    for (UStaticMeshComponent* Panel : Shell)
    {
        Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    ShellCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ApplyRoofFinish();
}

void ABTBSiegeHangar::ApplyRoofFinish()
{
    // The source hangar is an opaque metal shell; the earlier transparent roof let the overview see
    // inside, but it also removed the ceiling the player expects when standing in a bay.
    if (ShellBricks && !ShellStructure.IsValid())
    {
        if (ShellMaterial)
        {
            ShellBricks->SetMaterial(0, ShellMaterial);
        }
        ShellBricks->SetCastShadow(true);
        ShellBricks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
}

BTB::Siege::FHangarPlacement ABTBSiegeHangar::GetPlacement() const
{
    BTB::Siege::FHangarPlacement Placement;
    Placement.Id = BayId;
    Placement.Size = BTB::Siege::FHangarSize::FromDesignGrid(SizeMetres).Even();
    Placement.Rotation = GetActorQuat();
    Placement.Entrance = bRoofEntrance ? BTB::Siege::EHangarEntrance::Roof : BTB::Siege::EHangarEntrance::Front;
    return Placement;
}

FVector ABTBSiegeHangar::GetApproachLocation(const FVector& DockLocation) const
{
    const FVector Dimensions(GetPlacement().Size.ToDesignGrid());
    const double OffsetCm = (bRoofEntrance ? Dimensions.Z : Dimensions.X) * 50.0 + 1600.0;
    return DockLocation + (bRoofEntrance ? GetActorUpVector() : GetActorForwardVector()) * OffsetCm;
}

void ABTBSiegeHangar::AdvanceDoor(float DeltaSeconds, bool bOpen)
{
    const float Next = FMath::FInterpConstantTo(DoorFraction, bOpen ? 1.0f : 0.0f, DeltaSeconds, 1.5f);
    if (Next != DoorFraction)
    {
        DoorFraction = Next;
        ApplyDoorPose();
    }
}

void ABTBSiegeHangar::ApplyGeometry()
{
    const auto Placement = GetPlacement();
    const FVector Size(Placement.Size.ToDesignGrid());

    // Retain old component transforms for map compatibility, with no indestructible collision skin.
    const auto SetCollisionPanel = [](UStaticMeshComponent& Panel, const FVector& CentreM, const FVector& SizeM)
    {
        Panel.SetRelativeLocation(CentreM * 100.0);
        Panel.SetRelativeScale3D(SizeM);
        Panel.SetVisibility(false);
        Panel.SetCollisionEnabled(ECollisionEnabled::NoCollision);
        // Weapon traces must reach the per-brick collision so destroyed bricks open a real hole.
        Panel.SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
    };
    SetCollisionPanel(*Shell[0], FVector(0, 0, -(Size.Z - 1) / 2), FVector(Size.X, Size.Y, 1));
    SetCollisionPanel(*Shell[2], FVector(0, -(Size.Y - 1) / 2, 0), FVector(Size.X, 1, Size.Z - 1));
    SetCollisionPanel(*Shell[3], FVector(0, (Size.Y - 1) / 2, 0), FVector(Size.X, 1, Size.Z - 1));
    SetCollisionPanel(*Shell[4], FVector(-(Size.X - 1) / 2, 0, 0), FVector(1, Size.Y - 2, Size.Z - 1));
    if (bRoofEntrance)
    {
        SetCollisionPanel(*Shell[1], FVector((Size.X - 1) / 2, 0, 0), FVector(1, Size.Y - 2, Size.Z - 1));
    }
    else
    {
        SetCollisionPanel(*Shell[1], FVector(0, 0, (Size.Z - 1) / 2), FVector(Size.X, Size.Y, 1));
    }

    if (ShellBricks && !ShellStructure.IsValid())
    {
        // Unity HangarShellBlueprint tiles: 2 x 2 x 1 m metal bricks. Unity axes (2,2,1) become
        // design axes (1,2,2): X is the 1 m thickness, Y and Z are the 2 m face dimensions. Shrinking
        // the face dimensions by 4 cm leaves the same visible brick seams as the source prefab.
        TArray<FTransform> Tiles = BTB::Siege::HangarShellTiles(Placement.Size, Placement.Entrance);
        ShellModuleCount = Tiles.Num();
        ShellBricks->ClearInstances();
        ShellCollision->ClearInstances();
        for (int32 Index = 0; Index < Tiles.Num(); ++Index)
        {
            FTransform Visual = Tiles[Index];
            Visual.SetScale3D(FVector(1.0, 1.96, 1.96));
            ShellBricks->AddInstance(Visual);
            FTransform Collision = Tiles[Index];
            Collision.SetScale3D(FVector(1.0, 2.0, 2.0));
            ShellCollision->AddInstance(Collision);
        }
    }

    ApplyDoorPose();
}

bool ABTBSiegeHangar::AppendShellModules(ABTBStructureActor& Base, BTB::Design::FDesignDocument& Design,
    const BTB::Design::FDesignCatalog& Catalog, FString& OutError)
{
    const auto* Brick = Catalog.FindByPredicate([](const auto& Entry)
    {
        return Entry.UnityPath.EndsWith(TEXT("/Blocks/2x2x1.prefab"));
    });
    UStaticMesh* Mesh = ShellBricks->GetStaticMesh();
    if (!Brick || !Mesh || ShellStructure.IsValid())
    {
        OutError = TEXT("Hangar shell requires its ordinary 2x2x1 module definition and one base owner.");
        return false;
    }
    FirstShellModule = Base.GetModuleCount();
    const auto Tiles = BTB::Siege::HangarShellTiles(GetPlacement().Size, GetPlacement().Entrance);
    ShellModuleCount = Tiles.Num();
    const auto Properties = BTB::Design::ResolveStructuralProperties(*Brick, TEXT("metal"),
        FVector(Brick->GridSizeCells), 1);
    for (int32 Index = 0; Index < Tiles.Num(); ++Index)
    {
        BTB::Design::FDesignPart Part;
        Part.Id = FString::Printf(TEXT("%s/shell/%d"), *BayId, Index);
        Part.TypeId = Brick->Id;
        Part.ResourcePath = Brick->UnityPath;
        Part.MaterialId = TEXT("metal");
        Part.LocalTransform = (Tiles[Index] * GetActorTransform()).GetRelativeTransform(Base.GetActorTransform());
        Part.LocalTransform.SetScale3D(FVector(Brick->GridSizeCells));
        Base.AddModule(Part.LocalTransform, Properties.Durability, false, *Mesh,
            ShellBricks->GetMaterial(0), Part.MaterialId);
        Design.Parts.Add(MoveTemp(Part));
    }
    ShellStructure = &Base;
    // Serialized preview components remain editable, but never duplicate the deployed Base modules.
    ShellBricks->ClearInstances();
    ShellBricks->SetVisibility(false);
    ShellCollision->ClearInstances();
    ShellCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    return true;
}

ABTBStructureActor* ABTBSiegeHangar::GetShellStructure() const
{
    return ShellStructure.Get();
}

int32 ABTBSiegeHangar::GetShellModuleIndex(int32 Brick) const
{
    return ShellStructure.IsValid() && Brick >= 0 && Brick < ShellModuleCount ? FirstShellModule + Brick : INDEX_NONE;
}

int32 ABTBSiegeHangar::GetAliveShellBrickCount() const
{
    int32 Count = 0;
    if (const auto* Base = ShellStructure.Get())
    {
        for (int32 Brick = 0; Brick < ShellModuleCount; ++Brick)
        {
            Count += Base->IsModuleAlive(FirstShellModule + Brick) ? 1 : 0;
        }
    }
    return Count;
}

bool ABTBSiegeHangar::GetShellBrickTransform(int32 Index, FTransform& OutTransform) const
{
    const int32 Module = GetShellModuleIndex(Index);
    if (Module == INDEX_NONE)
    {
        return false;
    }
    OutTransform = ShellStructure->GetModuleWorldTransform(Module);
    return true;
}

void ABTBSiegeHangar::ApplyDoorPose()
{
    const FVector Size(GetPlacement().Size.ToDesignGrid());
    const double LeafWidth = (Size.Y - 2.0) * 0.5;
    const double LeafOffset = LeafWidth * (0.5 + DoorFraction);
    for (int32 Index = 0; Index < Doors.Num(); ++Index)
    {
        const double Y = (Index == 0 ? -1.0 : 1.0) * LeafOffset;
        const FVector CentreM = bRoofEntrance ? FVector(0, Y, (Size.Z - 1) / 2) : FVector((Size.X - 1) / 2, Y, 0);
        const FVector SizeM = bRoofEntrance ? FVector(Size.X - 2, LeafWidth, 1) : FVector(1, LeafWidth, Size.Z - 2);
        Doors[Index]->SetRelativeLocation(CentreM * 100.0);
        Doors[Index]->SetRelativeScale3D(SizeM);
    }
}
