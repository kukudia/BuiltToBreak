// Builds the five shell surfaces and two sliding leaves from one authored hangar instance.
#include "Siege/Hangars/BTBSiegeHangar.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ABTBSiegeHangar::ABTBSiegeHangar()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Roof(
        TEXT("/Game/BTB/Maps/Materials/M_MeridianHangarRoof.M_MeridianHangarRoof"));
    RoofMaterial = Roof.Get();
    const FName ShellNames[] = {TEXT("Floor"), TEXT("Ceiling"), TEXT("Left"), TEXT("Right"), TEXT("Back")};
    for (const FName Name : ShellNames)
    {
        UStaticMeshComponent* Panel = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Panel->SetupAttachment(RootComponent);
        Panel->SetStaticMesh(Cube.Object);
        Panel->SetCollisionProfileName(TEXT("BlockAll"));
        Shell.Add(Panel);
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
    // The front-entry ceiling is a structural panel. Roof-entry bays have a front wall in this slot.
    if (!bRoofEntrance && RoofMaterial)
    {
        Shell[1]->SetMaterial(0, RoofMaterial);
        Shell[1]->SetCastShadow(false);
    }
    else if (Shell[1]->GetMaterial(0) == RoofMaterial)
    {
        // Switching an authored bay to a roof entrance must restore its opaque front wall.
        Shell[1]->SetMaterial(0, Shell[0]->GetMaterial(0));
        Shell[1]->SetCastShadow(true);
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
    const FVector Size(GetPlacement().Size.ToDesignGrid());
    const auto SetPanel = [](UStaticMeshComponent& Panel, const FVector& CentreM, const FVector& SizeM, bool bVisible)
    {
        Panel.SetRelativeLocation(CentreM * 100.0);
        Panel.SetRelativeScale3D(SizeM);
        Panel.SetVisibility(bVisible);
        Panel.SetCollisionEnabled(bVisible ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    };

    SetPanel(*Shell[0], FVector(0, 0, -(Size.Z - 1) / 2), FVector(Size.X, Size.Y, 1), true);
    SetPanel(*Shell[2], FVector(0, -(Size.Y - 1) / 2, 0), FVector(Size.X, 1, Size.Z - 1), true);
    SetPanel(*Shell[3], FVector(0, (Size.Y - 1) / 2, 0), FVector(Size.X, 1, Size.Z - 1), true);
    SetPanel(*Shell[4], FVector(-(Size.X - 1) / 2, 0, 0), FVector(1, Size.Y - 2, Size.Z - 1), true);

    // A roof entrance has a front wall where a front entrance has its two leaves.
    if (bRoofEntrance)
    {
        SetPanel(*Shell[1], FVector((Size.X - 1) / 2, 0, 0), FVector(1, Size.Y - 2, Size.Z - 1), true);
    }
    else
    {
        SetPanel(*Shell[1], FVector(0, 0, (Size.Z - 1) / 2), FVector(Size.X, Size.Y, 1), true);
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
