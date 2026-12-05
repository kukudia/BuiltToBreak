// Shared sortie: scan the host's live modules, request bay power, repair, then dock.
#include "Bots/BTBRepairBot.h"

#include "Bots/BotNavigation.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Siege/BTBStructureActor.h"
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
    InitializeBay(InBayIndex);
}

void ABTBRepairBot::Initialize(ABTBStructureActor& InStructure, int32 InBayIndex)
{
    Structure = &InStructure;
    InitializeBay(InBayIndex);
}

void ABTBRepairBot::InitializeBay(int32 InBayIndex)
{
    BayIndex = InBayIndex;
    ResetToBay();
    // Stagger the first scan when multiple bays belong to the same host.
    NextScan = GetWorld()->GetTimeSeconds() + ScanIntervalSeconds * (BayIndex % 8) / 8.0;
}

void ABTBRepairBot::ResetToBay()
{
    TargetIndex = INDEX_NONE;
    bDocked = true;
    bOnFinalApproach = false;
    Velocity = FVector::ZeroVector;
    Beam->SetVisibility(false);
    UpdatePowerRequest(false);
    const FTransform Bay = GetModulePose(BayIndex);
    SetActorLocationAndRotation(Bay.TransformPositionNoScale(FVector(0, 0, 10)), Bay.GetRotation());
}

FTransform ABTBRepairBot::GetModulePose(int32 Index) const
{
    if (const auto* Vehicle = Carrier.Get())
    {
        return Vehicle->GetPartWorldTransform(Index);
    }
    return Structure->GetModuleWorldTransform(Index);
}

bool ABTBRepairBot::IsTargetValid(int32 PartIndex, const FVector& Home) const
{
    bool bDamaged = false;
    if (const auto* Vehicle = Carrier.Get())
    {
        const auto& Damage = Vehicle->GetDamageModel();
        bDamaged = Vehicle->IsPartAlive(PartIndex) && Damage.IsEnabled(PartIndex) &&
            !Damage.IsDestroyed(PartIndex) && Damage.GetDurability(PartIndex) < Damage.GetMaxDurability(PartIndex);
    }
    else
    {
        bDamaged = Structure->IsModuleRepairable(PartIndex);
    }
    return bDamaged &&
        FVector::DistSquared(GetModulePose(PartIndex).GetLocation(), Home) <= FMath::Square(SearchRadiusCm);
}

int32 ABTBRepairBot::FindTarget(const FVector& Home) const
{
    int32 Nearest = INDEX_NONE;
    double BestDistance = TNumericLimits<double>::Max();
    const auto* Vehicle = Carrier.Get();
    const int32 Count = Vehicle ? Vehicle->GetDesign().Parts.Num() : Structure->GetModuleCount();
    for (int32 Part = 0; Part < Count; ++Part)
    {
        if (!IsTargetValid(Part, Home))
        {
            continue;
        }
        const double Distance = FVector::DistSquared(GetActorLocation(), GetModulePose(Part).GetLocation());
        if (Distance < BestDistance)
        {
            Nearest = Part;
            BestDistance = Distance;
        }
    }
    return Nearest;
}

bool ABTBRepairBot::UpdatePowerRequest(bool bRequested) const
{
    if (auto* Base = Structure.Get())
    {
        return Base->RequestRepairPower(BayIndex, bRequested);
    }
    const auto* Vehicle = Carrier.Get();
    return Vehicle && UpdateVehiclePowerRequest(*Vehicle, bRequested);
}

bool ABTBRepairBot::UpdateVehiclePowerRequest(const ABTBVehicle& Vehicle, bool bRequested) const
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
    ABTBStructureActor* Base = Structure.Get();
    const bool bBayAlive = Vehicle
        ? Vehicle->IsPartAlive(BayIndex) && !Vehicle->GetDamageModel().IsDestroyed(BayIndex) &&
            !Vehicle->IsCockpitDestroyed()
        : Base && Base->IsModuleAlive(BayIndex);
    if (!bBayAlive)
    {
        Destroy();
        return;
    }

    const FTransform Bay = GetModulePose(BayIndex);
    const FVector Home = Bay.TransformPositionNoScale(FVector(0, 0, 10));
    const FVector Approach = Bay.TransformPositionNoScale(FVector(0, 0, 110));
    const auto PointVelocity = [Vehicle](const FVector& Point)
    {
        return Vehicle ? Vehicle->GetHull()->GetPhysicsLinearVelocityAtPoint(Point) : FVector::ZeroVector;
    };
    const double Now = GetWorld()->GetTimeSeconds();
    Beam->SetVisibility(false);
    if (!IsTargetValid(TargetIndex, Home))
    {
        TargetIndex = INDEX_NONE;
        if (Now >= NextScan && !bOnFinalApproach)
        {
            NextScan = Now + ScanIntervalSeconds;
            TargetIndex = FindTarget(Home);
        }
    }

    const bool bPowered = UpdatePowerRequest(TargetIndex != INDEX_NONE || !bDocked);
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
        const FVector Target = GetModulePose(TargetIndex).GetLocation();
        const FVector Standoff = Target + Bay.GetUnitAxis(EAxis::Z) * 100.f;
        Navigate(Standoff, PointVelocity(Standoff), DeltaSeconds);
        if (FVector::DistSquared(GetActorLocation(), Target) < FMath::Square(1000.f))
        {
            DrawRepairBeam(Target);
            if (Now >= NextRepair)
            {
                if (Vehicle)
                {
                    Vehicle->GetDamageModel().RepairPart(TargetIndex, RepairAmount);
                }
                else
                {
                    Base->RepairLiveModule(TargetIndex, RepairAmount);
                }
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
        UpdatePowerRequest(false);
    }
}

void ABTBRepairBot::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    UpdatePowerRequest(false);
    Super::EndPlay(EndPlayReason);
}
