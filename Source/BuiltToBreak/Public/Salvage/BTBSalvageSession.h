// Owns exploration drops and converts each lost enemy module at its final wreck position.
#pragma once

#include "Components/ActorComponent.h"
#include "Salvage/WreckSalvage.h"
#include "BTBSalvageSession.generated.h"

class ABTBFragment;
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
    const TArray<TObjectPtr<ABTBLootDrop>>& GetDrops() const { return Drops; }

private:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    void ConvertModule(const FString& ResourcePath, const FVector& Position);
    void TrackFragment(ABTBFragment& Fragment, TConstArrayView<int32> Parts,
        const BTB::Design::FDesignDocument& Design);

    UPROPERTY()
    TArray<TObjectPtr<ABTBLootDrop>> Drops;

    TArray<TWeakObjectPtr<ABTBFragment>> Fragments;
    BTB::Salvage::FSalvageSettings Settings = BTB::Salvage::FSalvageSettings::FromUnityDefaults();
    FRandomStream Random;
    int32 DropSerial = 0;
};
