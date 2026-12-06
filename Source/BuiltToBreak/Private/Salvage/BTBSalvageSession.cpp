// Owns drops, powered holds and collection drones for the current playable carrier.
#include "Salvage/BTBSalvageSession.h"

#include "Bots/BTBCollectionBot.h"
#include "Engine/World.h"
#include "Salvage/BTBLootDrop.h"
#include "Sim/BTBFragment.h"
#include "Sim/BTBVehicle.h"

void UBTBSalvageSession::Start(int32 Seed)
{
    Random.Initialize(Seed);
}

void UBTBSalvageSession::WatchEnemy(ABTBVehicle& Vehicle)
{
    Vehicle.OnPartDestroyed.AddWeakLambda(this, [this](int32, const FString& ResourcePath, const FVector& Position)
    {
        ConvertModule(ResourcePath, Position);
    });
    Vehicle.OnFragmentSpawned.AddUObject(this, &UBTBSalvageSession::TrackFragment);
}

void UBTBSalvageSession::TrackFragment(ABTBFragment& Fragment, TConstArrayView<int32> Parts,
    const BTB::Design::FDesignDocument& Design)
{
    struct FFragmentModule
    {
        FString ResourcePath;
        FVector LocalPosition;
    };
    TArray<FFragmentModule> Modules;
    Modules.Reserve(Parts.Num());
    for (const int32 Index : Parts)
    {
        const auto& Part = Design.Parts[Index];
        Modules.Add({Part.ResourcePath, Part.LocalTransform.GetLocation()});
    }
    // Keep the resource and pose after the source actor is gone. Only natural expiry can pay salvage.
    Fragment.OnFragmentExpired.AddWeakLambda(this, [this, Modules = MoveTemp(Modules)](const ABTBFragment& Wreck)
    {
        const FTransform Pose = Wreck.GetActorTransform();
        for (const FFragmentModule& Module : Modules)
        {
            ConvertModule(Module.ResourcePath, Pose.TransformPosition(Module.LocalPosition));
        }
    });
    Fragments.RemoveAll([](const auto& Entry) { return !Entry.IsValid(); });
    Fragments.Add(&Fragment);
}

void UBTBSalvageSession::ConvertModule(const FString& ResourcePath, const FVector& Position)
{
    const auto Conversion = BTB::Salvage::ConvertWreckBlock(Settings, ResourcePath, true, false, Random);
    if (!Conversion.bHasDrop)
    {
        return;
    }

    SpawnDrop(Conversion.Drop, Position);
}

ABTBLootDrop* UBTBSalvageSession::SpawnDrop(const BTB::Salvage::FCargoItem& Item, const FVector& Position)
{
    FActorSpawnParameters Params;
    Params.Owner = GetOwner();
    Params.OverrideLevel = GetOwner()->GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (auto* Drop = GetWorld()->SpawnActor<ABTBLootDrop>(Position, FRotator::ZeroRotator, Params))
    {
        Drop->Initialize(Item, Position, ++DropSerial);
        Drops.RemoveAll([](const auto& Entry) { return !IsValid(Entry); });
        Drops.Add(Drop);
        return Drop;
    }
    return nullptr;
}

void UBTBSalvageSession::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    for (auto& Entry : Fragments)
    {
        if (auto* Fragment = Entry.Get())
        {
            Fragment->Destroy();
        }
    }
    Fragments.Reset();
    UnbindCarrier();
    for (ABTBLootDrop* Drop : Drops)
    {
        if (IsValid(Drop))
        {
            Drop->Destroy();
        }
    }
    Drops.Reset();
    Super::EndPlay(EndPlayReason);
}

void UBTBSalvageSession::UnbindCarrier()
{
    for (ABTBCollectionBot* Bot : Bots)
    {
        if (IsValid(Bot))
        {
            Bot->Destroy();
        }
    }
    if (ABTBVehicle* Vehicle = Carrier.Get())
    {
        Vehicle->OnPartDestroyed.RemoveAll(this);
    }
    Bots.Reset();
    BotParts.Reset();
    Holds.Reset();
    Carrier.Reset();
}

bool UBTBSalvageSession::HasStoredCargo() const
{
    return Holds.ContainsByPredicate([](const FHoldBinding& Binding)
    {
        return !Binding.Hold->GetContents().IsEmpty();
    });
}

void UBTBSalvageSession::BindCarrier(ABTBVehicle& Vehicle, float InAttractRangeCm)
{
    Carrier = &Vehicle;
    Vehicle.OnPartDestroyed.AddUObject(this, &UBTBSalvageSession::ReleaseCarrierHold);
    AttractRangeCm = InAttractRangeCm;
    const auto& Design = Vehicle.GetDesign();
    BTB::Bots::FCollectionBotConfig BotConfig;
    BotConfig.TargetRangeCm = 6000.0f;
    BotConfig.FindTargetIntervalSeconds = 0.5f;
    BotConfig.PickupDistanceCm = 120.0f;
    BotConfig.MissionTimeoutSeconds = 45.0f;
    BotConfig.bRequiresPower = true;

    for (int32 PartIndex = 0; PartIndex < Design.Parts.Num(); ++PartIndex)
    {
        const BTB::Design::FDesignPart& Part = Design.Parts[PartIndex];
        const FString Path = Part.ResourcePath;
        BTB::Salvage::ECargoKind Kind = BTB::Salvage::ECargoKind::Coins;
        int32 Capacity = 0;
        bool bIsHold = true;
        if (Path.EndsWith(TEXT("CargoHold.prefab"), ESearchCase::IgnoreCase))
        {
            Kind = BTB::Salvage::ECargoKind::SpecialPart;
            Capacity = 8;
        }
        else if (Path.EndsWith(TEXT("CoinHold.prefab"), ESearchCase::IgnoreCase))
        {
            Kind = BTB::Salvage::ECargoKind::Coins;
            Capacity = 100;
        }
        else if (Path.EndsWith(TEXT("TechnologyHold.prefab"), ESearchCase::IgnoreCase))
        {
            Kind = BTB::Salvage::ECargoKind::Technology;
            Capacity = 100;
        }
        else
        {
            bIsHold = false;
        }

        if (bIsHold)
        {
            FHoldBinding& Binding = Holds.AddDefaulted_GetRef();
            Binding.PartId = Part.Id;
            Binding.LocalOffset = Part.LocalTransform.GetLocation();
            Binding.PartIndex = PartIndex;
            Binding.Hold = MakeUnique<BTB::Salvage::FCargoHold>(Kind, Capacity, true);
            if (Part.Cargo.IsSet())
            {
                // Restoring a saved hold precedes power checks, which only govern new intake.
                Binding.Hold->Restore(Part.Cargo.GetValue());
            }
            continue;
        }

        if (!Path.EndsWith(TEXT("CollectionBotContainer.prefab"), ESearchCase::IgnoreCase))
        {
            continue;
        }

        FActorSpawnParameters Params;
        Params.Owner = GetOwner();
        Params.OverrideLevel = GetOwner()->GetLevel();
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const FVector HomeOffset = Part.LocalTransform.GetLocation() + FVector(0.0f, 0.0f, 200.0f);
        const FVector Home = Vehicle.GetActorTransform().TransformPosition(HomeOffset);
        ABTBCollectionBot* Bot = GetWorld()->SpawnActor<ABTBCollectionBot>(ABTBCollectionBot::StaticClass(), Home,
            Vehicle.GetActorRotation(), Params);
        if (!Bot)
        {
            continue;
        }
        const FString BotId = FString::Printf(TEXT("bot-%d"), Bots.Num());
        BotParts.Add(BotId, PartIndex);
        Bot->Initialize(this, &Vehicle, HomeOffset, BotConfig, BotId);
        Bots.Add(Bot);
    }
}

void UBTBSalvageSession::RestoreRefittedHolds(const ABTBVehicle& Vehicle)
{
    if (Carrier.Get() != &Vehicle)
    {
        return;
    }
    for (FHoldBinding& Binding : Holds)
    {
        if (Vehicle.IsPartAlive(Binding.PartIndex) && Binding.Hold->IsReleased())
        {
            // The old cargo already became loot. Refit restores an empty hold.
            Binding.Hold->Restore({});
        }
    }
}

void UBTBSalvageSession::ReleaseCarrierHold(int32 PartIndex, const FString&, const FVector& Position)
{
    const FHoldBinding* Binding = Holds.FindByPredicate([PartIndex](const FHoldBinding& Hold)
    {
        return Hold.PartIndex == PartIndex;
    });
    if (!Binding || Binding->Hold->IsReleased())
    {
        return;
    }

    // Release incoming cargo claims before the hold clears the matching reservations.
    for (ABTBLootDrop* Drop : Drops)
    {
        if (IsValid(Drop) && !Drop->IsConsumed() && Binding->Hold->IsReservedBy(Drop->GetDropId()))
        {
            Drop->ReleaseClaim();
        }
    }
    Binding->Hold->ReleaseContents([this, &Position](const BTB::Salvage::FCargoItem& Item)
    {
        SpawnDrop(Item, Position + Random.VRand() * (65.0f * FMath::Pow(Random.FRand(), 1.0f / 3.0f)));
    });
}

ABTBLootDrop* UBTBSalvageSession::FindLootDrop(const FString& DropId) const
{
    for (ABTBLootDrop* Drop : Drops)
    {
        if (IsValid(Drop) && Drop->GetDropId() == DropId)
        {
            return Drop;
        }
    }
    return nullptr;
}

int32 UBTBSalvageSession::FindPowerNode(const ABTBVehicle& Vehicle, int32 PartIndex)
{
    // Fracture compacts the live power array, while the design part indices stay stable.
    return Vehicle.GetPowerNodes().IndexOfByPredicate([PartIndex](const BTB::Power::FPowerNode& Node)
    {
        return Node.PartIndex == PartIndex;
    });
}

void UBTBSalvageSession::ApplyPower()
{
    ABTBVehicle* Defender = Carrier.Get();
    UBTBSimulationSubsystem* Simulation = GetWorld() ? GetWorld()->GetSubsystem<UBTBSimulationSubsystem>() : nullptr;
    const bool bAlive = Defender && !Defender->IsCockpitDestroyed();
    TConstArrayView<BTB::Power::FPowerNodeState> States;
    if (Simulation && Defender)
    {
        States = Simulation->GetPowerStates(Defender->GetUnit());
    }

    for (FHoldBinding& Binding : Holds)
    {
        const bool bRetained = bAlive && Defender->IsPartAlive(Binding.PartIndex);
        const int32 Node = bRetained ? FindPowerNode(*Defender, Binding.PartIndex) : INDEX_NONE;
        Binding.Hold->SetOperational(States.IsValidIndex(Node) && States[Node].bWorking);
        if (States.IsValidIndex(Node))
        {
            Simulation->SetLoadRequested(Defender->GetUnit(), Node, Binding.Hold->GetReservedCount() > 0);
        }
    }

    for (const ABTBCollectionBot* Bot : Bots)
    {
        if (!IsValid(Bot))
        {
            continue;
        }
        const int32 PartIndex = BotParts.FindChecked(Bot->GetBotId());
        const int32 Node = bAlive && Defender->IsPartAlive(PartIndex) ? FindPowerNode(*Defender, PartIndex) : INDEX_NONE;
        if (States.IsValidIndex(Node))
        {
            Simulation->SetLoadRequested(Defender->GetUnit(), Node, !Bot->IsDocked() || Bot->GetMission().HasTarget());
        }
    }
}

void UBTBSalvageSession::UpdateCollection(float DeltaSeconds)
{
    ApplyPower();
    ABTBVehicle* Defender = Carrier.Get();
    if (!IsOwnerOperational())
    {
        return;
    }

    const FTransform DefenderTransform = Defender->GetActorTransform();
    for (int32 Index = Drops.Num() - 1; Index >= 0; --Index)
    {
        ABTBLootDrop* Drop = Drops[Index];
        if (!IsValid(Drop) || Drop->IsConsumed())
        {
            Drops.RemoveAt(Index);
            continue;
        }
        if (Drop->IsCarried() || !Drop->IsAvailable() ||
            Drop->GetItem().Kind == BTB::Salvage::ECargoKind::SpecialPart)
        {
            continue;
        }

        FHoldBinding* Best = nullptr;
        FVector BestPosition = FVector::ZeroVector;
        float BestDistanceSquared = AttractRangeCm * AttractRangeCm;
        for (FHoldBinding& Binding : Holds)
        {
            if (!Defender->IsPartAlive(Binding.PartIndex) || Binding.Hold->GetKind() != Drop->GetItem().Kind ||
                !Binding.Hold->CanReceive(Drop->GetItem(), Drop->GetDropId()))
            {
                continue;
            }
            const FVector HoldPosition = DefenderTransform.TransformPosition(Binding.LocalOffset);
            const float DistanceSquared = static_cast<float>(FVector::DistSquared(HoldPosition, Drop->GetActorLocation()));
            if (DistanceSquared < BestDistanceSquared)
            {
                BestDistanceSquared = DistanceSquared;
                Best = &Binding;
                BestPosition = HoldPosition;
            }
        }

        // A moving carrier can leave range or make another hold nearer before the packet arrives.
        for (auto& Binding : Holds)
        {
            if (&Binding != Best)
            {
                Binding.Hold->ReleaseReservation(Drop->GetDropId());
            }
        }
        if (!Best)
        {
            continue;
        }

        // A packet reserves before power, exactly like the source attraction path; the hold powers up on the
        // next rebuild and only then accepts the store.
        if (!Best->Hold->IsReservedBy(Drop->GetDropId()))
        {
            Best->Hold->Reserve(Drop->GetItem(), Drop->GetDropId());
        }
        if (!Best->Hold->IsOperational())
        {
            continue;
        }

        Drop->StopScatter();
        const FVector Moved = FMath::VInterpConstantTo(Drop->GetActorLocation(), BestPosition, DeltaSeconds, 1200.0f);
        Drop->SetActorLocation(Moved);
        if (FVector::DistSquared(Moved, BestPosition) <= 900.0f)
        {
            const int32 Stored = Best->Hold->Store(Drop->GetItem(), Drop->GetDropId());
            if (Stored > 0)
            {
                Best->Hold->ReleaseReservation(Drop->GetDropId());
                Drop->DeliverPartial(Drop->GetItem().Amount - Stored);
                if (Drop->IsConsumed())
                {
                    Drops.RemoveAt(Index);
                }
            }
        }
    }
}

int32 UBTBSalvageSession::GetDropCount() const
{
    int32 Count = 0;
    for (const ABTBLootDrop* Drop : Drops)
    {
        Count += IsValid(Drop) && !Drop->IsConsumed() ? 1 : 0;
    }
    return Count;
}

int32 UBTBSalvageSession::CountRetainedCargo(BTB::Salvage::ECargoKind Kind) const
{
    const ABTBVehicle* Defender = Carrier.Get();
    if (!Defender || Defender->IsCockpitDestroyed())
    {
        return 0;
    }

    int32 Count = 0;
    for (const FHoldBinding& Binding : Holds)
    {
        if (!Defender->IsPartAlive(Binding.PartIndex) || Binding.Hold->GetKind() != Kind)
        {
            continue;
        }
        for (const BTB::Salvage::FCargoItem& Item : Binding.Hold->GetContents())
        {
            Count += Item.Amount;
        }
    }
    return Count;
}

int32 UBTBSalvageSession::GetDeliveries() const
{
    int32 Count = 0;
    for (const ABTBCollectionBot* Bot : Bots)
    {
        Count += IsValid(Bot) ? Bot->GetDeliveries() : 0;
    }
    return Count;
}

bool UBTBSalvageSession::IsOwnerOperational() const
{
    const auto* Vehicle = Carrier.Get();
    return Vehicle && !Vehicle->IsCockpitDestroyed();
}

bool UBTBSalvageSession::IsBotPowered(const FString& BotId) const
{
    const auto* Vehicle = Carrier.Get();
    const int32* PartIndex = BotParts.Find(BotId);
    auto* Simulation = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    if (!Simulation || !Vehicle || !PartIndex || !Vehicle->IsPartAlive(*PartIndex))
    {
        return false;
    }
    const auto States = Simulation->GetPowerStates(Vehicle->GetUnit());
    const int32 Node = FindPowerNode(*Vehicle, *PartIndex);
    return States.IsValidIndex(Node) && States[Node].bWorking;
}

TArray<BTB::Salvage::FCargoOwnerRecord> UBTBSalvageSession::CaptureReturnRecords() const
{
    TArray<BTB::Salvage::FCargoOwnerRecord> Records;
    if (!IsOwnerOperational())
    {
        return Records;
    }
    const auto& Vehicle = *Carrier.Get();
    for (const FHoldBinding& Binding : Holds)
    {
        if (Vehicle.IsPartAlive(Binding.PartIndex))
        {
            auto& Record = Records.AddDefaulted_GetRef();
            Record.PartId = Binding.PartId;
            Record.OwnerId = OwnerId;
            Record.bPlayerOwned = true;
            Record.bHasCockpit = true;
            Record.Hold = Binding.Hold.Get();
        }
    }
    return Records;
}

bool UBTBSalvageSession::AreBotsIdle() const
{
    for (const ABTBCollectionBot* Bot : Bots)
    {
        if (!IsValid(Bot))
        {
            continue;
        }
        if (!Bot->IsDocked() || Bot->GetMission().HasTarget())
        {
            return false;
        }
    }

    // Do not settle the return while a reachable special part still waits for a collector; otherwise the
    // settlement can beat the next scan interval and silently lose loot.
    const ABTBVehicle* Defender = Carrier.Get();
    if (!Defender)
    {
        return true;
    }
    bool bHasCapacity = false;
    for (const FHoldBinding& Binding : Holds)
    {
        if (Binding.Hold->GetKind() == BTB::Salvage::ECargoKind::SpecialPart && Binding.Hold->GetFree() > 0)
        {
            bHasCapacity = true;
            break;
        }
    }
    if (!bHasCapacity)
    {
        return true;
    }

    const FVector Home = Defender->GetActorLocation();
    for (const ABTBLootDrop* Drop : Drops)
    {
        if (!IsValid(Drop) || Drop->IsConsumed() || !Drop->IsAvailable() ||
            Drop->GetItem().Kind != BTB::Salvage::ECargoKind::SpecialPart)
        {
            continue;
        }
        if (FVector::DistSquared(Drop->GetActorLocation(), Home) <= 6000.0f * 6000.0f)
        {
            return false;
        }
    }
    return true;
}

void UBTBSalvageSession::BuildBotMissionViews(const FString& BotId, TArray<BTB::Bots::FBotLootView>& OutLoot,
    TArray<BTB::Bots::FBotHoldView>& OutHolds) const
{
    OutLoot.Reset();
    OutHolds.Reset();
    for (const ABTBLootDrop* Drop : Drops)
    {
        if (!IsValid(Drop) || Drop->IsConsumed())
        {
            continue;
        }
        BTB::Bots::FBotLootView& View = OutLoot.AddDefaulted_GetRef();
        View.Id = Drop->GetDropId();
        View.Position = Drop->GetActorLocation();
        View.Kind = Drop->GetItem().Kind;
        View.bAvailable = Drop->IsAvailable();
        View.bCarried = Drop->IsCarried();
        View.bClaimedByMe = Drop->IsClaimedBy(BotId);
        View.Amount = Drop->GetItem().Amount;
    }

    const ABTBVehicle* Defender = Carrier.Get();
    const FTransform DefenderTransform = Defender ? Defender->GetActorTransform() : FTransform::Identity;
    for (const FHoldBinding& Binding : Holds)
    {
        if (!Defender || !Defender->IsPartAlive(Binding.PartIndex))
        {
            continue;
        }
        BTB::Bots::FBotHoldView& View = OutHolds.AddDefaulted_GetRef();
        View.Id = Binding.PartId;
        View.OwnerId = OwnerId;
        View.Position = DefenderTransform.TransformPosition(Binding.LocalOffset);
        View.bOperational = Binding.Hold->IsOperational();
        View.Kind = Binding.Hold->GetKind();
        View.Free = Binding.Hold->GetFree();
    }
}

bool UBTBSalvageSession::TryClaimLoot(const FString& DropId, const FString& HoldId, const FString& BotId)
{
    ABTBLootDrop* Drop = FindLootDrop(DropId);
    if (!Drop || !Drop->IsAvailable())
    {
        return false;
    }

    FHoldBinding* Binding = Holds.FindByPredicate(
        [&HoldId](const FHoldBinding& Candidate) { return Candidate.PartId == HoldId; });
    const auto* Vehicle = Carrier.Get();
    if (!Binding || !Vehicle || !Vehicle->IsPartAlive(Binding->PartIndex) ||
        !Binding->Hold->Reserve(Drop->GetItem(), DropId))
    {
        return false;
    }
    if (!Drop->Claim(BotId, HoldId))
    {
        Binding->Hold->ReleaseReservation(DropId);
        return false;
    }
    return true;
}

void UBTBSalvageSession::ReleaseBotClaims(const FString& BotId)
{
    for (ABTBLootDrop* Drop : Drops)
    {
        if (!IsValid(Drop) || Drop->IsConsumed() || !Drop->IsClaimedBy(BotId))
        {
            continue;
        }
        for (FHoldBinding& Binding : Holds)
        {
            Binding.Hold->ReleaseReservation(Drop->GetDropId());
        }
        Drop->ReleaseClaim();
    }
}

void UBTBSalvageSession::CarryLoot(const FString& DropId, AActor* Collector)
{
    if (ABTBLootDrop* Drop = FindLootDrop(DropId))
    {
        Drop->Carry(Collector);
    }
}

int32 UBTBSalvageSession::DeliverBotCargo(const FString& DropId, const FString& HoldId)
{
    ABTBLootDrop* Drop = FindLootDrop(DropId);
    FHoldBinding* Binding = Holds.FindByPredicate(
        [&HoldId](const FHoldBinding& Candidate) { return Candidate.PartId == HoldId; });
    if (!Drop || Drop->IsConsumed() || !Binding)
    {
        return 0;
    }

    // An unpowered hold keeps the claim and reservation so the bot retries after the next power rebuild.
    if (!Binding->Hold->IsOperational())
    {
        return 0;
    }

    const int32 Stored = Binding->Hold->Store(Drop->GetItem(), DropId);
    Binding->Hold->ReleaseReservation(DropId);
    if (Stored <= 0)
    {
        Drop->ReleaseClaim();
        return 0;
    }

    const int32 Remaining = Drop->GetItem().Amount - Stored;
    if (Remaining > 0)
    {
        Drop->DeliverPartial(Remaining);
    }
    else
    {
        Drop->Consume();
    }
    return Stored;
}
