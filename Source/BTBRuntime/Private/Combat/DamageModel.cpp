// Implements the collision damage rules that let hull parts absorb and lose durability.
#include "Combat/DamageModel.h"

namespace BTB::Combat
{
namespace
{
// Unity 1 m/s expressed in the UE centimeters the rest of the runtime uses.
constexpr float CentimeterPerMeter = 100.0f;
constexpr float SquareCentimeterPerSquareMeter = CentimeterPerMeter * CentimeterPerMeter;
// ImpactPhysics.ReportPlayerImpact only reports faster impacts: the source compares against 1 m/s.
constexpr float PlayerImpactSpeedCmPerSec = 100.0f;

int32 CombinePriority(EImpactCombine Mode)
{
    switch (Mode)
    {
    case EImpactCombine::Minimum:
        return 1;
    case EImpactCombine::Multiply:
        return 2;
    case EImpactCombine::Maximum:
        return 3;
    default:
        return 0;
    }
}
}

float FImpactMath::ReducedMassKg(float MassKg, float OtherMassKg, bool bOtherStatic)
{
    const float Mass = FMath::Max(0.0f, MassKg);
    const float Other = FMath::Max(0.0f, OtherMassKg);
    return bOtherStatic ? Mass : Mass * Other / FMath::Max(0.001f, Mass + Other);
}

float FImpactMath::DamageEnergyJoules(float ReducedMassKg, float NormalSpeedCmPerSec, float SafeSpeedCmPerSec)
{
    const double SpeedSquared = static_cast<double>(NormalSpeedCmPerSec) * NormalSpeedCmPerSec;
    const double SafeSquared = static_cast<double>(SafeSpeedCmPerSec) * SafeSpeedCmPerSec;
    const double DeltaSquareMeters = FMath::Max(0.0, SpeedSquared - SafeSquared) / SquareCentimeterPerSquareMeter;
    return static_cast<float>(0.5 * FMath::Max(0.0f, ReducedMassKg) * DeltaSquareMeters);
}

float FImpactMath::BodyEnergyShare(float MassKg, float OtherMassKg, bool bOtherStatic)
{
    // Centre-of-mass kinetic energy: the lighter body undergoes the larger velocity change.
    return bOtherStatic ? 1.0f : FMath::Max(0.0f, OtherMassKg) / FMath::Max(0.001f, MassKg + OtherMassKg);
}

float FImpactMath::Restitution(float FirstBounciness, float SecondBounciness, EImpactCombine FirstCombine,
    EImpactCombine SecondCombine, float NormalSpeedCmPerSec, float BounceThresholdCmPerSec)
{
    if (NormalSpeedCmPerSec < BounceThresholdCmPerSec)
    {
        return 0.0f;
    }

    // PhysX priority is Average < Minimum < Multiply < Maximum, not enum numeric order.
    const EImpactCombine Mode = CombinePriority(FirstCombine) >= CombinePriority(SecondCombine)
        ? FirstCombine
        : SecondCombine;
    switch (Mode)
    {
    case EImpactCombine::Minimum:
        return FMath::Min(FirstBounciness, SecondBounciness);
    case EImpactCombine::Multiply:
        return FirstBounciness * SecondBounciness;
    case EImpactCombine::Maximum:
        return FMath::Max(FirstBounciness, SecondBounciness);
    default:
        return (FirstBounciness + SecondBounciness) * 0.5f;
    }
}

void FDamageModel::Initialize(const Assembly::FShipBody& Body)
{
    NewlyDestroyed.Reset();
    OnDurabilityChanged.ExecuteIfBound(INDEX_NONE);
    Entries.Reset(Body.Parts.Num());
    for (const Assembly::FPartPhysics& Part : Body.Parts)
    {
        FEntry& Entry = Entries.AddDefaulted_GetRef();
        Entry.MaxDurability = Part.MaxDurability;
        Entry.CurrentDurability = Part.MaxDurability;
        Entry.SpeedThresholdCmPerSec = Part.CollisionSpeedThresholdCmPerSec;
        Entry.DamagePerJoule = Part.DamagePerJoule;
    }
}

void FDamageModel::Reset()
{
    NewlyDestroyed.Reset();
    OnDurabilityChanged.ExecuteIfBound(INDEX_NONE);
    for (FEntry& Entry : Entries)
    {
        Entry.CurrentDurability = Entry.MaxDurability;
        Entry.NextCollisionTime = 0.0;
        Entry.ExplosionProtectionUntil = 0.0;
        Entry.bEnabled = true;
        Entry.bDestroyedByCollision = false;
    }
}

void FDamageModel::SetCollisionScale(float Scale)
{
    CollisionScale = FMath::Clamp(Scale, 0.0f, 1.0f);
}

void FDamageModel::SetMaximumHealthFraction(float Fraction)
{
    MaximumHealthFraction = FMath::Clamp(Fraction, 0.0f, 1.0f);
}

void FDamageModel::SetCollisionCooldownSeconds(float Seconds)
{
    CollisionCooldownSeconds = FMath::Max(0.0f, Seconds);
}

void FDamageModel::ScaleDurability(float Factor)
{
    NewlyDestroyed.Reset();
    OnDurabilityChanged.ExecuteIfBound(INDEX_NONE);
    const float Scale = FMath::Clamp(Factor, 0.0f, 1000.0f);
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        FEntry& Entry = Entries[Index];
        Entry.MaxDurability *= Scale;
        Entry.CurrentDurability = Entry.MaxDurability;
        if (Entry.CurrentDurability <= 0.0f)
        {
            NewlyDestroyed.Add(Index);
        }
    }
}

void FDamageModel::SetEnabled(int32 PartIndex, bool bEnabled)
{
    if (FEntry* Entry = FindEntry(PartIndex))
    {
        Entry->bEnabled = bEnabled;
    }
}

void FDamageModel::ProtectFromExplosion(double UntilSeconds)
{
    for (FEntry& Entry : Entries)
    {
        Entry.ExplosionProtectionUntil = FMath::Max(Entry.ExplosionProtectionUntil, UntilSeconds);
    }
}

bool FDamageModel::ApplyDamage(int32 PartIndex, float Amount, double TimeSeconds)
{
    FEntry* Entry = FindEntry(PartIndex);
    if (!Entry || !Entry->bEnabled || Entry->CurrentDurability <= 0.0f || Amount <= 0.0f)
    {
        return false;
    }
    Entry->CurrentDurability = FMath::Clamp(Entry->CurrentDurability - Amount, 0.0f, Entry->MaxDurability);
    if (Entry->CurrentDurability <= 0.0f)
    {
        NewlyDestroyed.Add(PartIndex);
    }
    OnDurabilityChanged.ExecuteIfBound(PartIndex);
    return true;
}

bool FDamageModel::RepairPart(int32 PartIndex, float Amount)
{
    FEntry* Entry = FindEntry(PartIndex);
    if (!Entry || !Entry->bEnabled || Entry->CurrentDurability <= 0.0f ||
        Entry->CurrentDurability >= Entry->MaxDurability || !FMath::IsFinite(Amount) || Amount <= 0.0f)
    {
        return false;
    }
    Entry->CurrentDurability = FMath::Min(Entry->MaxDurability, Entry->CurrentDurability + Amount);
    OnDurabilityChanged.ExecuteIfBound(PartIndex);
    return true;
}

bool FDamageModel::ApplyCollisionEnergy(int32 PartIndex, float ReducedMassKg, float NormalSpeedCmPerSec, float Share,
    double TimeSeconds)
{
    FEntry* Entry = FindEntry(PartIndex);
    if (!Entry || !Entry->bEnabled || Entry->CurrentDurability <= 0.0f ||
        TimeSeconds < Entry->NextCollisionTime || TimeSeconds < Entry->ExplosionProtectionUntil)
    {
        return false;
    }

    const float Energy = FImpactMath::DamageEnergyJoules(ReducedMassKg, NormalSpeedCmPerSec,
        Entry->SpeedThresholdCmPerSec);
    if (Energy <= 0.0f)
    {
        return false;
    }

    const float Damage = FMath::Min(
        Energy * FMath::Clamp(Share, 0.0f, 1.0f) * Entry->DamagePerJoule * CollisionScale,
        Entry->MaxDurability * MaximumHealthFraction);
    if (Damage <= 0.0f)
    {
        return false;
    }

    Entry->NextCollisionTime = TimeSeconds + CollisionCooldownSeconds;
    Entry->bDestroyedByCollision = Damage >= Entry->CurrentDurability;
    Entry->CurrentDurability = FMath::Clamp(Entry->CurrentDurability - Damage, 0.0f, Entry->MaxDurability);
    if (Entry->bDestroyedByCollision)
    {
        NewlyDestroyed.Add(PartIndex);
    }
    OnDurabilityChanged.ExecuteIfBound(PartIndex);
    return true;
}

bool FDamageModel::IsEnabled(int32 PartIndex) const
{
    const FEntry* Entry = FindEntry(PartIndex);
    return Entry && Entry->bEnabled;
}

bool FDamageModel::IsDestroyed(int32 PartIndex) const
{
    const FEntry* Entry = FindEntry(PartIndex);
    return Entry && Entry->CurrentDurability <= 0.0f;
}

bool FDamageModel::WasDestroyedByCollision(int32 PartIndex) const
{
    const FEntry* Entry = FindEntry(PartIndex);
    return Entry && Entry->bDestroyedByCollision;
}

float FDamageModel::GetDurability(int32 PartIndex) const
{
    const FEntry* Entry = FindEntry(PartIndex);
    return Entry ? Entry->CurrentDurability : 0.0f;
}

float FDamageModel::GetMaxDurability(int32 PartIndex) const
{
    const FEntry* Entry = FindEntry(PartIndex);
    return Entry ? Entry->MaxDurability : 0.0f;
}

float FDamageModel::GetTotalDurability() const
{
    float Total = 0.0f;
    for (const FEntry& Entry : Entries)
    {
        Total += Entry.CurrentDurability;
    }
    return Total;
}

float FDamageModel::GetTotalMaxDurability() const
{
    float Total = 0.0f;
    for (const FEntry& Entry : Entries)
    {
        Total += Entry.MaxDurability;
    }
    return Total;
}

void FDamageModel::CollectDestroyed(TArray<int32>& OutDestroyed) const
{
    OutDestroyed.Reset();
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        if (Entries[Index].CurrentDurability <= 0.0f)
        {
            OutDestroyed.Add(Index);
        }
    }
}

FDamageModel::FEntry* FDamageModel::FindEntry(int32 PartIndex)
{
    return Entries.IsValidIndex(PartIndex) ? &Entries[PartIndex] : nullptr;
}

const FDamageModel::FEntry* FDamageModel::FindEntry(int32 PartIndex) const
{
    return Entries.IsValidIndex(PartIndex) ? &Entries[PartIndex] : nullptr;
}

void FContactDamageResolver::Reset()
{
    Pending.Reset();
}

bool FContactDamageResolver::Record(const FContactEvent& Event, TOptional<FPlayerImpact>& OutPlayerImpact)
{
    if (Event.bIgnored || !Event.bBodySimulating ||
        Event.TimeSeconds < Event.UnitProtectionUntil || Event.TimeSeconds < Event.OtherUnitProtectionUntil)
    {
        return false;
    }

    const float ReducedMass = FImpactMath::ReducedMassKg(Event.BodyMassKg, Event.OtherMassKg, Event.bOtherStatic);
    float NormalSpeed = 0.0f;
    float NormalImpulse = 0.0f;
    float Restitution = 0.0f;
    TArray<int32> Targets;
    Targets.Reserve(Event.Contacts.Num());
    for (const FContactPoint& Contact : Event.Contacts)
    {
        const float Speed = FMath::Abs(FVector::DotProduct(Event.RelativeVelocityCmPerSec, Contact.Normal));
        if (Speed >= NormalSpeed)
        {
            NormalSpeed = Speed;
            Restitution = Contact.Restitution;
        }
        NormalImpulse = FMath::Max(NormalImpulse,
            FMath::Abs(FVector::DotProduct(Contact.ImpulseKgCmPerSec, Contact.Normal)));
        if (Contact.PartIndex != INDEX_NONE)
        {
            Targets.Add(Contact.PartIndex);
        }
    }

    // Compound-collider callbacks partition solver impulses; the full construct mass per callback would
    // repeatedly count the same kinetic energy.
    const float EffectiveMass = NormalSpeed > 0.001f
        ? FMath::Min(ReducedMass, NormalImpulse / (NormalSpeed * (1.0f + Restitution)))
        : 0.0f;
    if (Event.bIsPlayerUnit && NormalSpeed > PlayerImpactSpeedCmPerSec)
    {
        const double EnergyJ = 0.5 * EffectiveMass * NormalSpeed * NormalSpeed / SquareCentimeterPerSquareMeter;
        OutPlayerImpact = FPlayerImpact{static_cast<float>(EnergyJ), NormalImpulse / CentimeterPerMeter};
    }

    // Only dissipated normal energy damages parts; tangential sliding is not crash damage.
    const float SideShare = FImpactMath::BodyEnergyShare(Event.BodyMassKg, Event.OtherMassKg, Event.bOtherStatic) *
        (1.0f - Restitution * Restitution);
    TMap<int32, int32> ContactCounts;
    for (const int32 PartIndex : Targets)
    {
        ContactCounts.FindOrAdd(PartIndex) += 1;
    }
    for (const TPair<int32, int32>& Pair : ContactCounts)
    {
        const int32 PartIndex = Pair.Key;
        const float Share = SideShare * Pair.Value / FMath::Max(1, Targets.Num());
        FPending* Existing = Pending.FindByPredicate([PartIndex](const FPending& Entry)
        {
            return Entry.PartIndex == PartIndex;
        });
        if (Existing)
        {
            if (NormalSpeed > Existing->NormalSpeedCmPerSec ||
                (FMath::IsNearlyEqual(NormalSpeed, Existing->NormalSpeedCmPerSec, 0.001f) && Share > Existing->Share))
            {
                Existing->ReducedMassKg = EffectiveMass;
                Existing->NormalSpeedCmPerSec = NormalSpeed;
                Existing->Share = Share;
            }
            continue;
        }
        FPending& Entry = Pending.AddDefaulted_GetRef();
        Entry.PartIndex = PartIndex;
        Entry.ReducedMassKg = EffectiveMass;
        Entry.NormalSpeedCmPerSec = NormalSpeed;
        Entry.Share = Share;
    }
    return !Targets.IsEmpty();
}

void FContactDamageResolver::Flush(FDamageModel& Model, double TimeSeconds)
{
    for (const FPending& Entry : Pending)
    {
        Model.ApplyCollisionEnergy(Entry.PartIndex, Entry.ReducedMassKg, Entry.NormalSpeedCmPerSec, Entry.Share,
            TimeSeconds);
    }
    Pending.Reset();
}
}
