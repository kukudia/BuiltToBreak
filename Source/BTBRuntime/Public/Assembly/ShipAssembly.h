// Resolves a design into part mass properties and the fracture plan shared by hull bodies and damage.
#pragma once

#include "CoreMinimal.h"
#include "Design/DesignStore.h"
#include "Design/DesignTopology.h"

namespace BTB::Assembly
{
// One part's box proxy in unit-local centimeters. Rotations are authored, not derived from the grid.
struct FPartBox
{
    FVector SizeCm = FVector(100.0);
    FVector CenterCm = FVector::ZeroVector;
    FQuat Rotation = FQuat::Identity;
};

struct FPartPhysics
{
    int32 PartIndex = INDEX_NONE;
    float MassKg = 0.0f;
    float MaxDurability = 0.0f;
    // Durability tuning copied from the catalog so damage never re-resolves the definition.
    float CollisionSpeedThresholdCmPerSec = 200.0f;
    float DamagePerJoule = 0.1f;
    Design::FDesignExplosionDefinition Explosion;
    FPartBox Box;
    // Nominal footprint is only used to close small proxy seams inside detached brick runs.
    FVector BrickSizeCm = FVector::ZeroVector;
    bool bCockpit = false;
};

// Symmetric inertia tensor about the center of mass, in kg·cm².
struct FInertiaTensor
{
    double XX = 0.0;
    double YY = 0.0;
    double ZZ = 0.0;
    double XY = 0.0;
    double XZ = 0.0;
    double YZ = 0.0;
};

// One design resolved for physics. Local space is the unit origin; the caller supplies the world pose.
struct BTBRUNTIME_API FShipBody
{
    TArray<FPartPhysics> Parts;
    float MassKg = 0.0f;
    FVector CenterOfMassCm = FVector::ZeroVector;
    FInertiaTensor InertiaKgCm2;
    FBox BoundsCm = FBox(ForceInit);
    int32 CockpitPartIndex = INDEX_NONE;
    int32 HoverControllerPartIndex = INDEX_NONE;
    // Counts the parts that publish a power node so callers can size their node arrays before binding.
    int32 PowerNodeCount = 0;

    // Fails without publishing when a part, its box proxy, or the cockpit reference is invalid.
    static bool Build(const Design::FDesignDocument& Design, const Design::FDesignCatalog& Catalog, FShipBody& Out,
        FString& OutError);

    // Copies the listed source parts into a standalone body with zero-based PartIndex values, recomputing
    // mass, center of mass, inertia and bounds. Used for detached fragments.
    static bool Subset(const FShipBody& Source, TConstArrayView<int32> PartIndices, FShipBody& Out,
        FString& OutError);
};

// One connected group that leaves the retained body. CenterOfMass is local to the source unit.
struct FFragmentPlan
{
    TArray<int32> PartIndices;
    float MassKg = 0.0f;
    FVector CenterOfMassCm = FVector::ZeroVector;
};

// Result of removing destroyed parts: the cockpit group stays in place, other groups become fragments.
struct BTBRUNTIME_API FFracturePlan
{
    TArray<int32> RetainedPartIndices;
    float RetainedMassKg = 0.0f;
    FVector RetainedCenterOfMassCm = FVector::ZeroVector;
    TArray<FFragmentPlan> Fragments;

    // Destroyed parts must be valid indices. A fully destroyed hull produces no retained group and no fragments.
    static bool Plan(const FShipBody& Body, const Design::FBlockGraph& Graph,
        TConstArrayView<int32> DestroyedPartIndices, FFracturePlan& Out, FString& OutError,
        const TBitArray<>* OwnedParts = nullptr, bool bOwnedPartsWereConnected = false,
        class FChunkConnectivity* Connectivity = nullptr);
};

// Velocity of a body point in cm/s; angular velocity is radians per second.
FVector BTBRUNTIME_API VelocityAtPoint(const FVector& LinearVelocityCmPerSec,
    const FVector& AngularVelocityRadPerSec, const FVector& PointCm, const FVector& CenterOfMassCm);
}
