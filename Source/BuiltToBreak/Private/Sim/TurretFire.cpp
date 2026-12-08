// Resolves laser hits immediately and sweeps ballistic shells as the stage advances.
#include "Sim/TurretFire.h"

#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"

namespace BTB::Combat
{
namespace
{
void DrawShot(UWorld& World, const FVector& Start, const FVector& End, FLinearColor Color,
    float Lifetime, float Thickness)
{
    const auto Type = Lifetime > 0 ? UWorld::ELineBatcherType::WorldPersistent : UWorld::ELineBatcherType::World;
    if (auto* Lines = World.GetLineBatcher(Type))
    {
        Lines->DrawLine(Start, End, Color, SDPG_World, Thickness, Lifetime);
    }
}
}

bool FTurretFire::Fire(ABTBVehicle& Shooter, int32 Mount, double Now, FLinearColor Color, FTurretImpact OnImpact)
{
    if (!Shooter.IsTurretVolleyReady(Mount, Now))
    {
        return false;
    }
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_TurretVolley);
    Presentation::FTurretMuzzlePoses Muzzles;
    if (!Shooter.TryGetTurretMuzzles(Mount, Muzzles))
    {
        return false;
    }
    const float Efficiency = Shooter.BeginTurretVolley(Mount, Now);
    if (Efficiency <= 0)
    {
        return false;
    }

    UWorld& World = *Shooter.GetWorld();
    const FBTBTurretWeapon& Weapon = Shooter.GetTurretWeapon(Mount);
    const double Range = FMath::Max(1.0f, Weapon.RangeCm);
    const float Damage = Weapon.Damage * Efficiency;
    if (const auto* Shell = Shooter.GetTurretShellWeapon(Mount))
    {
        for (const FTransform& Muzzle : Muzzles)
        {
            const FVector Start = Muzzle.GetLocation();
            const FVector Velocity = Shooter.GetHull()->GetPhysicsLinearVelocityAtPoint(Start) +
                Muzzle.GetUnitAxis(EAxis::X) * Shell->SpeedCmPerSecond;
            const double Speed = Velocity.Size();
            Shells.Add({&Shooter, Start, Speed > UE_SMALL_NUMBER ? Velocity / Speed : FVector::ZeroVector,
                Speed, Now, Now + Shell->Lifetime, Range, Shell->RadiusCm,
                Damage, Shell->ImpulseNs * Efficiency * 100.0f, Color, OnImpact});
        }
        return true;
    }

    const FVector Start = Muzzles[0].GetLocation();
    const FVector End = Start + Muzzles[0].GetUnitAxis(EAxis::X) * Range;
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBTurretLaser), false, &Shooter);
    const bool bHit = World.LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Query);
    DrawShot(World, Start, bHit ? Hit.ImpactPoint : End, Color, 0.2f, 3);
    if (bHit)
    {
        OnImpact(Hit, Damage, FVector::ZeroVector);
    }
    return true;
}

void FTurretFire::Tick(UWorld& World, double Now)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_TurretShells);
    // Preserve volley order when two barrels hit in the same update.
    int32 Retained = 0;
    for (int32 Index = 0; Index < Shells.Num(); ++Index)
    {
        FShell& Shell = Shells[Index];
        const double StepSeconds = FMath::Max(0.0, FMath::Min(Now, Shell.ExpiresAt) - Shell.LastUpdate);
        if (StepSeconds > 0)
        {
            const double Distance = FMath::Min(Shell.RemainingRange, Shell.Speed * StepSeconds);
            const FVector End = Shell.Position + Shell.Direction * Distance;
            FHitResult Hit;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBTurretShell), false, Shell.Shooter.Get());
            Query.bFindInitialOverlaps = true;
            if (World.SweepSingleByChannel(Hit, Shell.Position, End, FQuat::Identity, ECC_Visibility,
                FCollisionShape::MakeSphere(Shell.Radius), Query))
            {
                Shell.OnImpact(Hit, Shell.Damage, Shell.Direction * Shell.Impulse);
                continue;
            }
            Shell.Position = End;
            Shell.RemainingRange -= Distance;
            Shell.LastUpdate = Now;
            DrawShot(World, End - Shell.Direction * 12.0, End, Shell.Color, 0.0f, 4);
        }
        if (Now < Shell.ExpiresAt && Shell.RemainingRange > UE_KINDA_SMALL_NUMBER)
        {
            if (Retained != Index)
            {
                Shells[Retained] = MoveTemp(Shell);
            }
            ++Retained;
        }
    }
    Shells.SetNum(Retained, EAllowShrinking::No);
}
}
