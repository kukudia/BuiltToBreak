// Routes a world-space blast to the current mode's terrain and structures.
#pragma once

#include "CoreMinimal.h"

class AActor;
struct FDesignExplosionDefinition;

namespace BTB::Gameplay
{
void ApplyEnvironmentBlast(AActor& Source, const FVector& Origin, double Radius, double Damage,
    bool bPlayEffect = true, const FDesignExplosionDefinition* Explosion = nullptr);
}
