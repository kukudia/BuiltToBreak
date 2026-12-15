// Resolves fixed emplacement volleys through the shared vehicle laser presentation and damage path.
#include "Siege/BTBStructureEmplacements.h"

#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Siege/BTBStructureActor.h"
#include "Sim/BTBVehicle.h"
#include "VFX/BTBWorldVfx.h"

#include <atomic>

namespace BTB::Defense
{
FLinearColor StructureLaserColor(bool bFriendly)
{
    return bFriendly ? FLinearColor(0.1f, 0.85f, 1.0f) : FLinearColor(1.0f, 0.32f, 0.1f);
}

int32 AllocateStructureKeyBase()
{
    static std::atomic<uint32> NextSerial{ 0 };
    // 2048 laser slots per structure; wrapping only after 65,536 structures keeps live structures
    // disjoint while the largest key stays comfortably inside a positive int32.
    const uint32 Serial = NextSerial.fetch_add(1, std::memory_order_relaxed) & 0xFFFFu;
    return static_cast<int32>(Serial * 2048u);
}

double EmplacementPhase(int32 Ordinal, int32 Count, double Interval)
{
    if (Ordinal <= 0 || Count <= 1 || Interval <= 0.0)
    {
        return 0.0;
    }
    return Interval * (static_cast<double>(Ordinal) / static_cast<double>(Count));
}

bool FireStructureEmplacement(const AActor& Structure, const FVector& Muzzle, double Now, float Efficiency,
    TConstArrayView<ABTBVehicle*> Hostiles, const FBTBTurretWeapon& Weapon, FLinearColor Color, int32 SlotKey,
    FBTBEmplacementShot& OutShot)
{
    UWorld* World = Structure.GetWorld();
    if (!World || Efficiency <= 0.0f || !FMath::IsFinite(Efficiency) || Hostiles.IsEmpty())
    {
        return false;
    }
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_StructureEmplacementLaser);
    const double RangeSquared = FMath::Square(FMath::Max(1.0f, Weapon.RangeCm));
    const float Damage = FMath::Max(0.0f, Weapon.Damage) * Efficiency;
    // Same targeting contract as FTurretFire: trace from the mounted muzzle to the hostile cockpit
    // and ignore the shooter itself so its own modules neither capture the ray nor block deck shots.
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBStructureEmplacement), false, &Structure);
    for (ABTBVehicle* Ship : Hostiles)
    {
        if (!IsValid(Ship) || Ship->IsCockpitDestroyed() ||
            FVector::DistSquared(Muzzle, Ship->GetActorLocation()) > RangeSquared)
        {
            continue;
        }
        FHitResult Hit;
        if (!World->LineTraceSingleByChannel(Hit, Muzzle, Ship->GetCockpitLocation(), ECC_Visibility, Query) ||
            Hit.GetActor() != Ship)
        {
            continue;
        }
        // Present the beam before damage can destroy or fracture the surface it tracks.
        if (UBTBWorldVfx* Vfx = World->GetSubsystem<UBTBWorldVfx>())
        {
            Vfx->PlayLaser(Muzzle, Hit.ImpactPoint, Color, &Hit, nullptr, SlotKey);
        }
        Ship->ApplyTurretImpact(Hit.ImpactPoint, Damage, Now, FVector::ZeroVector);
        OutShot.Muzzle = Muzzle;
        OutShot.ImpactPoint = Hit.ImpactPoint;
        OutShot.Color = Color;
        OutShot.Damage = Damage;
        OutShot.Target = Ship;
        return true;
    }
    return false;
}
}
