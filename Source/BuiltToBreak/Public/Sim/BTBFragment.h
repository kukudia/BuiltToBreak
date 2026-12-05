// One detached hull fragment: a compound Chaos body and an instanced visual batch.
#pragma once

#include "Assembly/ShipAssembly.h"
#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "BTBFragment.generated.h"

class UBTBHullBody;
class ABTBFragment;
DECLARE_MULTICAST_DELEGATE_OneParam(FBTBFragmentExpired, const ABTBFragment&);

UCLASS()
class BUILTTOBREAK_API ABTBFragment : public AActor
{
    GENERATED_BODY()

public:
    ABTBFragment();

    // Body is a renumbered standalone assembly. Velocity is sampled at the fragment's center of mass.
    bool InitializeFragment(const BTB::Assembly::FShipBody& Body, const FTransform& SourcePose,
        const FVector& LinearVelocityCmPerSec, const FVector& AngularVelocityRadPerSec,
        const FVector& SourceCenterOfMass, const UInstancedStaticMeshComponent& SourceVisual,
        TConstArrayView<int32> SourcePartIndices, TConstArrayView<FLinearColor> SourceColors,
        TConstArrayView<BTB::Design::FDesignPart> SourceParts,
        TConstArrayView<TObjectPtr<UStaticMesh>> SourceMeshes, FString& OutError);

    UBTBHullBody* GetHull() const { return Hull; }
    const UInstancedStaticMeshComponent* GetVisualParts() const { return VisualParts; }
    int32 GetPartCount() const { return Body.Parts.Num(); }
    TConstArrayView<int32> GetSourcePartIndices() const { return OriginalPartIndices; }
    FBTBFragmentExpired OnFragmentExpired;

    UPROPERTY(EditAnywhere, Category = "Fragment")
    float LinearDamping = 0.2f;

    UPROPERTY(EditAnywhere, Category = "Fragment")
    float AngularDamping = 0.5f;

private:
    virtual void LifeSpanExpired() override;

    UPROPERTY()
    TObjectPtr<UBTBHullBody> Hull;

    UPROPERTY(VisibleAnywhere, Category = "Fragment|Visual")
    TObjectPtr<UInstancedStaticMeshComponent> VisualParts;

    BTB::Assembly::FShipBody Body;
    TArray<int32> OriginalPartIndices;
};
