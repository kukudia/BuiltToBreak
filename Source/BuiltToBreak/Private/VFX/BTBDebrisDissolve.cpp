// Natural expiry and interwave cleanup share one bounded, world-owned material animation.
#include "VFX/BTBDebrisDissolve.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBWorldVfx.h"

UBTBDebrisDissolve::UBTBDebrisDissolve()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickInterval = 0.03f;
}

void UBTBDebrisDissolve::Schedule(AActor& Debris, float Delay)
{
    auto* Effect = Debris.FindComponentByClass<UBTBDebrisDissolve>();
    if (!Effect)
    {
        Effect = NewObject<UBTBDebrisDissolve>(&Debris);
        Debris.AddInstanceComponent(Effect);
        Effect->RegisterComponent();
    }
    if (!Effect->bDissolving)
    {
        // Sleep until retirement. Immediate repairs cancel the same timer.
        auto& Timers = Debris.GetWorldTimerManager();
        Timers.ClearTimer(Effect->Expiry);
        if (Delay > 0)
        {
            Timers.SetTimer(Effect->Expiry, Effect, &UBTBDebrisDissolve::BeginDissolve, Delay);
        }
        else
        {
            Effect->Expiry = Timers.SetTimerForNextTick(Effect, &UBTBDebrisDissolve::BeginDissolve);
        }
        Debris.SetLifeSpan(0.0f);
    }
}

void UBTBDebrisDissolve::Retire(AActor& Debris)
{
    Schedule(Debris, 0.0f);
    Debris.FindComponentByClass<UBTBDebrisDissolve>()->BeginDissolve();
}

void UBTBDebrisDissolve::BeginDissolve()
{
    if (bDissolving)
    {
        return;
    }
    GetWorld()->GetTimerManager().ClearTimer(Expiry);
    bDissolving = true;
    SetComponentTickEnabled(true);
    auto* Actor = GetOwner();
    const auto* Vfx = GetWorld()->GetSubsystem<UBTBWorldVfx>();
    const auto* Profile = Vfx ? Vfx->GetProfile() : nullptr;
    if (!FApp::CanEverRender() || !Profile || !Profile->DebrisDissolveMaterial)
    {
        Actor->Destroy();
        return;
    }
    Duration = FMath::Max(0.1f, Profile->DebrisDissolveSeconds);
    Remaining = Duration;
    Material = UMaterialInstanceDynamic::Create(Profile->DebrisDissolveMaterial, this);
    Material->SetScalarParameterValue(TEXT("Progress"), 0.0f);
    Material->SetVectorParameterValue(TEXT("Tint"), Profile->DebrisDissolveColor);
    Actor->SetActorEnableCollision(false);
    Actor->SetActorTickEnabled(false);
    TInlineComponentArray<UPrimitiveComponent*> Bodies(Actor);
    for (auto* Body : Bodies)
    {
        Body->SetSimulatePhysics(false);
        Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Body->SetCanEverAffectNavigation(false);
        if (auto* Mesh = Cast<UStaticMeshComponent>(Body); Mesh && Mesh->IsVisible())
        {
            for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
            {
                Mesh->SetMaterial(Slot, Material);
            }
            Mesh->SetCastShadow(false);
        }
    }
}

void UBTBDebrisDissolve::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick)
{
    Super::TickComponent(DeltaTime, TickType, Tick);
    if (!bDissolving)
    {
        return;
    }
    Remaining -= DeltaTime;
    if (Remaining <= 0.0f)
    {
        GetOwner()->Destroy();
        return;
    }
    Material->SetScalarParameterValue(TEXT("Progress"), 1.0f - Remaining / Duration);
}
