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
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;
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
    bool HasCollectorHome(const FString& BotId) const;
    void RetireCollector(ABTBCollectionBot& Bot);
    bool AreBotsIdle() const;
    // Return deadline recovery preserves stored cargo and releases undelivered loot in the world.
    void FinishRecovery();
    void ResumeCollection() { bCollectionActive = true; }
    bool IsCollectionActive() const { return bCollectionActive; }
    void BuildBotMissionViews(const FString& BotId, TArray<BTB::Bots::FBotLootView>& OutLoot,
        TArray<BTB::Bots::FBotHoldView>& OutHolds) const;
    bool TryClaimLoot(const FString& DropId, const FString& HoldId, const FString& BotId);
    void ReleaseBotClaims(const FString& BotId);
    void CarryLoot(const FString& DropId, AActor* Collector);
    int32 DeliverBotCargo(const FString& DropId, const FString& HoldId);
    TArray<BTB::Salvage::FCargoOwnerRecord> CaptureReturnRecords() const;
    // One surface gauge and power lamp per bound hold. The gauge shows normalized fill by kind.
    int32 GetCargoVisualCount() const { return Visuals.Num(); }
    bool TryGetCargoVisual(const FString& PartId, float& OutFill, bool& bOutPowered) const;
    // Graybox special-part markers inside the hold; count follows the stored special items.
    bool TryGetCargoSpecialCount(const FString& PartId, int32& OutCount) const;

private:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    void ConvertModule(const FString& ResourcePath, const FVector& Position);
    void ReleaseCarrierHold(int32 PartIndex, const FString& ResourcePath, const FVector& Position);
    void TrackFragment(ABTBFragment& Fragment, TConstArrayView<int32> Parts,
        const BTB::Design::FDesignDocument& Design);
    void ApplyPower();
    void CreateCargoVisuals(ABTBVehicle& Vehicle);
    void UpdateCargoVisuals();
    void DestroyCargoVisuals();
    ABTBLootDrop* FindLootDrop(const FString& DropId) const;
    static int32 FindPowerNode(const ABTBVehicle& Vehicle, int32 PartIndex);
    bool HasBotPowerSupply(const FString& BotId) const;
    void SpawnMissingCollectors();
    void RemoveLostCollectors(int32 PartIndex, const FString& Path, const FVector& Position);

    struct FHoldBinding
    {
        FString PartId;
        TUniquePtr<BTB::Salvage::FCargoHold> Hold;
        FVector LocalOffset = FVector::ZeroVector;
        int32 PartIndex = INDEX_NONE;
    };

    struct FHoldVisual
    {
        FString PartId;
        int32 PartIndex = INDEX_NONE;
        TWeakObjectPtr<UStaticMeshComponent> Gauge;
        TWeakObjectPtr<UStaticMeshComponent> Lamp;
        TWeakObjectPtr<UInstancedStaticMeshComponent> CoinStacks;
        TArray<TWeakObjectPtr<UStaticMeshComponent>> Contents;
        TWeakObjectPtr<UMaterialInstanceDynamic> GaugeMaterial;
        TWeakObjectPtr<UMaterialInstanceDynamic> LampMaterial;
        int32 LastRevision = -1;
        int32 LastSpecialCount = -1;
        bool bLastPowered = false;
        float LastFill = -1.0f;
    };

    // Graybox status lamp material; the same asset drives the vehicle's condition lenses.
    UPROPERTY(EditAnywhere, Category = "Salvage|Visual")
    TSoftObjectPtr<UMaterialInterface> CargoStatusMaterial = TSoftObjectPtr<UMaterialInterface>(
        FSoftObjectPath(TEXT("/Game/BTB/Vehicles/FX/M_StatusLamp.M_StatusLamp")));

    UPROPERTY()
    TArray<TObjectPtr<ABTBLootDrop>> Drops;

    UPROPERTY()
    TArray<TObjectPtr<ABTBCollectionBot>> Bots;

    TWeakObjectPtr<ABTBVehicle> Carrier;
    TArray<FHoldBinding> Holds;
    TArray<FHoldVisual> Visuals;
    TMap<FString, int32> BotParts;
    FString OwnerId = TEXT("salvage-carrier");
    float AttractRangeCm = 10000.0f;
    TArray<TWeakObjectPtr<ABTBFragment>> Fragments;
    BTB::Salvage::FSalvageSettings Settings = BTB::Salvage::FSalvageSettings::FromUnityDefaults();
    FRandomStream Random;
    int32 DropSerial = 0;
    bool bCollectionActive = true;
};
