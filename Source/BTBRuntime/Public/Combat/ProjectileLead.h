// Computes an aim point for a constant-speed gameplay projectile in the muzzle's moving frame.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Combat
{
// All positions and speeds use centimeters and seconds. Returns direct aim when no shot can arrive.
BTBRUNTIME_API FVector ResolveProjectileAim(const FVector& Muzzle, const FVector& Target,
    const FVector& MuzzleVelocity, const FVector& TargetVelocity, double Speed, double Lifetime, double Range);
}
