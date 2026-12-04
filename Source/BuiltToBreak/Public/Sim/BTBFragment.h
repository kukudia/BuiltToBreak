// One detached hull fragment: a compound Chaos body plus instanced graybox parts.
#pragma once

#include "Assembly/ShipAssembly.h"
#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "BTBFragment.generated.h"

class UBTBHullBody;

UCLASS()
class BUILTTOBREAK_API ABTBFragment : public AActor
{
    GENERATED_BODY()

public:
    ABTBFragment();

    // Body is a renumbered standalone assembly. Velocity is sampled at the fragment's center of mass.
    bool InitializeFragment(const BTB::Assembly::FShipBody& Body, const FTransform& SourcePose,
        const FVector& LinearVelocityCmPerSec, const FVector& AngularVelocityRadPerSec,
        const FVector& SourceCenterOfMass, FString& OutError);

    UBTBHullBody* GetHull() const { return Hull; }
    int32 GetPartCount() const { return Body.Parts.Num(); }

    UPROPERTY(EditAnywhere, Category = "Fragment")
    float LinearDamping = 0.2f;

    UPROPERTY(EditAnywhere, Category = "Fragment")
    float AngularDamping = 0.5f;

private:
    UPROPERTY()
    TObjectPtr<UBTBHullBody> Hull;

    UPROPERTY(VisibleAnywhere, Category = "Fragment|Visual")
    TObjectPtr<UInstancedStaticMeshComponent> VisualParts;

    BTB::Assembly::FShipBody Body;
};
