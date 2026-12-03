// Authored tornado: rotating funnel plus a simple wind force on the player hull.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BTBTornado.generated.h"

class UStaticMeshComponent;
namespace BTB::Weather
{
struct FTornadoSpawn;
}

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBTornado : public AActor
{
    GENERATED_BODY()

public:
    ABTBTornado();
    virtual void Tick(float DeltaSeconds) override;
    void Initialize(const BTB::Weather::FTornadoSpawn& Spawn);

    UPROPERTY(EditAnywhere, Category = "Weather")
    float WindRadiusCm = 4000.0f;

    UPROPERTY(EditAnywhere, Category = "Weather")
    float TangentialForceKgCmPerSec2 = 650000.0f;

    UPROPERTY(EditAnywhere, Category = "Weather")
    float UpdraftForceKgCmPerSec2 = 260000.0f;

private:
    UPROPERTY(VisibleAnywhere, Category = "Weather")
    TObjectPtr<UStaticMeshComponent> Funnel;

    float PhaseRad = 0.0f;
    float SpinRadPerSec = 2.4f;
};
