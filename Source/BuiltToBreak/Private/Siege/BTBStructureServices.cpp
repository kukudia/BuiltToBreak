// Fixed installations share the ship power solver. Emplacements reuse the vehicle laser presentation.
#include "Siege/BTBStructureActor.h"
#include "Siege/BTBStructureEmplacements.h"
#include "Sim/BTBVehicle.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/BTBSalvageSession.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

void ABTBStructureActor::RefreshGrid()
{
    for (auto& Node : GridNodes)
    {
        Node.bEnabled = IsModuleAlive(Node.PartIndex);
    }
    // Repair bays are the only work requests changed outside ConfigureRepairBays. Sync their grid node
    // directly (O(bays)) instead of searching every bay for every node (O(nodes x bays)).
    for (const FRepairBay& Bay : RepairBays)
    {
        if (GridNodes.IsValidIndex(Bay.NodeIndex))
        {
            GridNodes[Bay.NodeIndex].bWorkRequested = Bay.Load.bWorkRequested;
        }
    }
    Grid.Rebuild(GridNodes);
    LastGridRebuildFrame = GFrameCounter;
}

float ABTBStructureActor::SupplyFor(int32 PartIndex) const
{
    const int32 Index = GridNodes.IndexOfByPredicate([PartIndex](const auto& Node)
    {
        return Node.PartIndex == PartIndex;
    });
    if (Index == INDEX_NONE || !IsModuleAlive(PartIndex))
    {
        return 0;
    }
    const auto& State = Grid.GetState(Index);
    return State.bWorking ? State.SupplyEfficiency : 0;
}

void ABTBStructureActor::SetEmplacementFriendly(bool bFriendly)
{
    bEmplacementFriendly = bFriendly;
}

FLinearColor ABTBStructureActor::GetEmplacementLaserColor() const
{
    return BTB::Defense::StructureLaserColor(bEmplacementFriendly);
}

FVector ABTBStructureActor::GetEmplacementMuzzle(int32 EmplacementIndex) const
{
    if (!Emplacements.IsValidIndex(EmplacementIndex))
    {
        return GetActorLocation();
    }
    const int32 PartIndex = Emplacements[EmplacementIndex].PartIndex;
    if (!OrderedModules.IsValidIndex(PartIndex))
    {
        return GetActorLocation();
    }
    const UStaticMeshComponent* Module = OrderedModules[PartIndex];
    const FBoxSphereBounds Bounds = Module->Bounds;
    if (Bounds.BoxExtent.Z > 0.0)
    {
        // Top of the turret collision box plus clearance, so neither the turret itself nor the deck
        // below it can capture the start of a steep upward/downward shot. For the 1x1x1 examples this
        // equals the original module centre + 65 cm origin.
        return FVector(Bounds.Origin.X, Bounds.Origin.Y,
            Bounds.Origin.Z + Bounds.BoxExtent.Z + BTB::Defense::StructureMuzzleClearanceCm);
    }
    return Module->GetComponentLocation() + FVector(0.0, 0.0, 65.0);
}

void ABTBStructureActor::UpdateRepairableModule(int32 PartIndex) const
{
    if (!OrderedModules.IsValidIndex(PartIndex))
    {
        return;
    }
    if (RepairablePositions.Num() != OrderedModules.Num())
    {
        RebuildRepairableModules();
        return;
    }
    const int32 Position = RepairablePositions[PartIndex];
    if (IsModuleRepairable(PartIndex))
    {
        if (Position == INDEX_NONE)
        {
            RepairablePositions[PartIndex] = RepairableModules.Add(PartIndex);
        }
        return;
    }
    if (Position != INDEX_NONE)
    {
        // O(1) swap removal keeps the damaged-module set exact across every damage and repair event.
        const int32 Last = RepairableModules.Last();
        RepairableModules[Position] = Last;
        RepairablePositions[Last] = Position;
        RepairableModules.Pop(EAllowShrinking::No);
        RepairablePositions[PartIndex] = INDEX_NONE;
    }
}

void ABTBStructureActor::RebuildRepairableModules() const
{
    RepairableModules.Reset();
    RepairablePositions.Init(INDEX_NONE, OrderedModules.Num());
    for (int32 Index = 0; Index < OrderedModules.Num(); ++Index)
    {
        if (IsModuleRepairable(Index))
        {
            RepairablePositions[Index] = RepairableModules.Add(Index);
        }
    }
}

int32 ABTBStructureActor::FindRepairTarget(const FVector& Home, const FVector& SearchFrom, double SearchRadiusCm) const
{
    if (!FMath::IsFinite(SearchRadiusCm) || SearchRadiusCm < 0.0)
    {
        return INDEX_NONE;
    }
    if (RepairablePositions.Num() != OrderedModules.Num())
    {
        RebuildRepairableModules();
    }
    const double SearchRadiusSquared = FMath::Square(SearchRadiusCm);
    int32 Nearest = INDEX_NONE;
    double BestDistance = TNumericLimits<double>::Max();
    // Repair bots only visit damaged modules; the cached set avoids rescanning thousands of healthy
    // modules on every bot scan.
    for (const int32 PartIndex : RepairableModules)
    {
        // The cache is maintained on every damage/repair path; keep the query safe if health is ever
        // restored through another route.
        if (!IsModuleRepairable(PartIndex))
        {
            continue;
        }
        const FVector Position = GetModuleWorldTransform(PartIndex).GetLocation();
        if (FVector::DistSquared(Position, Home) > SearchRadiusSquared)
        {
            continue;
        }
        const double Distance = FVector::DistSquared(Position, SearchFrom);
        if (Distance < BestDistance || (Distance == BestDistance && (Nearest == INDEX_NONE || PartIndex < Nearest)))
        {
            Nearest = PartIndex;
            BestDistance = Distance;
        }
    }
    return Nearest;
}

void ABTBStructureActor::InitializeEmplacementSchedule(double Now)
{
    const double Interval = FMath::Max(0.01, static_cast<double>(EmplacementWeapon.Interval));
    for (int32 EmplacementIndex = 0; EmplacementIndex < Emplacements.Num(); ++EmplacementIndex)
    {
        FEmplacement& Emplacement = Emplacements[EmplacementIndex];
        Emplacement.LaserSlotKey = EmplacementKeyBase + EmplacementIndex;
        // Deterministic phases spread one battery discharge across the full interval: a 192-turret
        // base fires a few beams per frame instead of 192 in one frame, without changing turret DPS.
        Emplacement.NextFire = Now + BTB::Defense::EmplacementPhase(EmplacementIndex, Emplacements.Num(), Interval);
    }
}

void ABTBStructureActor::ServiceEmplacements(double Now, TConstArrayView<ABTBVehicle*> Hostiles)
{
    if (Emplacements.IsEmpty())
    {
        return;
    }
    if (!GetWorld())
    {
        return;
    }
    const double Interval = FMath::Max(0.01, static_cast<double>(EmplacementWeapon.Interval));
    for (int32 EmplacementIndex = 0; EmplacementIndex < Emplacements.Num(); ++EmplacementIndex)
    {
        FEmplacement& Emplacement = Emplacements[EmplacementIndex];
        if (Now < Emplacement.NextFire)
        {
            continue;
        }
        // Stay on the fixed phase grid. A tick missed while defense was idle (deployment, dead player,
        // long hitch) is skipped instead of releasing a stored burst on the next service call. The
        // arithmetic fast-forward keeps the phase grid exact without looping over every missed tick.
        const double SinceDue = Now - Emplacement.NextFire;
        const bool bOnSchedule = SinceDue < Interval;
        Emplacement.NextFire += (FMath::FloorToDouble(FMath::Max(0.0, SinceDue) / Interval) + 1.0) * Interval;
        if (!bOnSchedule || Hostiles.IsEmpty())
        {
            continue;
        }
        const float Efficiency = SupplyFor(Emplacement.PartIndex);
        if (Efficiency <= 0.0f)
        {
            continue;
        }
        FBTBEmplacementShot Shot;
        if (BTB::Defense::FireStructureEmplacement(*this, GetEmplacementMuzzle(EmplacementIndex), Now, Efficiency,
            Hostiles, EmplacementWeapon, GetEmplacementLaserColor(), Emplacement.LaserSlotKey, Shot))
        {
            ++EmplacementVolleyCount;
            LastEmplacementShot = Shot;
        }
    }
}

void ABTBStructureActor::ServiceModules(double Now, TConstArrayView<ABTBVehicle*> Hostiles,
    UBTBSalvageSession& Salvage)
{
    if (!bRelayGrid)
    {
        return;
    }
    const bool bRefreshDue = Now >= NextService;
    if (bRefreshDue)
    {
        NextService = Now + 0.5;
        RefreshGrid();
    }
    // Building and Base share this entry point. Emplacements advance their own stagger on every call;
    // the power refresh and salvage relay keep the original 0.5 s service cadence.
    ServiceEmplacements(Now, Hostiles);
    if (!bRefreshDue)
    {
        return;
    }

    // Relay nearby unclaimed packets into the carrier's existing reservation and persistence path.
    auto* Carrier = Salvage.GetCarrier();
    if (!IsValid(Carrier) || !Salvage.IsOwnerOperational() || !Salvage.IsCollectionActive() ||
        FVector::DistSquared(Carrier->GetActorLocation(), GetActorLocation()) > FMath::Square(12000.0))
    {
        return;
    }
    using BTB::Salvage::ECargoKind;
    for (int32 Index : Collectors)
    {
        const float Efficiency = SupplyFor(Index);
        if (Efficiency <= 0)
        {
            continue;
        }
        const auto Origin = GetModuleWorldTransform(Index).GetLocation();
        for (ABTBLootDrop* Drop : Salvage.GetDrops())
        {
            if (!IsValid(Drop) || !Drop->IsAvailable() || FVector::DistSquared(Origin, Drop->GetActorLocation()) >
                FMath::Square(4500.0))
            {
                continue;
            }
            const auto Kind = Drop->GetItem().Kind;
            const FString Required = Kind == ECargoKind::Coins ? TEXT("CoinHold") :
                Kind == ECargoKind::Technology ? TEXT("TechnologyHold") : TEXT("CargoHold");
            for (const auto& Hold : Storage)
            {
                if (Hold.Value == Required && SupplyFor(Hold.Key) > 0)
                {
                    Drop->StopScatter();
                    Drop->SetActorLocation(FMath::VInterpConstantTo(Drop->GetActorLocation(),
                        Carrier->GetActorLocation(), 0.5f, 1600.0f * Efficiency));
                    break;
                }
            }
        }
    }
}
