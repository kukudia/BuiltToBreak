// A stage owns its in-flight shells and supplies the rules for resolving an impact.
#pragma once

#include "CoreMinimal.h"
#include "TurretFire.generated.h"

class ABTBVehicle;
class UStaticMeshComponent;

USTRUCT(BlueprintType)
struct FBTBTurretWeapon
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Weapon", meta=(ClampMin="1", Units="cm"))
    float RangeCm = 4500;

    UPROPERTY(EditAnywhere, Category="Weapon", meta=(ClampMin="0"))
    float Damage = 12;

    UPROPERTY(EditAnywhere, Category="Weapon", meta=(ClampMin="0.01", Units="s"))
    float Interval = 0.45f;
};

USTRUCT(BlueprintType)
struct FBTBTurretShellWeapon : public FBTBTurretWeapon
{
    GENERATED_BODY()

    FBTBTurretShellWeapon() { Interval = 0.6f; }

    UPROPERTY(EditAnywhere, Category="Weapon", meta=(ClampMin="1", Units="cm/s"))
    float SpeedCmPerSecond = 4200;

    UPROPERTY(EditAnywhere, Category="Weapon", meta=(ClampMin="0.01", Units="s"))
    float Lifetime = 2;

    UPROPERTY(EditAnywhere, Category="Weapon", meta=(ClampMin="0.1", Units="cm"))
    float RadiusCm = 3.5f;

    UPROPERTY(EditAnywhere, Category="Weapon", meta=(ClampMin="0"))
    float ImpulseNs = 10;
};

namespace BTB::Combat
{
using FTurretImpact = TFunction<void(const FHitResult&, float Damage, const FVector& Impulse)>;

class FTurretFire
{
public:
    bool Fire(ABTBVehicle& Shooter, int32 Mount, double Now, FLinearColor Color, FTurretImpact OnImpact);
    void Tick(UWorld& World, double Now);
    void Reset();

private:
    struct FShell
    {
        TWeakObjectPtr<AActor> Shooter;
        FVector Position;
        FVector Direction;
        double Speed;
        double LastUpdate;
        double ExpiresAt;
        double RemainingRange;
        float Radius;
        float Damage;
        float Impulse;
        TWeakObjectPtr<UStaticMeshComponent> Tracer;
        FTurretImpact OnImpact;
    };

    TArray<FShell> Shells;
};
}
