// Collection drone movement and mission execution.
#include "Bots/BTBCollectionBot.h"

#include "Bots/BTBBotFlightBody.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/BTBSalvageSession.h"
#include "UObject/ConstructorHelpers.h"

using namespace BTB::Bots;

ABTBCollectionBot::ABTBCollectionBot()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    Body = CreateDefaultSubobject<UBTBBotFlightBody>(TEXT("FlightBody"));
    SetRootComponent(Body);
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Drone"));
    Mesh->SetupAttachment(Body);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube.Succeeded())
    {
        Mesh->SetStaticMesh(Cube.Object);
    }
    Mesh->SetRelativeScale3D(FVector(0.24f));
    UBTBBotFlightBody::ConfigureVisual(*Mesh);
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
        Body->HoldAtDock(HomePosition, InHome->GetActorQuat());
    }
    bDocked = true;
}

void ABTBCollectionBot::RecoverAtDock()
{
    Mission.Reset();
    bOnFinalApproach = false;
    bDocked = true;
    if (const AActor* Carrier = Home.Get())
    {
        Body->HoldAtDock(Carrier->GetActorTransform().TransformPosition(HomeOffsetLocal), Carrier->GetActorQuat());
    }
}

void ABTBCollectionBot::ReturnToDock(const AActor& Carrier, const FTransform& Dock)
{
    if (bDocked)
    {
        return;
    }
    const FVector Approach = ComputeDockingApproachPosition(Dock, FVector::ZeroVector);
    bOnFinalApproach = bOnFinalApproach || FVector::DistSquared(GetActorLocation(), Approach) <=
        FMath::Square(FBotNavigationPolicy::DockingApproachToleranceCm);
    if (!bOnFinalApproach)
    {
        Body->FlyTo(Approach, UBTBBotFlightBody::GetPointVelocity(Carrier, Approach));
        return;
    }
    const FVector HomePosition = Dock.GetLocation();
    bDocked = Body->ApproachDock(HomePosition, Dock.GetRotation(),
        UBTBBotFlightBody::GetPointVelocity(Carrier, HomePosition));
    bOnFinalApproach = !bDocked;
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
    const FTransform Dock(HomeTransform.GetRotation(), HomePosition);
    if (bDocked)
    {
        Body->HoldAtDock(HomePosition, Dock.GetRotation());
    }
    if (!Session->IsCollectionActive())
    {
        return;
    }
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
        if (bDocked)
        {
            bDocked = false;
            Body->Launch(UBTBBotFlightBody::GetPointVelocity(*HomeActor, HomePosition));
        }
        bOnFinalApproach = false;
        Body->FlyTo(Output.TargetPosition, FVector::ZeroVector);
        break;
    case EBotCommand::Pickup:
        Session->CarryLoot(Output.DropId, this);
        break;
    case EBotCommand::ReturnHome:
        ReturnToDock(*HomeActor, Dock);
        break;
    case EBotCommand::Deliver:
    {
        if (!bDocked)
        {
            ReturnToDock(*HomeActor, Dock);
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
            ReturnToDock(*HomeActor, Dock);
        }
        break;
    }
}
