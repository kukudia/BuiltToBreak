// World-owned trails emit by total anchor speed without an emitter timer; each puff owns its fade and brightness.
#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "BTBDebrisSmoke.generated.h"

class UPrimitiveComponent;
class UInstancedStaticMeshComponent;

UCLASS()
class UBTBDebrisSmoke : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
    void Attach(UPrimitiveComponent& Body, float Intensity = 1.0f);
    int32 GetParticleCount() const { return Puffs.Num(); }
    int32 GetSourceCount() const { return Sources.Num(); }
    const UInstancedStaticMeshComponent* GetBatch() const { return Batch; }
    float GetPuffBrightness(int32 Index) const { return Puffs.IsValidIndex(Index) ? Puffs[Index].Brightness : 0.0f; }
    uint64 GetEmittedCount(const UPrimitiveComponent& Body) const
    {
        const auto* Source = Sources.FindByPredicate([&Body](const FSource& Entry) { return Entry.Body == &Body; });
        return Source ? Source->Emitted : 0;
    }

private:
    struct FSource
    {
        TWeakObjectPtr<UPrimitiveComponent> Body;
        FVector LocalAnchor;
        float Intensity = 1.0f;
        FVector PreviousAnchor;
        FVector Anchor;
        FVector Velocity;
        float Rate = 0.0f;
        uint64 Emitted = 0;
        float Remainder = 0.0f;
    };
    struct FPuff
    {
        FVector Position;
        FVector Velocity;
        float Age = 0.0f;
        float Size = 1.0f;
        float Brightness = 1.0f;
    };
    TArray<FSource> Sources;
    TArray<FPuff> Puffs;
    int32 RecycleSlot = 0;

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> Batch;
};
