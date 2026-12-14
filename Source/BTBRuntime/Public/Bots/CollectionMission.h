// Ports Unity's CollectionBot mission loop: scan a home-owned special-part hold, claim one drop, carry it back
// while docked delivery is the only way to store. The world actor performs movement and claim side effects.
#pragma once

#include "CoreMinimal.h"
#include "Salvage/Cargo.h"

namespace BTB::Bots
{
enum class EBotCommand : uint8
{
    Idle,
    MoveToDrop,
    Pickup,
    ReturnHome,
    Deliver
};

struct BTBRUNTIME_API FCollectionBotConfig
{
    float TargetRangeCm = 6000.0f;
    float FindTargetIntervalSeconds = 0.5f;
    float PickupDistanceCm = 120.0f;
    float MissionTimeoutSeconds = 45.0f;
    bool bRequiresPower = true;
};

// Snapshots are rebuilt by the world each tick; the core never keeps actor pointers.
struct BTBRUNTIME_API FBotLootView
{
    FString Id;
    FVector Position = FVector::ZeroVector;
    Salvage::ECargoKind Kind = Salvage::ECargoKind::Coins;
    bool bAvailable = true;
    bool bCarried = false;
    bool bClaimedByMe = false;
    int32 Amount = 1;
};

struct BTBRUNTIME_API FBotHoldView
{
    FString Id;
    FString OwnerId;
    FVector Position = FVector::ZeroVector;
    bool bOperational = true;
    Salvage::ECargoKind Kind = Salvage::ECargoKind::Coins;
    int32 Free = 0;
};

struct BTBRUNTIME_API FCollectionMissionInput
{
    double TimeSeconds = 0.0;
    bool bHomeValid = true;
    bool bOwnerOperational = true;
    bool bPowerAvailable = true;
    bool bDocked = true;
    FVector BotPosition = FVector::ZeroVector;
    FVector HomePosition = FVector::ZeroVector;
    FString HomeOwnerId;
    TArray<FBotLootView> Loot;
    TArray<FBotHoldView> Holds;
    // The world performs the actual hold reservation and loot claim. It must return false when either fails.
    TFunction<bool(const FString& DropId, const FString& HoldId)> TryClaim;
};

struct BTBRUNTIME_API FCollectionMissionOutput
{
    EBotCommand Command = EBotCommand::Idle;
    FString DropId;
    FString HoldId;
    FVector TargetPosition = FVector::ZeroVector;
    // The world must release the drop claim and the hold reservation before the next tick.
    bool bAbandoned = false;
    bool bStarted = false;
};

class BTBRUNTIME_API FCollectionMission
{
public:
    explicit FCollectionMission(const FCollectionBotConfig& InConfig = {});

    void Tick(const FCollectionMissionInput& Input, FCollectionMissionOutput& OutOutput);
    // Called after the world delivered the carried packet into the destination hold.
    void NotifyDelivered(double TimeSeconds);
    void Reset();

    bool HasTarget() const { return !TargetDropId.IsEmpty(); }
    bool NeedsSnapshot(double TimeSeconds) const { return HasTarget() || TimeSeconds >= NextScanAt; }
    const FString& GetTargetDropId() const { return TargetDropId; }
    const FString& GetDestinationHoldId() const { return DestinationHoldId; }
    double GetMissionStartTime() const { return MissionStartedAt; }
    const FCollectionBotConfig& GetConfig() const { return Config; }

private:
    bool IsMissionInvalid(const FCollectionMissionInput& Input, const FBotLootView& Loot,
        const FBotHoldView& Hold) const;
    void FindTarget(const FCollectionMissionInput& Input);

    FCollectionBotConfig Config;
    FString TargetDropId;
    FString DestinationHoldId;
    double MissionStartedAt = 0.0;
    double NextScanAt = 0.0;
};
}
