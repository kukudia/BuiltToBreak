// Fixed installations share the ship power solver. Refresh on demand changes and at service cadence.
#include "Siege/BTBStructureActor.h"
#include "Sim/BTBVehicle.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/BTBSalvageSession.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"

void ABTBStructureActor::RefreshGrid()
{
    for (auto& Node : GridNodes)
    {
        Node.bEnabled = IsModuleAlive(Node.PartIndex);
        for (const auto& Bay : RepairBays)
        {
            if (Bay.Load.PartIndex == Node.PartIndex)
            {
                Node.bWorkRequested = Bay.Load.bWorkRequested;
                break;
            }
        }
    }
    Grid.Rebuild(GridNodes);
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

void ABTBStructureActor::ServiceModules(double Now, TConstArrayView<ABTBVehicle*> Hostiles,
    UBTBSalvageSession& Salvage)
{
    if (!bRelayGrid || Now < NextService)
    {
        return;
    }
    NextService = Now + 0.5;
    RefreshGrid();
    for (int32 Index : Emplacements)
    {
        const float Efficiency = SupplyFor(Index);
        if (Efficiency <= 0)
        {
            continue;
        }
        const FVector Origin = GetModuleWorldTransform(Index).GetLocation() + FVector(0, 0, 65);
        for (auto* Ship : Hostiles)
        {
            if (!IsValid(Ship) || Ship->IsCockpitDestroyed() ||
                FVector::DistSquared(Origin, Ship->GetActorLocation()) > FMath::Square(6500.0))
            {
                continue;
            }
            FHitResult Hit;
            if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, Ship->GetCockpitLocation(), ECC_Visibility) &&
                Hit.GetActor() == Ship)
            {
                Ship->ApplyTurretImpact(Hit.ImpactPoint, 12.0f * Efficiency, Now, FVector::ZeroVector);
                DrawDebugLine(GetWorld(), Origin, Hit.ImpactPoint, FColor::Orange, false, 0.11f, 0, 3);
                break;
            }
        }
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
