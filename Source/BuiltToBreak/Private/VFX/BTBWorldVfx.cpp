// Presents configured effects on the game thread. World-owned shots survive shooter removal.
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
#include "TimerManager.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBLaserEffects.h"

namespace
{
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
        SpawnBurst(Profile->LaserMuzzle, Start, (End - Start).Rotation(), &Color);
        GetWorld()->GetSubsystem<UBTBLaserEffects>()->Play(Start, End, Color, Hit, Shooter, Mount);
    }
}

UStaticMeshComponent* UBTBWorldVfx::StartShell(const FVector& Position, const FVector& Direction,
    FLinearColor Color) const
{
    if (!Profile)
    {
        return nullptr;
    }
    SpawnBurst(Profile->CannonMuzzle, Position, Direction.Rotation(), &Color);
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
