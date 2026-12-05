// A salvage collection drone that executes the pure collection mission with the source navigation policy.
#pragma once

#include "Bots/BotNavigation.h"
#include "Bots/CollectionMission.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BTBCollectionBot.generated.h"

class UBTBSalvageSession;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBCollectionBot : public AActor
{
    GENERATED_BODY()

public:
    ABTBCollectionBot();
    virtual void Tick(float DeltaSeconds) override;

    void Initialize(UBTBSalvageSession* InSalvage, AActor* InHome, const FVector& InHomeOffsetLocal,
        const BTB::Bots::FCollectionBotConfig& InConfig, const FString& InBotId);

    const FString& GetBotId() const { return BotId; }
    bool IsDocked() const { return bDocked; }
    int32 GetDeliveries() const { return Deliveries; }
    const BTB::Bots::FCollectionMission& GetMission() const { return Mission; }

private:
    void NavigateTo(const FVector& TargetPosition, float DeltaSeconds);
    void DockTo(const FVector& HomePosition, const FQuat& HomeRotation, float DeltaSeconds);

    UPROPERTY(VisibleAnywhere, Category = "Bot")
    TObjectPtr<UStaticMeshComponent> Mesh;

    TWeakObjectPtr<UBTBSalvageSession> Salvage;
    TWeakObjectPtr<AActor> Home;
    FVector HomeOffsetLocal = FVector::ZeroVector;
    FString BotId;
    BTB::Bots::FCollectionMission Mission;
    BTB::Bots::FDockingStep Docking;
    FVector Velocity = FVector::ZeroVector;
    bool bDocked = true;
    int32 Deliveries = 0;
};
