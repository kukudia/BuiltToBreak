// Plans obstacle-aware 3D return routes for hangar guidance from real world collision geometry.
#pragma once

#include "CoreMinimal.h"

class ABTBVehicle;
class UWorld;

namespace BTB::Siege
{
struct FHangarRoutePlanInput
{
    const UWorld* World = nullptr;
    const ABTBVehicle* Ship = nullptr;
    // Current actor origin of the returning ship.
    FVector Start = FVector::ZeroVector;
    // The bay's approach point, outside the hangar mouth or above a roof shaft.
    FVector Approach = FVector::ZeroVector;
    // The ship's berth rotation, used for the alignment-dependent hull envelope.
    FQuat DockRotation = FQuat::Identity;
    // Unit direction from the berth towards the approach point (front: horizontal, roof: up).
    FVector EntranceOutward = FVector::ForwardVector;
    // Current hull AABBs of other live ships that should not be flown through.
    TArray<FBox> TrafficHullBoxes;
    // Keep-clear airspace owned by other returning ships (approach columns, planned legs).
    TArray<FBox> ReservedAirspace;
    // Vertical separation assigned to this ship's cruise plane, in centimetres.
    double CruiseLayerOffsetCm = 0.0;
};

struct FHangarRoutePlan
{
    // Ordered waypoints starting after the current position; always ends at Approach when non-empty.
    TArray<FVector> Waypoints;
    // Actor-origin altitude of the horizontal cruise leg (above the swept obstacle tops).
    double CruiseZ = 0.0;
    // 0 = wide yaw-independent envelope, 1 = keyed rotation envelopes.
    int32 Profile = 0;
    bool bDirect = false;
    bool bUsedEscape = false;
    bool bUsedDetour = false;
    bool bUsedGate = false;
    bool bUsedFallbackPath = false;
};

// Builds a route from Input.Start to Input.Approach that keeps the ship's hull clear of blocking
// static geometry, other ships' current hull boxes and reserved airspace. The cruise altitude and
// detours come from actual world collision bounds, never from the bay's own hangar size. Returns
// false when no clear route can be proven; callers keep their previous route or retry later.
bool BuildHangarReturnRoute(const FHangarRoutePlanInput& Input, FHangarRoutePlan& OutPlan);
}
