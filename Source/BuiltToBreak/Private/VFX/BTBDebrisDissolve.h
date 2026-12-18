// Retires existing wreck geometry without duplicating meshes; gameplay collision stops immediately.
#pragma once

#include "Components/ActorComponent.h"
#include "BTBDebrisDissolve.generated.h"

class UMaterialInstanceDynamic;

UCLASS()
class UBTBDebrisDissolve : public UActorComponent
{
    GENERATED_BODY()

public:
    UBTBDebrisDissolve();
    static void Retire(AActor& Debris);
    static void Schedule(AActor& Debris, float Delay);
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick) override;
    bool IsDissolving() const { return bDissolving; }

private:
    void BeginDissolve();
    FTimerHandle Expiry;
    float Remaining = 0.0f;
    float Duration = 0.8f;
    bool bDissolving = false;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> Material;
};
