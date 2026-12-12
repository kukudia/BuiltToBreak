// Shares one instanced smoke batch across vehicle and structural debris; source destruction stops emission only.
#include "VFX/BTBDebrisSmoke.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBWorldVfx.h"

bool UBTBDebrisSmoke::DoesSupportWorldType(EWorldType::Type Type) const
{
    return Type == EWorldType::Game || Type == EWorldType::PIE || Type == EWorldType::GamePreview;
}

TStatId UBTBDebrisSmoke::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UBTBDebrisSmoke, STATGROUP_Tickables);
}

void UBTBDebrisSmoke::Attach(UPrimitiveComponent& Body, float Intensity)
{
    if (!FApp::CanEverRender() || GetWorld()->IsNetMode(NM_DedicatedServer))
    {
        return;
    }
    auto* Source = Sources.FindByPredicate([&Body](const FSource& Entry) { return Entry.Body == &Body; });
    if (!Source)
    {
        Source = &Sources.AddDefaulted_GetRef();
    }
    Source->Body = &Body;
    Source->LocalAnchor = Body.GetComponentTransform().InverseTransformPosition(Body.GetCenterOfMass());
    Source->Intensity = FMath::Clamp(Intensity, 0.25f, 1.5f);
    Source->SupportCheckIn = 0.0f;
}

void UBTBDebrisSmoke::Tick(float DeltaTime)
{
    const auto* Vfx = GetWorld()->GetSubsystem<UBTBWorldVfx>();
    const auto* Profile = Vfx ? Vfx->GetProfile() : nullptr;
    if (!Profile || !Profile->DebrisSmokeMesh || (Sources.IsEmpty() && Puffs.IsEmpty()))
    {
        return;
    }
    if (!Batch)
    {
        Batch = NewObject<UInstancedStaticMeshComponent>(GetWorld()->GetWorldSettings());
        Batch->SetStaticMesh(Profile->DebrisSmokeMesh);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetCastShadow(false);
        Batch->SetNumCustomDataFloats(1);
        Batch->RegisterComponent();
    }
    const float Lifetime = FMath::Max(0.1f, Profile->DebrisSmokeParticleLifetime);
    Puffs.RemoveAllSwap([Lifetime](const FPuff& Puff) { return Puff.Age >= Lifetime; });
    for (int32 Index = Sources.Num() - 1; Index >= 0; --Index)
    {
        auto& Source = Sources[Index];
        auto* Body = Source.Body.Get();
        if (!Body || !Body->IsSimulatingPhysics())
        {
            Sources.RemoveAtSwap(Index);
            continue;
        }
        Source.SupportCheckIn -= DeltaTime;
        if (Source.SupportCheckIn <= 0.0f)
        {
            Source.SupportCheckIn = 0.15f;
            FComponentQueryParams Query(SCENE_QUERY_STAT(BTBDebrisLanding), Body->GetOwner());
            // Query the actual compound collision, rather than its bounding box: an inclined/irregular
            // fragment can have a bounding corner below the floor while its real shape is airborne.
            const FVector Down(0, 0, -8);
            TArray<FHitResult> Contacts;
            GetWorld()->ComponentSweepMulti(Contacts, Body, Body->GetComponentLocation(),
                Body->GetComponentLocation() + Down, Body->GetComponentQuat(), Query);
            const bool bSupported = Contacts.ContainsByPredicate([](const FHitResult& Contact)
            {
                return Contact.bBlockingHit && Contact.ImpactNormal.Z > 0.5f;
            });
            // Ascending fragments may spawn touching their launch surface; do not treat that as landing.
            if (bSupported && Body->GetPhysicsLinearVelocity().Z <= 20.0f)
            {
                Sources.RemoveAtSwap(Index);
                continue;
            }
        }
        const FVector Anchor = Body->GetComponentTransform().TransformPosition(Source.LocalAnchor);
        const FVector Velocity = Body->GetPhysicsLinearVelocityAtPoint(Anchor);
        const float SpeedRatio = FMath::Clamp((static_cast<float>(Velocity.Size()) - Profile->DebrisSmokeMinimumSpeed) /
            FMath::Max(1.0f, Profile->DebrisSmokeFullSpeed - Profile->DebrisSmokeMinimumSpeed), 0.0f, 1.0f);
        // An apex is still airborne. Keep a readable minimum plume until actual ground support exists.
        const float Ratio = FMath::Max(SpeedRatio, 0.35f) * Source.Intensity;
        Source.Remainder += Ratio * Profile->DebrisSmokeRate * DeltaTime;
        const int32 Count = FMath::Min(FMath::FloorToInt(Source.Remainder),
            FMath::Max(0, Profile->DebrisSmokeParticleBudget - Puffs.Num()));
        Source.Remainder -= FMath::FloorToFloat(Source.Remainder);
        for (int32 PuffIndex = 0; PuffIndex < Count; ++PuffIndex)
        {
            const FVector Position = Anchor - Velocity * DeltaTime *
                (static_cast<float>(PuffIndex) / FMath::Max(1, Count));
            Puffs.Add({Position, FVector(0, 0, 42) + Velocity * 0.04f, 0.0f,
                FMath::FRandRange(0.65f, 1.15f)});
        }
    }
    FVector Eye = FVector::ZeroVector;
    FRotator View;
    if (auto* Controller = GetWorld()->GetFirstPlayerController())
    {
        Controller->GetPlayerViewPoint(Eye, View);
    }
    TArray<FTransform> Transforms;
    Transforms.Reserve(Puffs.Num());
    for (auto& Puff : Puffs)
    {
        Puff.Age += DeltaTime;
        Puff.Position += Puff.Velocity * DeltaTime;
        const float Size = Profile->DebrisSmokeDiameter / 100.0f * Puff.Size * (0.45f + Puff.Age / Lifetime);
        Transforms.Emplace((Eye - Puff.Position).Rotation(), Puff.Position, FVector(Size));
    }
    // Particle expiry can reorder entries; rebuild one shared batch rather than one component per puff.
    Batch->ClearInstances();
    Batch->AddInstances(Transforms, false, true);
    for (int32 Index = 0; Index < Puffs.Num(); ++Index)
    {
        const float Age = Puffs[Index].Age / Lifetime;
        Batch->SetCustomDataValue(Index, 0, FMath::Min(1.0f, Age * 12.0f) * FMath::Square(1.0f - Age), false);
    }
    Batch->MarkRenderStateDirty();
}

void UBTBDebrisSmoke::Deinitialize()
{
    Sources.Reset();
    Puffs.Reset();
    if (Batch)
    {
        Batch->DestroyComponent();
        Batch = nullptr;
    }
    Super::Deinitialize();
}
