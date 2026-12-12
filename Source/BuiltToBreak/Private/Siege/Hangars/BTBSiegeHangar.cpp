// Builds the modular brick shell, its per-brick damage/support state and the two sliding leaves.
#include "Siege/Hangars/BTBSiegeHangar.h"
#include "VFX/BTBDebrisSmoke.h"
#include "VFX/BTBDebrisDissolve.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Combat/DamageModel.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Siege/HangarRules.h"
#include "Sim/BTBHullBody.h"
#include "TimerManager.h"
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
    ShellCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    ShellCollision->SetGenerateOverlapEvents(false);
    ShellCollision->SetNotifyRigidBodyCollision(true);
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
    // Serialized maps may still contain the old smooth blocking panels and query-only brick batch.
    for (UStaticMeshComponent* Panel : Shell)
    {
        Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    ShellCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    ShellCollision->SetNotifyRigidBodyCollision(true);
    ShellCollision->OnComponentHit.AddUniqueDynamic(this, &ABTBSiegeHangar::HandleShellCollision);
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
    ClearShellDebris();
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

    if (ShellBricks)
    {
        // Unity HangarShellBlueprint tiles: 2 x 2 x 1 m metal bricks. Unity axes (2,2,1) become
        // design axes (1,2,2): X is the 1 m thickness, Y and Z are the 2 m face dimensions. Shrinking
        // the face dimensions by 4 cm leaves the same visible brick seams as the source prefab.
        TArray<FTransform> Tiles = BTB::Siege::HangarShellTiles(Placement.Size, Placement.Entrance);
        ResetShellState(Tiles);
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

void ABTBSiegeHangar::ResetShellState(const TArray<FTransform>& Tiles)
{
    ShellTilePoses = Tiles;
    ShellHealth.Init(600.0f, Tiles.Num());
    ShellAlive.Init(1, Tiles.Num());
    ShellAnchored.Init(0, Tiles.Num());
    ShellNeighbors.SetNum(Tiles.Num());
    for (auto& Neighbors : ShellNeighbors)
    {
        Neighbors.Reset();
    }
    DetachedShellGroups = 0;

    const FVector HalfCm(50.0, 100.0, 100.0);
    const double FloorZ = -GetPlacement().Size.HeightM * 50.0;
    TArray<FBox> Bounds;
    Bounds.Reserve(Tiles.Num());
    for (const FTransform& Tile : Tiles)
    {
        const FBox Box = FBox(-HalfCm, HalfCm).TransformBy(Tile);
        Bounds.Add(Box);
        if (Box.Min.Z <= FloorZ + 5.0)
        {
            ShellAnchored[Bounds.Num() - 1] = 1;
        }
    }
    // Face adjacency from the full-size brick bounds. This runs once per hangar; damage only does
    // a breadth-first walk over the existing graph.
    for (int32 A = 0; A < Bounds.Num(); ++A)
    {
        for (int32 B = A + 1; B < Bounds.Num(); ++B)
        {
            const FBox& First = Bounds[A];
            const FBox& Second = Bounds[B];
            const FVector Overlap(
                FMath::Min(First.Max.X, Second.Max.X) - FMath::Max(First.Min.X, Second.Min.X),
                FMath::Min(First.Max.Y, Second.Max.Y) - FMath::Max(First.Min.Y, Second.Min.Y),
                FMath::Min(First.Max.Z, Second.Max.Z) - FMath::Max(First.Min.Z, Second.Min.Z));
            const double GapX = FMath::Max(First.Min.X, Second.Min.X) - FMath::Min(First.Max.X, Second.Max.X);
            const double GapY = FMath::Max(First.Min.Y, Second.Min.Y) - FMath::Min(First.Max.Y, Second.Max.Y);
            const double GapZ = FMath::Max(First.Min.Z, Second.Min.Z) - FMath::Min(First.Max.Z, Second.Max.Z);
            const bool bFacesX = GapX <= 2.0 && Overlap.Y > 50.0 && Overlap.Z > 50.0;
            const bool bFacesY = GapY <= 2.0 && Overlap.X > 50.0 && Overlap.Z > 50.0;
            const bool bFacesZ = GapZ <= 2.0 && Overlap.X > 50.0 && Overlap.Y > 50.0;
            if (bFacesX || bFacesY || bFacesZ)
            {
                ShellNeighbors[A].Add(B);
                ShellNeighbors[B].Add(A);
            }
        }
    }
}

void ABTBSiegeHangar::UpdateShellInstance(int32 Index)
{
    if (!ShellTilePoses.IsValidIndex(Index) || !ShellBricks || !ShellCollision)
    {
        return;
    }
    const bool bPresent = ShellAlive.IsValidIndex(Index) && ShellAlive[Index] != 0;
    FTransform Visual = ShellTilePoses[Index];
    Visual.SetScale3D(bPresent ? FVector(1.0, 1.96, 1.96) : FVector::ZeroVector);
    ShellBricks->UpdateInstanceTransform(Index, Visual, false, true, true);
    FTransform Collision = ShellTilePoses[Index];
    Collision.SetScale3D(bPresent ? FVector(1.0, 2.0, 2.0) : FVector::ZeroVector);
    ShellCollision->UpdateInstanceTransform(Index, Collision, false, true, true);
}

void ABTBSiegeHangar::HandleShellCollision(UPrimitiveComponent* HitComponent, AActor* OtherActor,
    UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit)
{
    if (!OtherComponent || !OtherComponent->IsSimulatingPhysics() || NormalImpulse.ContainsNaN())
    {
        return;
    }
    const float Mass = OtherComponent->GetMass();
    if (Mass <= 0.0f)
    {
        return;
    }
    // A fixed wall receives the moving body's impulse. Reconstruct the normal speed from J/m;
    // post-solver velocity may already be zero, so reading it would miss meteor impacts.
    const float Speed = static_cast<float>(NormalImpulse.Size()) / Mass;
    const float Damage = BTB::Combat::FImpactMath::DamageEnergyJoules(Mass, Speed, SafeCollisionSpeed) *
        CollisionDamagePerJoule;
    if (Damage <= 0.0f || !FMath::IsFinite(Damage))
    {
        return;
    }
    const FVector LocalPoint = GetActorTransform().InverseTransformPosition(Hit.ImpactPoint);
    const FBox BrickBox(FVector(-50, -100, -100), FVector(50, 100, 100));
    double Closest = FMath::Square(20.0);
    int32 Brick = INDEX_NONE;
    for (int32 Index = 0; Index < ShellTilePoses.Num(); ++Index)
    {
        if (ShellAlive[Index])
        {
            const double Distance = BrickBox.ComputeSquaredDistanceToPoint(
                ShellTilePoses[Index].InverseTransformPosition(LocalPoint));
            if (Distance <= Closest)
            {
                Closest = Distance;
                Brick = Index;
            }
        }
    }
    if (Brick != INDEX_NONE)
    {
        // Do not rebuild ISM/Chaos bodies while the physics hit array is being dispatched.
        GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, Brick, Damage]()
        {
            DamageShellBrick(Brick, Damage);
        }));
    }
}

bool ABTBSiegeHangar::ApplyShellHit(const FHitResult& Hit, float Damage)
{
    if (Hit.GetComponent() != ShellCollision || !ShellTilePoses.IsValidIndex(Hit.Item))
    {
        return false;
    }
    DamageShellBrick(Hit.Item, Damage);
    return true;
}

bool ABTBSiegeHangar::DamageShellBrick(int32 Index, float Damage)
{
    if (!ShellTilePoses.IsValidIndex(Index) || !ShellAlive.IsValidIndex(Index) ||
        ShellAlive[Index] == 0 || !FMath::IsFinite(Damage) || Damage <= 0.0f)
    {
        return false;
    }
    ShellHealth[Index] = FMath::Max(0.0f, ShellHealth[Index] - Damage);
    if (ShellHealth[Index] > 0.0f)
    {
        return false;
    }
    ShellAlive[Index] = 0;
    UpdateShellInstance(Index);
    CheckShellSupport();
    return true;
}

void ABTBSiegeHangar::ApplyShellBlast(const FVector& Origin, double Radius, double Damage)
{
    if (Origin.ContainsNaN() || !FMath::IsFinite(Radius) || Radius <= 0.0 ||
        !FMath::IsFinite(Damage) || Damage <= 0.0)
    {
        return;
    }
    const FVector LocalOrigin = GetActorTransform().InverseTransformPosition(Origin);
    const double RadiusSquared = FMath::Square(Radius);
    const FBox BrickBox(FVector(-50, -100, -100), FVector(50, 100, 100));
    // Batch all health/edge changes before support traversal, so a single blast cannot process
    // already detached geometry twice. Joint fracture is independent of lethal health damage.
    for (int32 A = 0; A < ShellTilePoses.Num(); ++A)
    {
        if (!ShellAlive[A])
        {
            continue;
        }
        const FBox Bounds = BrickBox.TransformBy(ShellTilePoses[A]);
        for (int32 Entry = ShellNeighbors[A].Num() - 1; Entry >= 0; --Entry)
        {
            const int32 B = ShellNeighbors[A][Entry];
            if (B <= A || !ShellAlive[B])
            {
                continue;
            }
            const FBox Other = BrickBox.TransformBy(ShellTilePoses[B]);
            const FVector Joint = (Bounds.Min.ComponentMax(Other.Min) + Bounds.Max.ComponentMin(Other.Max)) * 0.5;
            if (FVector::DistSquared(LocalOrigin, Joint) <= RadiusSquared)
            {
                ShellNeighbors[A].RemoveAtSwap(Entry);
                ShellNeighbors[B].Remove(A);
            }
        }
        const double Distance = FMath::Sqrt(Bounds.ComputeSquaredDistanceToPoint(LocalOrigin));
        if (Distance < Radius)
        {
            ShellHealth[A] = FMath::Max(0.0f, ShellHealth[A] - static_cast<float>(Damage * (1.0 - Distance / Radius)));
            if (ShellHealth[A] <= 0.0f)
            {
                ShellAlive[A] = 0;
                UpdateShellInstance(A);
            }
        }
    }
    CheckShellSupport();
}

void ABTBSiegeHangar::CheckShellSupport()
{
    if (ShellAlive.IsEmpty())
    {
        return;
    }
    TBitArray<> Visited(false, ShellAlive.Num());
    TArray<int32> Stack;
    for (int32 Index = 0; Index < ShellAlive.Num(); ++Index)
    {
        if (ShellAlive[Index] != 0 && ShellAnchored[Index] != 0)
        {
            Visited[Index] = true;
            Stack.Add(Index);
        }
    }
    while (!Stack.IsEmpty())
    {
        const int32 Index = Stack.Pop(EAllowShrinking::No);
        for (const int32 Neighbor : ShellNeighbors[Index])
        {
            if (ShellAlive[Neighbor] != 0 && !Visited[Neighbor])
            {
                Visited[Neighbor] = true;
                Stack.Add(Neighbor);
            }
        }
    }

    TArray<int32> Detached;
    for (int32 Index = 0; Index < ShellAlive.Num(); ++Index)
    {
        if (ShellAlive[Index] != 0 && !Visited[Index])
        {
            Detached.Add(Index);
        }
    }
    if (Detached.IsEmpty())
    {
        return;
    }
    ++DetachedShellGroups;
    SpawnShellDebris(Detached);
    for (const int32 Index : Detached)
    {
        ShellAlive[Index] = 0;
        ShellHealth[Index] = 0.0f;
        UpdateShellInstance(Index);
    }
}

bool ABTBSiegeHangar::SpawnShellDebris(TConstArrayView<int32> Indices)
{
    if (!GetWorld() || Indices.IsEmpty())
    {
        return false;
    }
    BTB::Assembly::FShipBody Source;
    Source.Parts.Reserve(ShellTilePoses.Num());
    for (int32 Index = 0; Index < ShellTilePoses.Num(); ++Index)
    {
        BTB::Assembly::FPartPhysics Part;
        Part.PartIndex = Index;
        Part.MassKg = 8.0f;
        Part.MaxDurability = 600.0f;
        Part.Box.SizeCm = FVector(100.0, 200.0, 200.0);
        Part.Box.CenterCm = ShellTilePoses[Index].GetLocation();
        Part.Box.Rotation = ShellTilePoses[Index].GetRotation();
        Source.Parts.Add(Part);
    }
    BTB::Assembly::FShipBody Body;
    FString Error;
    if (!BTB::Assembly::FShipBody::Subset(Source, Indices, Body, Error))
    {
        UE_LOG(LogTemp, Warning, TEXT("BTB hangar shell fragment: %s"), *Error);
        return false;
    }
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.OverrideLevel = GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* Fragment = GetWorld()->SpawnActor<AActor>(Params);
    if (!Fragment)
    {
        return false;
    }
    auto* Hull = NewObject<UBTBHullBody>(Fragment, TEXT("ShellFragment"));
    Fragment->AddInstanceComponent(Hull);
    Fragment->SetRootComponent(Hull);
    Fragment->SetActorTransform(GetActorTransform());
    if (!Hull->Initialize(Body, Error))
    {
        Fragment->Destroy();
        UE_LOG(LogTemp, Warning, TEXT("BTB hangar shell fragment: %s"), *Error);
        return false;
    }
    Hull->RegisterComponent();
    if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
    {
        for (const int32 Index : Indices)
        {
            auto* Visual = NewObject<UStaticMeshComponent>(Fragment);
            Fragment->AddInstanceComponent(Visual);
            Visual->SetupAttachment(Hull);
            Visual->SetRelativeTransform(ShellTilePoses[Index]);
            Visual->SetStaticMesh(Cube);
            if (ShellMaterial)
            {
                Visual->SetMaterial(0, ShellMaterial);
            }
            Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Visual->RegisterComponent();
        }
    }
    Hull->SetSimulatePhysics(true);
    GetWorld()->GetSubsystem<UBTBDebrisSmoke>()->Attach(*Hull);
    UBTBDebrisDissolve::Schedule(*Fragment, 20.0f);
    ShellDebris.RemoveAll([](const auto& Entry) { return !Entry.IsValid(); });
    ShellDebris.Add(Fragment);
    return true;
}

void ABTBSiegeHangar::ClearShellDebris(bool bImmediate)
{
    for (const TWeakObjectPtr<AActor>& Entry : ShellDebris)
    {
        if (AActor* LiveDebris = Entry.Get())
        {
            if (bImmediate || !HasActorBegunPlay())
            {
                LiveDebris->Destroy();
            }
            else
            {
                UBTBDebrisDissolve::Retire(*LiveDebris);
            }
        }
    }
    ShellDebris.Reset();
}

int64 ABTBSiegeHangar::GetShellRepairQuote(float CoinsPerHealth, int64 ReplacementCoins) const
{
    double LostHealth = 0.0;
    int32 Missing = 0;
    for (int32 Index = 0; Index < ShellHealth.Num(); ++Index)
    {
        if (ShellAlive[Index] == 0)
        {
            ++Missing;
            LostHealth += 600.0;
        }
        else
        {
            LostHealth += FMath::Max(0.0f, 600.0f - ShellHealth[Index]);
        }
    }
    return FMath::CeilToInt64(LostHealth * CoinsPerHealth + static_cast<double>(Missing) *
        FMath::Max<int64>(0, ReplacementCoins));
}

void ABTBSiegeHangar::RepairShell()
{
    ClearShellDebris();
    // Repair restores both durability and the joints severed by explosions.
    const TArray<FTransform> Tiles = ShellTilePoses;
    ResetShellState(Tiles);
    for (int32 Index = 0; Index < ShellHealth.Num(); ++Index)
    {
        ShellHealth[Index] = 600.0f;
        ShellAlive[Index] = 1;
        UpdateShellInstance(Index);
    }
    DetachedShellGroups = 0;
}

int32 ABTBSiegeHangar::GetAliveShellBrickCount() const
{
    int32 Count = 0;
    for (const uint8 bAlive : ShellAlive)
    {
        Count += bAlive != 0 ? 1 : 0;
    }
    return Count;
}

bool ABTBSiegeHangar::GetShellBrickTransform(int32 Index, FTransform& OutTransform) const
{
    if (!ShellTilePoses.IsValidIndex(Index) || !ShellCollision)
    {
        return false;
    }
    // The collision batch is the authoritative world pose used by weapon traces.
    return ShellCollision->GetInstanceTransform(Index, OutTransform, true);
}

bool ABTBSiegeHangar::IsShellBrickAnchored(int32 Index) const
{
    return ShellAnchored.IsValidIndex(Index) && ShellAnchored[Index] != 0;
}

void ABTBSiegeHangar::EndPlay(EEndPlayReason::Type EndPlayReason)
{
    ClearShellDebris(true);
    Super::EndPlay(EndPlayReason);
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
