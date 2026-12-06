// Stores bounded obstacle observations and selects a velocity without changing physics state.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Nav
{
struct FFlightObstacle
{
    FBox Bounds{ForceInit};
    FVector Velocity = FVector::ZeroVector;
    double AngularSpeed = 0.0;
    bool bMovableBody = false;

    bool IsMoving() const { return Velocity.SizeSquared() > 100.0 || AngularSpeed > 0.01; }
};

struct FFlightPerception
{
    TArray<FFlightObstacle> Obstacles;
    double CapturedAt = -1.0;
    bool bSaturated = false;
    FVector PreferredSide = FVector::ZeroVector;
    double HoldSideUntil = 0.0;
};

struct FFlightIntent
{
    FVector Center = FVector::ZeroVector;
    FVector Extent = FVector::ZeroVector;
    FVector Velocity = FVector::ZeroVector;
    FVector Desired = FVector::ZeroVector;
    double HeightDelta = 0.0;
    double CruiseSpeed = 600.0;
    double Acceleration = 400.0;
    double Time = 0.0;
    double LookAhead = 8000.0;
    double LookAheadSeconds = 10.0;
};

struct FFlightDecision
{
    FVector Velocity = FVector::ZeroVector;
    double RouteBlockedCm = -1.0;
    double CrossingCm = -1.0;
    double CollisionSeconds = -1.0;
};

// Cached legs are expressed at the hull center. Static reachability belongs to the route planner.
BTBRUNTIME_API FFlightDecision ChooseFlightVelocity(FFlightPerception& Perception, const FFlightIntent& Intent,
    TConstArrayView<FVector> Legs, TFunctionRef<bool(const FVector&)> IsBypassClear);
}
