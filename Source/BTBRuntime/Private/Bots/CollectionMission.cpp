// Collection mission state machine. No navigation or storage happens here.
#include "Bots/CollectionMission.h"

namespace BTB::Bots
{
FCollectionMission::FCollectionMission(const FCollectionBotConfig& InConfig)
    : Config(InConfig)
{
}

bool FCollectionMission::IsMissionInvalid(const FCollectionMissionInput& Input, const FBotLootView& Loot,
    const FBotHoldView& Hold) const
{
    return !Loot.bClaimedByMe || !Hold.OwnerId.Equals(Input.HomeOwnerId, ESearchCase::CaseSensitive) ||
        Hold.Kind != Loot.Kind || Hold.Free <= 0 ||
        Input.TimeSeconds - MissionStartedAt > static_cast<double>(Config.MissionTimeoutSeconds);
}

void FCollectionMission::FindTarget(const FCollectionMissionInput& Input)
{
    const FBotLootView* BestLoot = nullptr;
    const FBotHoldView* BestHold = nullptr;
    float BestDistanceSquared = Config.TargetRangeCm * Config.TargetRangeCm;
    for (const FBotLootView& Loot : Input.Loot)
    {
        if (!Loot.bAvailable || Loot.Kind != Salvage::ECargoKind::SpecialPart)
        {
            continue;
        }

        const float DistanceSquared = static_cast<float>(FVector::DistSquared(Loot.Position, Input.HomePosition));
        if (DistanceSquared >= BestDistanceSquared)
        {
            continue;
        }

        const FBotHoldView* Receiver = nullptr;
        float BestReceiverDistance = TNumericLimits<float>::Max();
        for (const FBotHoldView& Hold : Input.Holds)
        {
            if (!Hold.OwnerId.Equals(Input.HomeOwnerId, ESearchCase::CaseSensitive) ||
                Hold.Kind != Loot.Kind || Hold.Free <= 0)
            {
                continue;
            }
            const float ReceiverDistance = static_cast<float>(FVector::DistSquared(Hold.Position, Input.HomePosition));
            if (ReceiverDistance < BestReceiverDistance)
            {
                BestReceiverDistance = ReceiverDistance;
                Receiver = &Hold;
            }
        }

        if (Receiver)
        {
            BestLoot = &Loot;
            BestHold = Receiver;
            BestDistanceSquared = DistanceSquared;
        }
    }

    if (BestLoot && BestHold && Input.TryClaim && Input.TryClaim(BestLoot->Id, BestHold->Id))
    {
        TargetDropId = BestLoot->Id;
        DestinationHoldId = BestHold->Id;
        MissionStartedAt = Input.TimeSeconds;
    }
}

void FCollectionMission::Tick(const FCollectionMissionInput& Input, FCollectionMissionOutput& OutOutput)
{
    OutOutput = FCollectionMissionOutput();

    // A destroyed home removes the bot. The world owns destruction; the mission only forgets its cargo.
    if (!Input.bHomeValid)
    {
        Reset();
        return;
    }

    if (!Input.bOwnerOperational)
    {
        if (HasTarget())
        {
            OutOutput.bAbandoned = true;
            Reset();
        }
        return;
    }

    const FBotLootView* Loot = nullptr;
    const FBotHoldView* Hold = nullptr;
    if (HasTarget())
    {
        Loot = Input.Loot.FindByPredicate([this](const FBotLootView& View) { return View.Id == TargetDropId; });
        Hold = Input.Holds.FindByPredicate([this](const FBotHoldView& View) { return View.Id == DestinationHoldId; });
        if (!Loot || !Hold || IsMissionInvalid(Input, *Loot, *Hold))
        {
            // The caller releases all reservations held by this bot after Tick.
            // Claiming another packet here would lose the new reservation as well.
            OutOutput.bAbandoned = true;
            OutOutput.Command = EBotCommand::ReturnHome;
            Reset();
            return;
        }
    }

    if (!HasTarget() && Input.TimeSeconds >= NextScanAt)
    {
        NextScanAt = Input.TimeSeconds + FMath::Max(0.25, static_cast<double>(Config.FindTargetIntervalSeconds));
        const FString Before = TargetDropId;
        FindTarget(Input);
        OutOutput.bStarted = Before.IsEmpty() && !TargetDropId.IsEmpty();
        Loot = TargetDropId.IsEmpty() ? nullptr : Input.Loot.FindByPredicate(
            [this](const FBotLootView& View) { return View.Id == TargetDropId; });
    }

    if (!HasTarget() || !Loot)
    {
        OutOutput.Command = EBotCommand::ReturnHome;
        return;
    }

    OutOutput.DropId = TargetDropId;
    OutOutput.HoldId = DestinationHoldId;
    OutOutput.TargetPosition = Loot->Position;

    // Power only gates the launch from a docked home; an airborne bot always finishes or returns.
    if (Config.bRequiresPower && Input.bDocked && !Input.bPowerAvailable)
    {
        OutOutput.Command = EBotCommand::Idle;
        return;
    }

    if (Loot->bCarried)
    {
        OutOutput.Command = Input.bDocked ? EBotCommand::Deliver : EBotCommand::ReturnHome;
        return;
    }

    OutOutput.Command = static_cast<float>(FVector::DistSquared(Input.BotPosition, Loot->Position)) <=
            Config.PickupDistanceCm * Config.PickupDistanceCm
        ? EBotCommand::Pickup
        : EBotCommand::MoveToDrop;
}

void FCollectionMission::NotifyDelivered(double TimeSeconds)
{
    TargetDropId.Reset();
    DestinationHoldId.Reset();
    NextScanAt = TimeSeconds + FMath::Max(0.25, static_cast<double>(Config.FindTargetIntervalSeconds));
}

void FCollectionMission::Reset()
{
    TargetDropId.Reset();
    DestinationHoldId.Reset();
    MissionStartedAt = 0.0;
}
}
