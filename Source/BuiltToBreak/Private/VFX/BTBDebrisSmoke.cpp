// Shares one instanced smoke batch across vehicle and structural debris; emission follows total anchor speed
// and each puff keeps its own fade and brightness until it expires.
#include "VFX/BTBDebrisSmoke.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Containers/ArrayView.h"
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
    Source->PreviousAnchor = Body.GetComponentTransform().TransformPosition(Source->LocalAnchor);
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
        // Custom data 0 carries fade and 1 carries the per-puff brightness multiplier read by M_DebrisSmoke.
        Batch->SetNumCustomDataFloats(2);
        Batch->RegisterComponent();
    }
    const float Lifetime = FMath::Max(0.1f, Profile->DebrisSmokeParticleLifetime);
    const int32 Budget = FMath::Max(1, Profile->DebrisSmokeParticleBudget);
    const float BrightnessMin = FMath::Clamp(Profile->DebrisSmokeBrightnessMin, 0.05f, 4.0f);
    const float BrightnessMax = FMath::Max(BrightnessMin, FMath::Clamp(Profile->DebrisSmokeBrightnessMax, 0.05f, 4.0f));
    for (auto& Puff : Puffs)
    {
        Puff.Age += DeltaTime;
        Puff.Position += Puff.Velocity * DeltaTime;
    }
    Puffs.RemoveAllSwap([Lifetime](const FPuff& Puff) { return Puff.Age >= Lifetime; });
    if (Puffs.Num() > Budget)
    {
        Puffs.SetNum(Budget);
    }
    float TotalRate = 0.0f;
    for (int32 Index = Sources.Num() - 1; Index >= 0; --Index)
    {
        auto& Source = Sources[Index];
        auto* Body = Source.Body.Get();
        if (!Body || !Body->IsSimulatingPhysics())
        {
            Sources.RemoveAtSwap(Index);
            continue;
        }
        Source.Anchor = Body->GetComponentTransform().TransformPosition(Source.LocalAnchor);
        Source.Velocity = Body->GetPhysicsLinearVelocityAtPoint(Source.Anchor);
        const float SpeedRatio = FMath::Clamp((static_cast<float>(Source.Velocity.Size()) - Profile->DebrisSmokeMinimumSpeed) /
            FMath::Max(1.0f, Profile->DebrisSmokeFullSpeed - Profile->DebrisSmokeMinimumSpeed), 0.0f, 1.0f);
        Source.Rate = SpeedRatio * Source.Intensity * FMath::Max(0.0f, Profile->DebrisSmokeRate);
        TotalRate += Source.Rate;
    }
    // All sources share capacity proportionally instead of early sources exhausting the budget.
    // Leave headroom for fade overlap; a transient spike replaces old slots rather than pausing emission.
    const float RateScale = TotalRate > 0.0f ? FMath::Min(1.0f, Budget * 0.9f / (Lifetime * TotalRate)) : 1.0f;
    for (auto& Source : Sources)
    {
        const float Before = Source.Remainder;
        const float Step = Source.Rate * RateScale * FMath::Max(0.0f, DeltaTime);
        Source.Remainder += Step;
        const int32 Count = FMath::Min(FMath::FloorToInt(Source.Remainder), Budget);
        Source.Remainder -= FMath::FloorToFloat(Source.Remainder);
        for (int32 PuffIndex = 0; PuffIndex < Count; ++PuffIndex)
        {
            // Interpolate along the entire movement segment at the actual spawn phase, not frame clumps.
            const float Phase = Step > 0.0f ? FMath::Clamp((PuffIndex + 1.0f - Before) / Step, 0.0f, 1.0f) : 1.0f;
            const FVector Position = FMath::Lerp(Source.PreviousAnchor, Source.Anchor, Phase);
            const FPuff Puff{Position, FVector(0, 0, 42) + Source.Velocity * 0.04f, 0.0f,
                FMath::FRandRange(0.65f, 1.15f), FMath::FRandRange(BrightnessMin, BrightnessMax)};
            if (Puffs.Num() < Budget)
            {
                Puffs.Add(Puff);
            }
            else
            {
                RecycleSlot %= Budget;
                Puffs[RecycleSlot] = Puff;
                RecycleSlot = (RecycleSlot + 1) % Budget;
            }
            ++Source.Emitted;
        }
        Source.PreviousAnchor = Source.Anchor;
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
        const float Size = Profile->DebrisSmokeDiameter / 100.0f * Puff.Size * (0.45f + Puff.Age / Lifetime);
        Transforms.Emplace((Eye - Puff.Position).Rotation(), Puff.Position, FVector(Size));
    }
    // Particle expiry can reorder entries; rebuild one shared batch rather than one component per puff.
    Batch->ClearInstances();
    Batch->AddInstances(Transforms, false, true);
    for (int32 Index = 0; Index < Puffs.Num(); ++Index)
    {
        const float Age = Puffs[Index].Age / Lifetime;
        const float Data[] = {FMath::Min(1.0f, Age * 12.0f) * FMath::Square(1.0f - Age), Puffs[Index].Brightness};
        Batch->SetCustomData(Index, MakeArrayView(Data), false);
    }
    Batch->MarkRenderStateDirty();
}

void UBTBDebrisSmoke::Deinitialize()
{
    Sources.Reset();
    Puffs.Reset();
    RecycleSlot = 0;
    if (Batch)
    {
        Batch->DestroyComponent();
        Batch = nullptr;
    }
    Super::Deinitialize();
}
