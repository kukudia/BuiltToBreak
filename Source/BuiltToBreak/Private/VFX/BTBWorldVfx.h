// Loads the shared VFX profile once per playable world and presents effects at simulation poses.
#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "BTBWorldVfx.generated.h"

class ABTBVehicle;
class UBTBVfxProfile;
class UNiagaraComponent;
class UStaticMeshComponent;
struct FBTBVfxBurst;

UCLASS()
class UBTBWorldVfx : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
    virtual void PostInitialize() override;

    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    void WarmExplosions();

    UNiagaraComponent* PlayExplosion(const FVector& Center, bool bCockpit) const;
    void PlayLaser(const FVector& Start, const FVector& End, FLinearColor Color,
        const FHitResult* Hit = nullptr, ABTBVehicle* Shooter = nullptr, int32 Mount = INDEX_NONE) const;
    UStaticMeshComponent* StartShell(const FVector& Position, const FVector& Direction, FLinearColor Color) const;
    void MoveShell(UStaticMeshComponent& Tracer, const FVector& Position, const FVector& Direction) const;
    UStaticMeshComponent* StartRepair(AActor& Bot) const;
    void MoveRepair(UStaticMeshComponent& Beam, const FVector& Start, const FVector& End) const;

    const UBTBVfxProfile* GetProfile() const { return Profile; }

private:
    bool bWarmedExplosions = false;
    UNiagaraComponent* SpawnBurst(const FBTBVfxBurst& Effect, const FVector& Position, const FRotator& Rotation,
        const FLinearColor* Color, float MaxSeconds = 0.0f) const;
    UStaticMeshComponent* CreateBeam(AActor& Owner, FLinearColor Color) const;
    static void PositionBeam(UStaticMeshComponent& Beam, const FVector& Start, const FVector& End, float Width);

    UPROPERTY(Transient)
    TObjectPtr<UBTBVfxProfile> Profile;
};
