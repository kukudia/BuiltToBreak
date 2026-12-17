// Presents configured effects on the game thread. World-owned shots and muzzle bursts survive shooter
// removal; muzzle bursts follow the live firing muzzle while they are visible.
#include "VFX/BTBWorldVfx.h"

#include "Components/StaticMeshComponent.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Siege/BTBSiegeGameMode.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "TimerManager.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBLaserEffects.h"

namespace
{
// Muzzle systems normally complete much sooner; the cap bounds systems that never report completion.
constexpr float MuzzleBurstMaxSeconds = 2.0f;

// Keep exclusive ownership until expiry, even if the system completes early.
void FinishBurst(UNiagaraComponent& Effect)
{
    if (Effect.PoolingMethod == ENCPoolMethod::ManualRelease)
    {
        Effect.DeactivateImmediate();
        Effect.ReleaseToPool();
    }
    else if (Effect.PoolingMethod == ENCPoolMethod::None)
    {
        Effect.DestroyComponent();
    }
}
}

bool UBTBWorldVfx::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

void UBTBWorldVfx::PostInitialize()
{
    Super::PostInitialize();
    Profile = LoadObject<UBTBVfxProfile>(nullptr, UBTBVfxProfile::ObjectPath);
    InitializeBlockEffects();
}

TStatId UBTBWorldVfx::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UBTBWorldVfx, STATGROUP_Tickables);
}

void UBTBWorldVfx::Deinitialize()
{
    for (FBTBMuzzleBurst& Burst : MuzzleBursts)
    {
        if (IsValid(Burst.Effect))
        {
            FinishBurst(*Burst.Effect);
        }
    }
    MuzzleBursts.Reset();
    ReleaseBlockEffects();
    Super::Deinitialize();
}

const UNiagaraComponent* UBTBWorldVfx::GetMuzzleBurst(int32 Index) const
{
    return MuzzleBursts.IsValidIndex(Index) ? MuzzleBursts[Index].Effect.Get() : nullptr;
}

void UBTBWorldVfx::Tick(float DeltaTime)
{
    TickShards(DeltaTime);
    for (int32 Index = MuzzleBursts.Num() - 1; Index >= 0; --Index)
    {
        FBTBMuzzleBurst& Burst = MuzzleBursts[Index];
        Burst.Age += DeltaTime;
        auto* Effect = Burst.Effect.Get();
        // IsComplete turns true once Niagara finishes. The small age floor keeps a freshly activated
        // burst from being released before its first simulation step.
        const bool bFinished = Effect && Effect->IsComplete() && Burst.Age > 0.05f;
        if (!Effect || !Profile || !Profile->bShowMuzzleEffects || bFinished ||
            Burst.Age >= MuzzleBurstMaxSeconds)
        {
            if (IsValid(Effect))
            {
                FinishBurst(*Effect);
            }
            MuzzleBursts.RemoveAtSwap(Index);
            continue;
        }
        FTransform Pose = Burst.WorldPose;
        bool bTracked = false;
        if (auto* Shooter = Burst.Shooter.Get())
        {
            if (Burst.Mount != INDEX_NONE)
            {
                BTB::Presentation::FTurretMuzzlePoses Muzzles;
                if (Shooter->TryGetTurretMuzzles(Burst.Mount, Muzzles) && !Muzzles.IsEmpty())
                {
                    Pose = Muzzles[0];
                    bTracked = true;
                }
            }
            // Cockpit-origin shots and temporarily unresolvable mounts follow the hull-local spawn pose.
            if (!bTracked)
            {
                if (const auto* Hull = Shooter->GetHull())
                {
                    const FTransform HullPose = Hull->GetComponentTransform();
                    Pose = FTransform(HullPose.GetRotation() * Burst.LocalRotation,
                        HullPose.TransformPosition(Burst.LocalStart));
                    bTracked = true;
                }
            }
        }
        if (bTracked)
        {
            Burst.WorldPose = Pose;
        }
        if (!Effect->GetComponentLocation().Equals(Burst.WorldPose.GetLocation(), 0.01) ||
            !Effect->GetComponentQuat().Equals(Burst.WorldPose.GetRotation(), 0.001))
        {
            Effect->SetWorldLocationAndRotation(Burst.WorldPose.GetLocation(), Burst.WorldPose.GetRotation());
        }
    }
}

void UBTBWorldVfx::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (InWorld.GetAuthGameMode<ABTBWorldGameMode>() || InWorld.GetAuthGameMode<ABTBSiegeGameMode>())
    {
        WarmExplosions();
    }
}

void UBTBWorldVfx::WarmExplosions()
{
    if (bWarmedExplosions || !Profile || !FApp::CanEverRender() || GetWorld()->IsNetMode(NM_DedicatedServer))
    {
        return;
    }
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_WarmExplosions);
    bWarmedExplosions = true;
    // Resolve first activation during loading. Stop before the first simulation/render tick.
    const auto Prime = [this](UNiagaraSystem* System)
    {
        if (System)
        {
            if (auto* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System,
                FVector::ZeroVector, FRotator::ZeroRotator, FVector::OneVector, false, false,
                ENCPoolMethod::ManualRelease, false))
            {
                Component->Activate();
                FinishBurst(*Component);
            }
        }
    };
    Prime(Profile->CockpitExplosion.System);
    if (Profile->LocalExplosion.System != Profile->CockpitExplosion.System)
    {
        Prime(Profile->LocalExplosion.System);
    }
}

UNiagaraComponent* UBTBWorldVfx::SpawnBurst(const FBTBVfxBurst& Effect, const FVector& Position,
    const FRotator& Rotation, const FLinearColor* Color, float MaxSeconds) const
{
    if (!Effect.System || !FApp::CanEverRender())
    {
        return nullptr;
    }
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_SpawnBurst);
    const bool bCapped = MaxSeconds > 0.f;
    auto* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Effect.System, Position, Rotation,
        FVector(Effect.Scale), !bCapped, false, bCapped ? ENCPoolMethod::ManualRelease : ENCPoolMethod::AutoRelease);
    if (Component)
    {
        if (Color)
        {
            Component->SetVariableLinearColor(TEXT("User.Color01"), *Color);
            Component->SetVariableLinearColor(TEXT("User.Color02"), *Color);
        }
        Component->Activate();
        if (bCapped)
        {
            FTimerHandle Expiry;
            GetWorld()->GetTimerManager().SetTimer(Expiry, FTimerDelegate::CreateWeakLambda(
                Component, [Component]() { FinishBurst(*Component); }), MaxSeconds, false);
        }
    }
    return Component;
}

UNiagaraComponent* UBTBWorldVfx::SpawnTrackedMuzzle(const FBTBVfxBurst& Effect, const FVector& Start,
    const FRotator& Rotation, const FLinearColor* Color, ABTBVehicle* Shooter, int32 Mount) const
{
    if (!Profile || !Profile->bShowMuzzleEffects || !Effect.System || !FApp::CanEverRender() ||
        GetWorld()->IsNetMode(NM_DedicatedServer))
    {
        return nullptr;
    }
    const int32 Budget = FMath::Clamp(Profile->MuzzleEffectBudget, 1, 256);
    while (MuzzleBursts.Num() >= Budget)
    {
        // Drop the oldest flash when a large volley exceeds the pool; the rest keep tracking.
        int32 Oldest = 0;
        for (int32 Index = 1; Index < MuzzleBursts.Num(); ++Index)
        {
            if (MuzzleBursts[Index].Age > MuzzleBursts[Oldest].Age)
            {
                Oldest = Index;
            }
        }
        if (IsValid(MuzzleBursts[Oldest].Effect))
        {
            FinishBurst(*MuzzleBursts[Oldest].Effect);
        }
        MuzzleBursts.RemoveAtSwap(Oldest);
    }
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_SpawnMuzzle);
    auto* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Effect.System, Start, Rotation,
        FVector(Effect.Scale), false, false, ENCPoolMethod::ManualRelease, false);
    if (!Component)
    {
        return nullptr;
    }
    if (Color)
    {
        Component->SetVariableLinearColor(TEXT("User.Color01"), *Color);
        Component->SetVariableLinearColor(TEXT("User.Color02"), *Color);
    }
    Component->Activate();
    FBTBMuzzleBurst Burst;
    Burst.Effect = Component;
    Burst.Shooter = Shooter;
    Burst.Mount = Mount;
    Burst.WorldPose = FTransform(Rotation, Start);
    if (Shooter && Shooter->GetHull())
    {
        const FTransform HullPose = Shooter->GetHull()->GetComponentTransform();
        Burst.LocalStart = HullPose.InverseTransformPosition(Start);
        Burst.LocalRotation = HullPose.GetRotation().Inverse() * Rotation.Quaternion();
    }
    MuzzleBursts.Add(Burst);
    return Component;
}

UNiagaraComponent* UBTBWorldVfx::PlayExplosion(const FVector& Center, bool bCockpit) const
{
    return Profile ? SpawnBurst(bCockpit ? Profile->CockpitExplosion : Profile->LocalExplosion, Center,
        FRotator::ZeroRotator, nullptr, FMath::Max(0.1f,
            bCockpit ? Profile->CockpitExplosionMaxSeconds : Profile->LocalExplosionMaxSeconds)) : nullptr;
}

UStaticMeshComponent* UBTBWorldVfx::CreateBeam(AActor& Owner, FLinearColor Color) const
{
    if (!Profile || !Profile->BeamMesh || !FApp::CanEverRender() || GetWorld()->IsNetMode(NM_DedicatedServer))
    {
        return nullptr;
    }
    auto* Beam = NewObject<UStaticMeshComponent>(&Owner);
    Beam->SetStaticMesh(Profile->BeamMesh);
    Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Beam->SetCanEverAffectNavigation(false);
    Beam->SetCastShadow(false);
    if (auto* Material = Beam->CreateDynamicMaterialInstance(0))
    {
        Material->SetVectorParameterValue(TEXT("Tint"), Color);
    }
    Beam->RegisterComponent();
    return Beam;
}

void UBTBWorldVfx::PositionBeam(UStaticMeshComponent& Beam, const FVector& Start, const FVector& End, float Width)
{
    const FVector Delta = End - Start;
    Beam.SetWorldTransform(FTransform(Delta.Rotation(), Start,
        FVector(FMath::Max(1.0, Delta.Size()) / 100.0, Width / 100.0, Width / 100.0)));
}

void UBTBWorldVfx::PlayLaser(const FVector& Start, const FVector& End, FLinearColor Color,
    const FHitResult* Hit, ABTBVehicle* Shooter, int32 Mount) const
{
    if (Profile)
    {
        SpawnTrackedMuzzle(Profile->LaserMuzzle, Start, (End - Start).Rotation(), &Color, Shooter, Mount);
        if (auto* Effects = GetWorld()->GetSubsystem<UBTBLaserEffects>())
        {
            Effects->Play(Start, End, Color, Hit, Shooter, Mount);
        }
    }
}

UStaticMeshComponent* UBTBWorldVfx::StartShell(const FVector& Position, const FVector& Direction,
    FLinearColor Color, ABTBVehicle* Shooter, int32 Mount) const
{
    if (!Profile)
    {
        return nullptr;
    }
    SpawnTrackedMuzzle(Profile->CannonMuzzle, Position, Direction.Rotation(), &Color, Shooter, Mount);
    auto* Tracer = CreateBeam(*GetWorld()->GetWorldSettings(), Color);
    if (Tracer)
    {
        MoveShell(*Tracer, Position, Direction);
    }
    return Tracer;
}

void UBTBWorldVfx::MoveShell(UStaticMeshComponent& Tracer, const FVector& Position, const FVector& Direction) const
{
    PositionBeam(Tracer, Position - Direction * Profile->TracerLength, Position, Profile->TracerWidth);
}

UStaticMeshComponent* UBTBWorldVfx::StartRepair(AActor& Bot) const
{
    return Profile ? CreateBeam(Bot, Profile->RepairColor) : nullptr;
}

void UBTBWorldVfx::MoveRepair(UStaticMeshComponent& Beam, const FVector& Start, const FVector& End) const
{
    PositionBeam(Beam, Start, End, Profile->RepairBeamWidth);
}
