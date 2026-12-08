// Owns one fleet solver per world so autonomous hulls share snapshots without process-wide state.
#pragma once

#include "CoreMinimal.h"
#include "Navigation/FleetAvoidance.h"
#include "Subsystems/WorldSubsystem.h"
#include "FleetAvoidanceSubsystem.generated.h"

UCLASS()
class BTBRUNTIME_API UBTBFleetAvoidanceSubsystem final : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

    // Returns the horizontal velocity to fly. Call once per autonomously flown hull per frame.
    FVector2D Evaluate(const BTB::Nav::FFleetAvoidanceSample& Sample, double NowSeconds);
    void RemoveUnit(int32 UnitId) { Solver.Remove(UnitId); }

    BTB::Nav::FFleetAvoidance& GetSolver() { return Solver; }
    const BTB::Nav::FFleetAvoidance& GetSolver() const { return Solver; }

private:
    BTB::Nav::FFleetAvoidance Solver;
};
