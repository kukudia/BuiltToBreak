// Shared fixed-emplacement defense profile for Building and Base structures.
#pragma once

#include "CoreMinimal.h"
#include "Sim/TurretFire.h"

class AActor;
class ABTBVehicle;
struct FBTBEmplacementShot;

namespace BTB::Defense
{
// Structures reuse the vehicle FBTBTurretWeapon laser semantics (immediate hit, 12 damage per volley,
// efficiency-scaled damage) while keeping the fixed-defense envelope from the original emplacement code:
// 65 m range and a 0.5 s volley interval. Attackers orbit a base at 70 m, so the vehicle laser's 45 m
// range would leave deployed bases unable to return fire; the 0.5 s battery cadence is what the service
// tick has always used. Both Building and Base share this single profile through ABTBStructureActor.
inline constexpr float StructureLaserRangeCm = 6500.0f;
inline constexpr float StructureLaserDamage = 12.0f;
inline constexpr float StructureLaserIntervalSeconds = 0.5f;
// The fixed muzzle sits this far above the turret module's collision top, so the trace and beam
// never start inside the turret block (the previous origin was module centre + 65 cm).
inline constexpr float StructureMuzzleClearanceCm = 15.0f;

// Same faction colors as vehicle turrets (exploration guards/player and siege attackers/defenders).
FLinearColor StructureLaserColor(bool bFriendly);

// Stable, non-negative base for one structure's emplacement laser slot keys. Each key is base + ordinal.
// Keys identify a fixed emplacement to the shared laser pool; they do not affect damage or targeting.
int32 AllocateStructureKeyBase();

// Deterministic phase in [0, Interval) for one emplacement out of Count. Spreading a battery over the
// whole interval keeps per-frame line traces and simultaneous lasers bounded without changing per-turret DPS.
double EmplacementPhase(int32 Ordinal, int32 Count, double Interval);

// Traces from the mounted muzzle to the first hostile in range and line of sight, presents the same
// laser as a vehicle turret (real FHitResult so the beam tracks the target surface) and applies the
// turret impact damage. The firing structure never occludes its own emplacements, matching
// FTurretFire, which ignores the shooter vehicle; this keeps steep upward/downward deck shots clear.
bool FireStructureEmplacement(const AActor& Structure, const FVector& Muzzle, double Now, float Efficiency,
    TConstArrayView<ABTBVehicle*> Hostiles, const FBTBTurretWeapon& Weapon, FLinearColor Color, int32 SlotKey,
    FBTBEmplacementShot& OutShot);
}
