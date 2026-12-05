// Vehicle repair: scan the retained hull, request bay power, then repair and return to the moving bay.
#include "Bots/BTBRepairBot.h"

#include "Bots/BotNavigation.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "UObject/ConstructorHelpers.h"

using namespace BTB::Bots;

ABTBRepairBot::ABTBRepairBot()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Drone"));
    SetRootComponent(Body);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetCastShadow(false);
    Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RepairBeam"));
    Beam->SetupAttachment(Body);
    Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Beam->SetCastShadow(false);
    Beam->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Body->SetStaticMesh(Sphere.Object);
    Body->SetRelativeScale3D(FVector(0.42, 0.32, 0.19));
    Beam->SetStaticMesh(Cube.Object);
}

void ABTBRepairBot::Initialize(ABTBVehicle& InCarrier, int32 InBayIndex)
{
    Carrier = &InCarrier;
    BayIndex = InBayIndex;
    // Stagger the first scan when multiple bays belong to the same hull.
    NextScan = GetWorld()->GetTimeSeconds() + ScanIntervalSeconds * (BayIndex % 8) / 8.0;
    const FTransform Bay = InCarrier.GetPartWorldTransform(BayIndex);
    SetActorLocationAndRotation(Bay.TransformPositionNoScale(FVector(0, 0, 10)), Bay.GetRotation());
}

bool ABTBRepairBot::IsTargetValid(const ABTBVehicle& Vehicle, int32 PartIndex, const FVector& Home) const
{
    const auto& Damage = Vehicle.GetDamageModel();
    return Vehicle.IsPartAlive(PartIndex) && Damage.IsEnabled(PartIndex) && !Damage.IsDestroyed(PartIndex) &&
        Damage.GetDurability(PartIndex) < Damage.GetMaxDurability(PartIndex) &&
        FVector::DistSquared(Vehicle.GetPartWorldTransform(PartIndex).GetLocation(), Home) <= FMath::Square(SearchRadiusCm);
}

int32 ABTBRepairBot::FindTarget(const ABTBVehicle& Vehicle, const FVector& Home) const
{
    int32 Nearest = INDEX_NONE;
    double BestDistance = TNumericLimits<double>::Max();
    for (int32 Part = 0; Part < Vehicle.GetDesign().Parts.Num(); ++Part)
    {
        if (!IsTargetValid(Vehicle, Part, Home))
        {
            continue;
        }
        const double Distance = FVector::DistSquared(GetActorLocation(), Vehicle.GetPartWorldTransform(Part).GetLocation());
        if (Distance < BestDistance)
        {
            Nearest = Part;
            BestDistance = Distance;
        }
    }
    return Nearest;
}

bool ABTBRepairBot::UpdatePowerRequest(ABTBVehicle& Vehicle, bool bRequested) const
{
    auto* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    if (!Sim)
    {
        return false;
    }
    // Fracture can replace the unit and reorder nodes. Bind to the retained design part on every request.
    const auto& Nodes = Vehicle.GetPowerNodes();
    const int32 NodeIndex = Nodes.IndexOfByPredicate([this](const BTB::Power::FPowerNode& Node)
    {
        return Node.PartIndex == BayIndex && Node.Role == BTB::Power::EPowerRole::Load;
    });
    const auto Unit = Vehicle.GetUnit();
    if (NodeIndex == INDEX_NONE || !Sim->SetLoadRequested(Unit, NodeIndex, bRequested))
    {
        return false;
    }
    const auto States = Sim->GetPowerStates(Unit);
    return Nodes[NodeIndex].bEnabled && States.IsValidIndex(NodeIndex) && States[NodeIndex].bWorking;
}

void ABTBRepairBot::Navigate(const FVector& Target, const FVector& ReferenceVelocity, float DeltaSeconds)
{
    const FVector Delta = Target - GetActorLocation();
    const FVector Desired = Delta.GetSafeNormal() * ComputeDesiredSpeedCmPerSec(Delta.Size());
    const FVector RelativeVelocity = Velocity - ReferenceVelocity;
    Velocity = ReferenceVelocity + RelativeVelocity + ComputeBotAcceleration(RelativeVelocity, Desired, DeltaSeconds) * DeltaSeconds;
    SetActorLocation(GetActorLocation() + Velocity * DeltaSeconds);
    if (!Velocity.IsNearlyZero())
    {
        SetActorRotation(Velocity.Rotation());
    }
}

void ABTBRepairBot::DrawRepairBeam(const FVector& Target)
{
    const FVector Origin = GetActorLocation();
    const FVector Delta = Target - Origin;
    Beam->SetWorldLocationAndRotation((Origin + Target) * 0.5, Delta.Rotation());
    Beam->SetWorldScale3D(FVector(FMath::Max(1.0, Delta.Size()) / 100.0, 0.02, 0.02));
    Beam->SetVisibility(true);
}

void ABTBRepairBot::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    ABTBVehicle* Vehicle = Carrier.Get();
    if (!Vehicle || !Vehicle->IsPartAlive(BayIndex) || Vehicle->GetDamageModel().IsDestroyed(BayIndex) ||
        Vehicle->IsCockpitDestroyed())
    {
        Destroy();
        return;
    }

    const FTransform Bay = Vehicle->GetPartWorldTransform(BayIndex);
    const FVector Home = Bay.TransformPositionNoScale(FVector(0, 0, 10));
    const FVector Approach = Bay.TransformPositionNoScale(FVector(0, 0, 110));
    const auto PointVelocity = [Vehicle](const FVector& Point)
    {
        return Vehicle->GetHull()->GetPhysicsLinearVelocityAtPoint(Point);
    };
    const double Now = GetWorld()->GetTimeSeconds();
    Beam->SetVisibility(false);
    if (!IsTargetValid(*Vehicle, TargetIndex, Home))
    {
        TargetIndex = INDEX_NONE;
        if (Now >= NextScan && !bOnFinalApproach)
        {
            NextScan = Now + ScanIntervalSeconds;
            TargetIndex = FindTarget(*Vehicle, Home);
        }
    }

    const bool bPowered = UpdatePowerRequest(*Vehicle, TargetIndex != INDEX_NONE || !bDocked);
    if (bDocked)
    {
        SetActorLocationAndRotation(Home, Bay.GetRotation());
        Velocity = PointVelocity(Home);
        if (!bPowered || TargetIndex == INDEX_NONE)
        {
            return;
        }
        bDocked = false;
        NextRepair = Now + RepairIntervalSeconds;
    }
    // Like the source, a bot already airborne can finish the sortie as the bay loses power.
    if (TargetIndex != INDEX_NONE)
    {
        const FVector Target = Vehicle->GetPartWorldTransform(TargetIndex).GetLocation();
        const FVector Standoff = Target + Bay.GetUnitAxis(EAxis::Z) * 100.f;
        Navigate(Standoff, PointVelocity(Standoff), DeltaSeconds);
        if (FVector::DistSquared(GetActorLocation(), Target) < FMath::Square(1000.f))
        {
            DrawRepairBeam(Target);
            if (Now >= NextRepair)
            {
                Vehicle->GetDamageModel().RepairPart(TargetIndex, RepairAmount);
                NextRepair = Now + RepairIntervalSeconds;
            }
        }
        return;
    }

    if (!bOnFinalApproach)
    {
        const float RelativeSpeed = (Velocity - PointVelocity(Approach)).Size();
        bOnFinalApproach = FVector::DistSquared(GetActorLocation(), Approach) <=
            FMath::Square(FMath::Max(FBotNavigationPolicy::DockingApproachToleranceCm,
                ComputeDockingCaptureDistanceCm(RelativeSpeed, DeltaSeconds)));
        if (!bOnFinalApproach)
        {
            Navigate(Approach, PointVelocity(Approach), DeltaSeconds);
            return;
        }
    }
    const FDockingStep Docking = StepDocking({GetActorLocation(), GetActorQuat(), false}, Home, Bay.GetRotation(), DeltaSeconds);
    SetActorLocationAndRotation(Docking.Position, Docking.Rotation);
    if (Docking.bDocked)
    {
        bDocked = true;
        bOnFinalApproach = false;
        NextScan = Now + FBotNavigationPolicy::DockingCooldownSeconds;
        UpdatePowerRequest(*Vehicle, false);
    }
}

void ABTBRepairBot::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (ABTBVehicle* Vehicle = Carrier.Get())
    {
        UpdatePowerRequest(*Vehicle, false);
    }
    Super::EndPlay(EndPlayReason);
}
