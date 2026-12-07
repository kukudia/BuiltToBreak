// Builds the modular brick shell, the two sliding leaves and the door opening from one hangar instance.
#include "Siege/Hangars/BTBSiegeHangar.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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

    // Legacy panel components stay on serialized map instances so old data still loads. They are
    // invisible collision proxies: the modular bricks are the visible shell, while these smooth boxes
    // keep ship clearance, launch guidance and turret occlusion identical to the pre-shell geometry.
    const FName ShellNames[] = {TEXT("Floor"), TEXT("Ceiling"), TEXT("Left"), TEXT("Right"), TEXT("Back")};
    for (const FName Name : ShellNames)
    {
        UStaticMeshComponent* Panel = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Panel->SetupAttachment(RootComponent);
        Panel->SetStaticMesh(Cube.Object);
        Panel->SetCollisionProfileName(TEXT("BlockAll"));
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
    ApplyRoofFinish();
}

void ABTBSiegeHangar::ApplyRoofFinish()
{
    // The source hangar is an opaque metal shell; the earlier transparent roof let the overview see
    // inside, but it also removed the ceiling the player expects when standing in a bay.
    if (ShellBricks)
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

    // Invisible smooth collision proxies. They keep the exact pre-brick shell volume so docking,
    // guidance and line-of-sight behave as before; the visible brick instances do not collide.
    const auto SetCollisionPanel = [](UStaticMeshComponent& Panel, const FVector& CentreM, const FVector& SizeM)
    {
        Panel.SetRelativeLocation(CentreM * 100.0);
        Panel.SetRelativeScale3D(SizeM);
        Panel.SetVisibility(false);
        Panel.SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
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

    if (ShellBricks)
    {
        ShellBricks->ClearInstances();
        // Unity HangarShellBlueprint tiles: 2 x 2 x 1 m metal bricks. Unity axes (2,2,1) become
        // design axes (1,2,2): X is the 1 m thickness, Y and Z are the 2 m face dimensions. Shrinking
        // the face dimensions by 4 cm leaves the same visible brick seams as the source prefab.
        for (FTransform Tile : BTB::Siege::HangarShellTiles(Placement.Size, Placement.Entrance))
        {
            Tile.SetScale3D(FVector(1.0, 1.96, 1.96));
            ShellBricks->AddInstance(Tile);
        }
    }

    ApplyDoorPose();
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
