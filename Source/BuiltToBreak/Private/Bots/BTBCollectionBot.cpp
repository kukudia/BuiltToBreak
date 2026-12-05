// Collection drone movement and mission execution.
#include "Bots/BTBCollectionBot.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/BTBSalvageSession.h"
#include "UObject/ConstructorHelpers.h"

using namespace BTB::Bots;

ABTBCollectionBot::ABTBCollectionBot()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Drone"));
    SetRootComponent(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube.Succeeded())
    {
        Mesh->SetStaticMesh(Cube.Object);
    }
    Mesh->SetRelativeScale3D(FVector(0.24f));
}

void ABTBCollectionBot::Initialize(UBTBSalvageSession* InSalvage, AActor* InHome, const FVector& InHomeOffsetLocal,
    const FCollectionBotConfig& InConfig, const FString& InBotId)
{
    Salvage = InSalvage;
    Home = InHome;
    HomeOffsetLocal = InHomeOffsetLocal;
    BotId = InBotId;
    Mission = FCollectionMission(InConfig);
    if (InHome)
    {
        const FVector HomePosition = InHome->GetActorTransform().TransformPosition(HomeOffsetLocal);
        SetActorLocation(HomePosition);
        SetActorRotation(InHome->GetActorQuat());
    }
    bDocked = true;
}

void ABTBCollectionBot::NavigateTo(const FVector& TargetPosition, float DeltaSeconds)
{
    const FVector Position = GetActorLocation();
    const FVector Delta = TargetPosition - Position;
    const float Distance = static_cast<float>(Delta.Size());
    if (Distance < 1.0f)
    {
        Velocity = FVector::ZeroVector;
        return;
    }

    const FVector DesiredVelocity = Delta / Distance * ComputeDesiredSpeedCmPerSec(Distance);
    const FVector Acceleration = ComputeBotAcceleration(Velocity, DesiredVelocity, DeltaSeconds);
    Velocity = (Velocity + Acceleration * DeltaSeconds).GetClampedToMaxSize(20000.0f);
    SetActorLocation(Position + Velocity * DeltaSeconds);
    if (!Velocity.IsNearlyZero())
    {
        SetActorRotation(Velocity.Rotation());
    }
}

void ABTBCollectionBot::DockTo(const FVector& HomePosition, const FQuat& HomeRotation, float DeltaSeconds)
{
    Docking.Position = GetActorLocation();
    Docking.Rotation = GetActorQuat();
    Docking = StepDocking(Docking, HomePosition, HomeRotation, DeltaSeconds);
    SetActorLocation(Docking.Position);
    SetActorRotation(Docking.Rotation);
    Velocity = FVector::ZeroVector;
    bDocked = Docking.bDocked;
}

void ABTBCollectionBot::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    AActor* HomeActor = Home.Get();
    UBTBSalvageSession* Session = Salvage.Get();
    if (!HomeActor || !Session)
    {
        return;
    }

    const FTransform HomeTransform = HomeActor->GetActorTransform();
    const FVector HomePosition = HomeTransform.TransformPosition(HomeOffsetLocal);
    const FQuat HomeRotation = HomeTransform.GetRotation();
    const double Now = GetWorld()->GetTimeSeconds();

    FCollectionMissionInput Input;
    Input.TimeSeconds = Now;
    Input.bHomeValid = true;
    Input.bOwnerOperational = Session->IsOwnerOperational();
    Input.bPowerAvailable = Session->IsBotPowered(BotId);
    Input.bDocked = bDocked;
    Input.BotPosition = GetActorLocation();
    Input.HomePosition = HomePosition;
    Input.HomeOwnerId = Session->GetOwnerId();
    Session->BuildBotMissionViews(BotId, Input.Loot, Input.Holds);
    Input.TryClaim = [Session, this](const FString& DropId, const FString& HoldId)
    {
        return Session->TryClaimLoot(DropId, HoldId, BotId);
    };

    FCollectionMissionOutput Output;
    Mission.Tick(Input, Output);
    if (Output.bAbandoned)
    {
        Session->ReleaseBotClaims(BotId);
    }

    switch (Output.Command)
    {
    case EBotCommand::MoveToDrop:
        bDocked = false;
        NavigateTo(Output.TargetPosition, DeltaSeconds);
        break;
    case EBotCommand::Pickup:
        Session->CarryLoot(Output.DropId, this);
        break;
    case EBotCommand::ReturnHome:
        if (bDocked)
        {
            break;
        }
        if (FVector::DistSquared(GetActorLocation(), HomePosition) <=
            FMath::Square(ComputeDockingCaptureDistanceCm(static_cast<float>(Velocity.Size()), DeltaSeconds)))
        {
            DockTo(HomePosition, HomeRotation, DeltaSeconds);
        }
        else
        {
            NavigateTo(HomePosition, DeltaSeconds);
        }
        break;
    case EBotCommand::Deliver:
    {
        if (!bDocked)
        {
            DockTo(HomePosition, HomeRotation, DeltaSeconds);
            break;
        }
        if (Session->DeliverBotCargo(Output.DropId, Output.HoldId) > 0)
        {
            ++Deliveries;
            Mission.NotifyDelivered(Now);
        }
        break;
    }
    case EBotCommand::Idle:
    default:
        if (!bDocked)
        {
            DockTo(HomePosition, HomeRotation, DeltaSeconds);
        }
        break;
    }
}
