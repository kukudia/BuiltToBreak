// A salvage collection drone that executes the pure collection mission with the source navigation policy.
#pragma once

#include "Bots/BotNavigation.h"
#include "Bots/CollectionMission.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BTBCollectionBot.generated.h"

class UBTBSalvageSession;
class UStaticMeshComponent;
class UBTBBotFlightBody;

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBCollectionBot : public AActor
{
    GENERATED_BODY()

public:
    ABTBCollectionBot();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    void Initialize(UBTBSalvageSession* InSalvage, AActor* InHome, const FVector& InHomeOffsetLocal,
        const BTB::Bots::FCollectionBotConfig& InConfig, const FString& InBotId,
        const FQuat& InDockRotation = FQuat::Identity);

    const FString& GetBotId() const { return BotId; }
    bool IsDocked() const { return bDocked; }
    int32 GetDeliveries() const { return Deliveries; }
    const BTB::Bots::FCollectionMission& GetMission() const { return Mission; }
    void RecoverAtDock();

private:
    void ReturnToDock(const AActor& Carrier, const FTransform& Dock);

    UPROPERTY(VisibleAnywhere, Category = "Bot")
    TObjectPtr<UBTBBotFlightBody> Body;

    UPROPERTY(VisibleAnywhere, Category = "Bot")
    TObjectPtr<UStaticMeshComponent> Mesh;

    TWeakObjectPtr<UBTBSalvageSession> Salvage;
    TWeakObjectPtr<AActor> Home;
    FVector HomeOffsetLocal = FVector::ZeroVector;
    FQuat DockRotationLocal = FQuat::Identity;
    FString BotId;
    BTB::Bots::FCollectionMission Mission;
    bool bDocked = true;
    bool bOnFinalApproach = false;
    int32 Deliveries = 0;
};
