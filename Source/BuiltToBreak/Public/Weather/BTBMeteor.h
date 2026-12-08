// One authored meteor from FWeatherDirector. Physics and lifetime live here; scheduling lives in the director.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BTBMeteor.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
namespace BTB::Weather
{
struct FMeteorSpawn;
}

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBMeteor : public AActor
{
    GENERATED_BODY()

public:
    ABTBMeteor();
    void Initialize(const BTB::Weather::FMeteorSpawn& Spawn, float LifetimeSeconds);
    bool HasImpacted() const { return bImpacted; }

private:
    UFUNCTION()
    void HandleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
        FVector NormalImpulse, const FHitResult& Hit);

    UPROPERTY(VisibleAnywhere, Category = "Weather")
    TObjectPtr<UStaticMeshComponent> Mesh;

    UPROPERTY(VisibleAnywhere, Category = "Weather")
    TObjectPtr<UPointLightComponent> FlightGlow;

    bool bImpacted = false;
};
