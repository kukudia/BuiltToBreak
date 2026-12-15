// Shared sortie: scan the host's live modules, request bay power, repair, then dock.
#include "Bots/BTBRepairBot.h"

#include "Bots/BotNavigation.h"
#include "Bots/BTBBotFlightBody.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Siege/BTBStructureActor.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "UObject/ConstructorHelpers.h"
#include "VFX/BTBWorldVfx.h"

using namespace BTB::Bots;

ABTBRepairBot::ABTBRepairBot()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    Body = CreateDefaultSubobject<UBTBBotFlightBody>(TEXT("FlightBody"));
    SetRootComponent(Body);
    auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Drone"));
    Mesh->SetupAttachment(Body);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Mesh->SetStaticMesh(Sphere.Object);
    Mesh->SetRelativeScale3D(FVector(0.42, 0.32, 0.19));
    UBTBBotFlightBody::ConfigureVisual(*Mesh);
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
    if (Beam)
    {
        Beam->SetVisibility(false);
    }
    UpdatePowerRequest(false);
    const FTransform Bay = GetModulePose(BayIndex);
    Body->HoldAtDock(Bay.TransformPositionNoScale(FVector(0, 0, 10)), Bay.GetRotation());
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
    if (const ABTBStructureActor* Base = Structure.Get())
    {
        // Structures keep a cached repairable-module set; a base can own thousands of modules and
        // hundreds of bays, so idle bots must not scan the whole structure every second.
        return Base->FindRepairTarget(Home, GetActorLocation(), SearchRadiusCm);
    }
    int32 Nearest = INDEX_NONE;
    double BestDistance = TNumericLimits<double>::Max();
    const auto* Vehicle = Carrier.Get();
    const int32 Count = Vehicle ? Vehicle->GetDesign().Parts.Num() : 0;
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


void ABTBRepairBot::UpdateRepairBeam(const FVector& Target)
{
    if (const auto* Vfx = GetWorld()->GetSubsystem<UBTBWorldVfx>())
    {
        if (!Beam)
        {
            Beam = Vfx->StartRepair(*this);
        }
        if (Beam)
        {
            Vfx->MoveRepair(*Beam, GetActorLocation(), Target);
            Beam->SetVisibility(true);
        }
    }
}

void ABTBRepairBot::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    ABTBVehicle* Vehicle = Carrier.Get();
    ABTBStructureActor* Base = Structure.Get();
    const bool bBayAlive = Vehicle
        ? Vehicle->IsBotBayAlive(BayIndex)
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
        return Vehicle ? UBTBBotFlightBody::GetPointVelocity(*Vehicle, Point) : FVector::ZeroVector;
    };
    const double Now = GetWorld()->GetTimeSeconds();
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
        Body->HoldAtDock(Home, Bay.GetRotation());
        if (!bPowered || TargetIndex == INDEX_NONE)
        {
            return;
        }
        bDocked = false;
        Body->Launch(PointVelocity(Home));
        NextRepair = Now + RepairIntervalSeconds;
    }
    // Like the source, a bot already airborne can finish the sortie as the bay loses power.
    if (TargetIndex != INDEX_NONE)
    {
        const FVector Target = GetModulePose(TargetIndex).GetLocation();
        const FVector Standoff = Target + Bay.GetUnitAxis(EAxis::Z) * 100.f;
        Body->FlyTo(Standoff, PointVelocity(Standoff));
        if (FVector::DistSquared(GetActorLocation(), Target) < FMath::Square(1000.f))
        {
            UpdateRepairBeam(Target);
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
        else if (Beam)
        {
            Beam->SetVisibility(false);
        }
        return;
    }

    if (Beam)
    {
        Beam->SetVisibility(false);
    }

    if (!bOnFinalApproach)
    {
        bOnFinalApproach = FVector::DistSquared(GetActorLocation(), Approach) <=
            FMath::Square(FBotNavigationPolicy::DockingApproachToleranceCm);
        if (!bOnFinalApproach)
        {
            Body->FlyTo(Approach, PointVelocity(Approach));
            return;
        }
    }
    if (Body->ApproachDock(Home, Bay.GetRotation(), PointVelocity(Home)))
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
