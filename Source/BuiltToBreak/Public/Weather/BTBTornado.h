// Moves the tornado along its event path and applies wind to nearby simulated bodies.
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

    UPROPERTY(EditAnywhere, Category = "Weather", meta = (ClampMin = "100", Units = "cm"))
    float WindRadiusCm = 4500.0f;

    UPROPERTY(EditAnywhere, Category = "Weather", meta = (ClampMin = "100", Units = "cm"))
    float WindHeightCm = 11000.0f;

    UPROPERTY(EditAnywhere, Category = "Weather", meta = (ClampMin = "0", Units = "cm/s"))
    float TravelSpeedCmPerSec = 500.0f;

private:
    UPROPERTY(VisibleAnywhere, Category = "Weather")
    TObjectPtr<UStaticMeshComponent> Funnel;

    FVector TravelDirection = FVector::ZeroVector;
    FVector PathCenterCm = FVector::ZeroVector;
    FVector2D PathRadiusCm = FVector2D::ZeroVector;
    float PathAngleRad = 0.0f;
    float SpinRadPerSec = 2.4f;
};
