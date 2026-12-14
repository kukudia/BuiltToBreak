// Shared Chaos body for airborne bots. Mission actors supply targets and latch to their own moving docks.
#pragma once

#include "Components/SphereComponent.h"
#include "BTBBotFlightBody.generated.h"

class UStaticMeshComponent;

UCLASS()
class UBTBBotFlightBody : public USphereComponent
{
    GENERATED_BODY()

public:
    UBTBBotFlightBody();
    void Launch(const FVector& Velocity);
    void HoldAtDock(const FVector& Position, const FQuat& Rotation);
    void FlyTo(const FVector& Target, const FVector& ReferenceVelocity);
    bool ApproachDock(const FVector& Position, const FQuat& Rotation, const FVector& ReferenceVelocity);
    static FVector GetPointVelocity(const AActor& Host, const FVector& Point);
    static void ConfigureVisual(UStaticMeshComponent& Mesh);

private:
    void Steer(const FVector& Target, const FVector& ReferenceVelocity, const FQuat* DockRotation);

    UPROPERTY(EditDefaultsOnly, Category = "Flight", meta = (ClampMin = "1", Units = "cm/s^2"))
    float MaxAcceleration = 9600.f;

    UPROPERTY(EditDefaultsOnly, Category = "Flight", meta = (ClampMin = "1", Units = "cm/s"))
    float CruiseSpeedCmPerSec = 7200.f;

    UPROPERTY(EditDefaultsOnly, Category = "Flight", meta = (ClampMin = "0.05", Units = "s"))
    float VelocityResponseSeconds = 0.14f;

    UPROPERTY(EditDefaultsOnly, Category = "Flight", meta = (ClampMin = "0.1"))
    float MaxTurnRateRadPerSec = 5.f;
};
