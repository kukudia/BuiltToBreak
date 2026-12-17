// Ports Unity's collision damage pipeline: shared impact math, per-part durability, and contact partitioning.
#pragma once

#include "Assembly/ShipAssembly.h"

namespace BTB::Combat
{
// Unity's PhysicsMaterialCombine, ordered by the priority PhysX uses when the two materials disagree.
enum class EImpactCombine : uint8
{
    Average = 0,
    Minimum,
    Multiply,
    Maximum,
};

class BTBRUNTIME_API FImpactMath
{
public:
    // Unity ImpactPhysics.ReducedMass. Masses are kilograms; negative input is treated as zero.
    static float ReducedMassKg(float MassKg, float OtherMassKg, bool bOtherStatic);

    // Unity ImpactPhysics.DamageEnergy, in joules. Speeds are centimeters per second.
    static float DamageEnergyJoules(float ReducedMassKg, float NormalSpeedCmPerSec, float SafeSpeedCmPerSec);

    // Unity ImpactPhysics.BodyEnergyShare: the share of center-of-mass kinetic energy this body absorbs.
    static float BodyEnergyShare(float MassKg, float OtherMassKg, bool bOtherStatic);

    // Unity ImpactPhysics.Restitution: below the bounce threshold nothing bounces, otherwise the higher-priority
    // combine mode decides between the two bounciness values.
    static float Restitution(float FirstBounciness, float SecondBounciness, EImpactCombine FirstCombine,
        EImpactCombine SecondCombine, float NormalSpeedCmPerSec, float BounceThresholdCmPerSec);
};

// One contact from an engine collision event. Restitution is resolved by the caller from the contact materials.
struct FContactPoint
{
    FVector Normal = FVector::ZeroVector;
    FVector ImpulseKgCmPerSec = FVector::ZeroVector;
    float Restitution = 0.0f;
    // Durability owner of the collider, or INDEX_NONE when the contact has no unit-owned durability.
    int32 PartIndex = INDEX_NONE;
};

struct FContactEvent
{
    // Source ignores collisions on the IgnoreCollision layer and for kinematic bodies.
    bool bIgnored = false;
    bool bBodySimulating = true;
    bool bOtherStatic = true;
    double TimeSeconds = 0.0;
    float BodyMassKg = 0.0f;
    float OtherMassKg = 0.0f;
    FVector RelativeVelocityCmPerSec = FVector::ZeroVector;
    // Both sides are blast-protected for the same window in the source.
    double UnitProtectionUntil = 0.0;
    double OtherUnitProtectionUntil = 0.0;
    bool bIsPlayerUnit = false;
    TConstArrayView<FContactPoint> Contacts;
};

struct FPlayerImpact
{
    float EnergyJ = 0.0f;
    // Reported in newton seconds, as the source event does.
    float ImpulseNewtonSeconds = 0.0f;
};

// Unity Durability: one part's health, collision cooldown and blast protection.
class BTBRUNTIME_API FDamageModel
{
public:
    void Initialize(const Assembly::FShipBody& Body);
    void Reset();

    // Runtime tuning shared by every part, mirroring Durability's serialized fields.
    void SetCollisionScale(float Scale);
    float GetCollisionScale() const { return CollisionScale; }
    void SetMaximumHealthFraction(float Fraction);
    void SetCollisionCooldownSeconds(float Seconds);
    // Multiplies every part's maximum durability and restores current health to the new maximum.
    // Used by endurance fixtures that must keep the combat load alive for the whole sample window.
    void ScaleDurability(float Factor);
    void SetEnabled(int32 PartIndex, bool bEnabled);
    void ProtectFromExplosion(double UntilSeconds);

    // Negative amounts are ignored, matching ApplyDamage. Returns true when health changed.
    bool ApplyDamage(int32 PartIndex, float Amount, double TimeSeconds);
    // Game-thread observers consume only changed slots; a reset invalidates all wear.
    DECLARE_DELEGATE_OneParam(FDurabilityChanged, int32);
    FDurabilityChanged OnDurabilityChanged;
    // Repairs surviving parts without changing collision cooldown or the destruction queue.
    bool RepairPart(int32 PartIndex, float Amount);
    // Returns true when collision damage was applied; below the speed threshold nothing happens.
    bool ApplyCollisionEnergy(int32 PartIndex, float ReducedMassKg, float NormalSpeedCmPerSec, float Share,
        double TimeSeconds);

    bool IsEnabled(int32 PartIndex) const;
    bool IsDestroyed(int32 PartIndex) const;
    bool WasDestroyedByCollision(int32 PartIndex) const;
    float GetDurability(int32 PartIndex) const;
    float GetMaxDurability(int32 PartIndex) const;
    float GetTotalDurability() const;
    float GetTotalMaxDurability() const;
    int32 GetPartCount() const { return Entries.Num(); }
    void CollectDestroyed(TArray<int32>& OutDestroyed) const;
    TConstArrayView<int32> GetNewlyDestroyed() const { return NewlyDestroyed; }
    void ClearNewlyDestroyed() { NewlyDestroyed.Reset(); }

private:
    struct FEntry
    {
        float MaxDurability = 0.0f;
        float CurrentDurability = 0.0f;
        float SpeedThresholdCmPerSec = 200.0f;
        float DamagePerJoule = 0.1f;
        double NextCollisionTime = 0.0;
        double ExplosionProtectionUntil = 0.0;
        bool bEnabled = true;
        bool bDestroyedByCollision = false;
    };

    FEntry* FindEntry(int32 PartIndex);
    const FEntry* FindEntry(int32 PartIndex) const;

    TArray<FEntry> Entries;
    TArray<int32> NewlyDestroyed;
    float CollisionScale = 1.0f;
    float MaximumHealthFraction = 1.0f;
    float CollisionCooldownSeconds = 0.0f;
};

// Unity CollisionDamageResolver: partitions one collision's dissipated energy across the parts it touched.
class BTBRUNTIME_API FContactDamageResolver
{
public:
    void Reset();

    // Records the strongest impact per target part. Returns false when the event is ignored.
    bool Record(const FContactEvent& Event, TOptional<FPlayerImpact>& OutPlayerImpact);

    // Applies and clears every pending impact. Cooldown and blast windows use TimeSeconds.
    void Flush(FDamageModel& Model, double TimeSeconds);

    bool HasPendingDamage() const { return !Pending.IsEmpty(); }

private:
    struct FPending
    {
        int32 PartIndex = INDEX_NONE;
        float ReducedMassKg = 0.0f;
        float NormalSpeedCmPerSec = 0.0f;
        float Share = 0.0f;
    };

    TArray<FPending> Pending;
};
}
