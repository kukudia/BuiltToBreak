// Compound Chaos body for one assembled hull. Owns the box shapes and the runtime force sink.
#pragma once

#include "Assembly/ShipAssembly.h"
#include "Components/PrimitiveComponent.h"
#include "CoreMinimal.h"
#include "Sim/UnitBody.h"
#include "BTBHullBody.generated.h"

UCLASS()
class BUILTTOBREAK_API UBTBHullBody : public UPrimitiveComponent, public BTB::Sim::IUnitBody
{
    GENERATED_BODY()

public:
    UBTBHullBody();

    // Creates the box shapes and the mass override. Call before RegisterComponent and SetSimulatePhysics.
    bool Initialize(const BTB::Assembly::FShipBody& Body, FString& OutError);

    // Detached bodies have no per-shape gameplay hit indices.
    bool InitializeDebris(const BTB::Assembly::FShipBody& Body, FString& OutError);

    // Rebuilds the compound body from a subset of the assembly's parts without losing their indices.
    // Reapplies the simulated body so fracture can shrink the retained hull in place.
    bool InitializeSubset(const BTB::Assembly::FShipBody& Body, TConstArrayView<int32> PartIndices,
        FString& OutError);

    const BTB::Assembly::FShipBody& GetAssembly() const { return Assembly; }
    TConstArrayView<int32> GetActivePartIndices() const { return ActivePartIndices; }

    // BTB::Sim::IUnitBody.
    virtual void ApplyHoverThrust(int32 ThrusterIndex, const FVector& LocalPositionCm, float ForceKgCmPerSec2) override;
    virtual void SetWorldAngularVelocity(const FVector& RadPerSec) override;

    virtual UBodySetup* GetBodySetup() override;
    virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

    // Accumulated for tests and diagnostics; Chaos owns the actual body.
    int32 GetThrustApplications() const { return ThrustApplications; }

private:
    bool bDebris = false;
    void BuildShapeSetup(const BTB::Assembly::FShipBody& Body, TConstArrayView<int32> PartIndices);

    BTB::Assembly::FShipBody Assembly;
    TArray<int32> ActivePartIndices;
    UPROPERTY(Transient)
    TObjectPtr<UBodySetup> RuntimeBodySetup;
    int32 ThrustApplications = 0;
};
