// Owns exploration drops and converts each lost enemy module at its final wreck position.
#pragma once

#include "Components/ActorComponent.h"
#include "Bots/CollectionMission.h"
#include "Salvage/CargoPersistence.h"
#include "Salvage/WreckSalvage.h"
#include "BTBSalvageSession.generated.h"

class ABTBFragment;
class ABTBCollectionBot;
class ABTBLootDrop;
class ABTBVehicle;
namespace BTB::Design
{
struct FDesignDocument;
}

UCLASS()
class BUILTTOBREAK_API UBTBSalvageSession : public UActorComponent
{
    GENERATED_BODY()

public:
    void Start(int32 Seed);
    void WatchEnemy(ABTBVehicle& Vehicle);
    void BindCarrier(ABTBVehicle& Vehicle, float InAttractRangeCm);
    void UnbindCarrier();
    bool HasStoredCargo() const;
    void RestoreRefittedHolds(const ABTBVehicle& Vehicle);
    void UpdateCollection(float DeltaSeconds);
    ABTBLootDrop* SpawnDrop(const BTB::Salvage::FCargoItem& Item, const FVector& Position);
    const TArray<TObjectPtr<ABTBLootDrop>>& GetDrops() const { return Drops; }
    ABTBVehicle* GetCarrier() const { return Carrier.Get(); }
    int32 GetHoldCount() const { return Holds.Num(); }
    int32 GetBotCount() const { return Bots.Num(); }
    int32 GetDropCount() const;
    int32 GetDeliveries() const;
    int32 CountRetainedCargo(BTB::Salvage::ECargoKind Kind) const;
    bool IsOwnerOperational() const;
    const FString& GetOwnerId() const { return OwnerId; }
    bool IsBotPowered(const FString& BotId) const;
    bool AreBotsIdle() const;
    void BuildBotMissionViews(const FString& BotId, TArray<BTB::Bots::FBotLootView>& OutLoot,
        TArray<BTB::Bots::FBotHoldView>& OutHolds) const;
    bool TryClaimLoot(const FString& DropId, const FString& HoldId, const FString& BotId);
    void ReleaseBotClaims(const FString& BotId);
    void CarryLoot(const FString& DropId, AActor* Collector);
    int32 DeliverBotCargo(const FString& DropId, const FString& HoldId);
    TArray<BTB::Salvage::FCargoOwnerRecord> CaptureReturnRecords() const;

private:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    void ConvertModule(const FString& ResourcePath, const FVector& Position);
    void ReleaseCarrierHold(int32 PartIndex, const FString& ResourcePath, const FVector& Position);
    void TrackFragment(ABTBFragment& Fragment, TConstArrayView<int32> Parts,
        const BTB::Design::FDesignDocument& Design);
    void ApplyPower();
    ABTBLootDrop* FindLootDrop(const FString& DropId) const;
    static int32 FindPowerNode(const ABTBVehicle& Vehicle, int32 PartIndex);

    struct FHoldBinding
    {
        FString PartId;
        TUniquePtr<BTB::Salvage::FCargoHold> Hold;
        FVector LocalOffset = FVector::ZeroVector;
        int32 PartIndex = INDEX_NONE;
    };

    UPROPERTY()
    TArray<TObjectPtr<ABTBLootDrop>> Drops;

    UPROPERTY()
    TArray<TObjectPtr<ABTBCollectionBot>> Bots;

    TWeakObjectPtr<ABTBVehicle> Carrier;
    TArray<FHoldBinding> Holds;
    TMap<FString, int32> BotParts;
    FString OwnerId = TEXT("salvage-carrier");
    float AttractRangeCm = 10000.0f;
    TArray<TWeakObjectPtr<ABTBFragment>> Fragments;
    BTB::Salvage::FSalvageSettings Settings = BTB::Salvage::FSalvageSettings::FromUnityDefaults();
    FRandomStream Random;
    int32 DropSerial = 0;
};
