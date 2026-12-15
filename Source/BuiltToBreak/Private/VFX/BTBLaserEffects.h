// Bounded laser presentation pool: endpoint tracking, hit feedback and surface-loss cleanup.
#pragma once
#include "Subsystems/WorldSubsystem.h"
#include "BTBLaserEffects.generated.h"

class ABTBVehicle;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;

USTRUCT()
struct FBTBLaserPresentation
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> Beam;

    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> Contact;

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> Sparks;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> BeamMaterial;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> ContactMaterial;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> SparkMaterial;

    TWeakObjectPtr<ABTBVehicle> Shooter;
    TWeakObjectPtr<UPrimitiveComponent> Surface;
    int32 Mount = INDEX_NONE;
    FVector Start = FVector::ZeroVector;
    FVector End = FVector::ZeroVector;
    FVector Normal = FVector::UpVector;
    FVector LocalStart = FVector::ZeroVector;
    FVector LocalEnd = FVector::ZeroVector;
    FVector LocalNormal = FVector::UpVector;
    float Age = 0;
    float Remaining = 0;
    float LostRemaining = -1;
    bool bHit = false;
    bool bTrackSurface = false;
    bool bTrackStart = false;
};

UCLASS()
class UBTBLaserEffects : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
    void Play(const FVector& Start, const FVector& End, FLinearColor Color, const FHitResult* Hit,
        ABTBVehicle* Shooter, int32 Mount);
    int32 GetPoolSize() const { return Shots.Num(); }
    int32 GetActiveCount() const;
    const FBTBLaserPresentation* GetShot(int32 Index) const { return Shots.IsValidIndex(Index) ? &Shots[Index] : nullptr; }

private:
    void Present(FBTBLaserPresentation& Shot) const;

    UPROPERTY(Transient)
    TArray<FBTBLaserPresentation> Shots;
};
