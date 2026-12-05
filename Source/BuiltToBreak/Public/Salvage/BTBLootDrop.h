// One salvage packet in the siege world. The stage owns attraction, delivery and lifetime; this actor only
// presents the packet and tracks claim/carry state.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Salvage/Cargo.h"
#include "BTBLootDrop.generated.h"

class ABTBCollectionBot;
class ABTBSiegeStage;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBLootDrop : public AActor
{
    GENERATED_BODY()

public:
    ABTBLootDrop();
    virtual void Tick(float DeltaSeconds) override;

    void Initialize(const BTB::Salvage::FCargoItem& InItem, ABTBSiegeStage* InStage, const FVector& InPosition,
        int32 InIndex);
    const BTB::Salvage::FCargoItem& GetItem() const { return Item; }
    const FString& GetLabel() const { return Label; }
    FLinearColor GetBeaconColor() const;
    float GetBeaconFlash() const;
    void StopScatter() { ScatterRemaining = 0.0f; }
    const FString& GetDropId() const { return DropId; }
    bool IsConsumed() const { return bConsumed; }
    bool IsCarried() const { return bCarried; }
    bool IsClaimedBy(const FString& BotId) const { return bCarried || ClaimedBy == BotId; }
    bool IsAvailable() const { return !bConsumed && !bCarried && ClaimedBy.IsEmpty(); }

    // Claims are the drop-side half of a hold reservation; the stage performs both or neither.
    bool Claim(const FString& BotId, const FString& HoldId);
    void ReleaseClaim();
    void Carry(AActor* CarrierActor);
    void Consume();
    void DeliverPartial(int32 RemainingAmount);

private:
    void RefreshLabel();

    UPROPERTY(VisibleAnywhere, Category = "Loot")
    TObjectPtr<UStaticMeshComponent> Mesh;

    BTB::Salvage::FCargoItem Item;
    TWeakObjectPtr<ABTBSiegeStage> Stage;
    TWeakObjectPtr<AActor> Carrier;
    FString DropId;
    FString Label;
    FVector ScatterVelocity = FVector::ZeroVector;
    float ScatterRemaining = 0.0f;
    double SpawnedAt = 0.0;
    FString ClaimedBy;
    FString DestinationHoldId;
    float VisualPhase = 0.0f;
    bool bCarried = false;
    bool bConsumed = false;
};
