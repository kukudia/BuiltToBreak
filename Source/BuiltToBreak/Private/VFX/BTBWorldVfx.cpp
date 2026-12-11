// Presents configured effects on the game thread. World-owned shots survive shooter removal.
#include "VFX/BTBWorldVfx.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "VFX/BTBVfxProfile.h"

namespace
{
void DestroyAfter(UActorComponent& Component, float Seconds)
{
    FTimerHandle Expiry;
    Component.GetWorld()->GetTimerManager().SetTimer(Expiry, FTimerDelegate::CreateWeakLambda(
        &Component, [Effect = &Component]() { Effect->DestroyComponent(); }), Seconds, false);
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

UNiagaraComponent* UBTBWorldVfx::SpawnBurst(const FBTBVfxBurst& Effect, const FVector& Position,
    const FRotator& Rotation, const FLinearColor* Color, float MaxSeconds) const
{
    if (!Effect.System || !FApp::CanEverRender())
    {
        return nullptr;
    }
    // Capped effects own their component so the timer cannot destroy a recycled instance.
    auto* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Effect.System, Position, Rotation,
        FVector(Effect.Scale), true, false, MaxSeconds > 0.0f ? ENCPoolMethod::None : ENCPoolMethod::AutoRelease);
    if (Component)
    {
        if (Color)
        {
            Component->SetVariableLinearColor(TEXT("User.Color01"), *Color);
            Component->SetVariableLinearColor(TEXT("User.Color02"), *Color);
        }
        Component->Activate();
        if (MaxSeconds > 0.0f)
        {
            DestroyAfter(*Component, MaxSeconds);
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

void UBTBWorldVfx::PlayLaser(const FVector& Start, const FVector& End, FLinearColor Color) const
{
    if (!Profile)
    {
        return;
    }
    SpawnBurst(Profile->LaserMuzzle, Start, (End - Start).Rotation(), &Color);
    if (auto* Beam = CreateBeam(*GetWorld()->GetWorldSettings(), Color))
    {
        PositionBeam(*Beam, Start, End, Profile->LaserWidth);
        DestroyAfter(*Beam, FMath::Max(0.01f, Profile->LaserLifetime));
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
