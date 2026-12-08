// Covers the ported impact math, per-part durability and the contact energy partitioning.
#include "Combat/DamageModel.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Combat;
using namespace BTB::Assembly;

namespace
{
FShipBody MakeDamageBody(float FirstDurability = 100.0f, float SecondDurability = 50.0f)
{
    FShipBody Body;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FPartPhysics& Part = Body.Parts.AddDefaulted_GetRef();
        Part.PartIndex = Index;
        Part.MassKg = 2.0f;
        Part.MaxDurability = Index == 0 ? FirstDurability : SecondDurability;
        Part.CollisionSpeedThresholdCmPerSec = 200.0f;
        Part.DamagePerJoule = 0.1f;
        Part.Box.SizeCm = FVector(90.0);
        Part.Box.CenterCm = FVector(Index * 100.0, 0, 0);
    }
    Body.MassKg = 4.0f;
    return Body;
}

FContactPoint MakeDamageContact(int32 PartIndex, const FVector& Normal, float Impulse, float Restitution)
{
    FContactPoint Contact;
    Contact.PartIndex = PartIndex;
    Contact.Normal = Normal;
    Contact.ImpulseKgCmPerSec = Normal * Impulse;
    Contact.Restitution = Restitution;
    return Contact;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBDamageTest, "BTB.Combat.Damage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBDamageTest::RunTest(const FString& Parameters)
{
    // Shared impact math.
    TestEqual(TEXT("Equal masses halve the reduced mass"), FImpactMath::ReducedMassKg(2, 2, false), 1.0f, 1e-5f);
    TestEqual(TEXT("A static other body keeps the full mass"), FImpactMath::ReducedMassKg(2, 2, true), 2.0f, 1e-5f);
    TestEqual(TEXT("Negative masses clamp to zero"), FImpactMath::ReducedMassKg(-2, 4, false), 0.0f, 1e-5f);
    TestEqual(TEXT("Energy uses the square above the safe speed"),
        FImpactMath::DamageEnergyJoules(2.0f, 500.0f, 200.0f), 21.0f, 1e-4f);
    TestEqual(TEXT("At the safe speed there is no energy"),
        FImpactMath::DamageEnergyJoules(2.0f, 200.0f, 200.0f), 0.0f, 1e-5f);
    TestEqual(TEXT("Equal masses split the energy"), FImpactMath::BodyEnergyShare(2, 2, false), 0.5f, 1e-5f);
    TestEqual(TEXT("A static body absorbs everything"), FImpactMath::BodyEnergyShare(2, 2, true), 1.0f, 1e-5f);
    TestEqual(TEXT("Below the bounce threshold nothing bounces"),
        FImpactMath::Restitution(0.4f, 0.6f, EImpactCombine::Average, EImpactCombine::Average, 100.0f, 200.0f),
        0.0f, 1e-5f);
    TestEqual(TEXT("Average combine mode"),
        FImpactMath::Restitution(0.4f, 0.6f, EImpactCombine::Average, EImpactCombine::Average, 300.0f, 200.0f),
        0.5f, 1e-5f);
    TestEqual(TEXT("Minimum combine mode"),
        FImpactMath::Restitution(0.4f, 0.6f, EImpactCombine::Minimum, EImpactCombine::Minimum, 300.0f, 200.0f),
        0.4f, 1e-5f);
    TestEqual(TEXT("Multiply combine mode"),
        FImpactMath::Restitution(0.4f, 0.6f, EImpactCombine::Multiply, EImpactCombine::Multiply, 300.0f, 200.0f),
        0.24f, 1e-5f);
    TestEqual(TEXT("Higher priority combine mode wins"),
        FImpactMath::Restitution(0.4f, 0.6f, EImpactCombine::Average, EImpactCombine::Maximum, 300.0f, 200.0f),
        0.6f, 1e-5f);
    TestEqual(TEXT("Priority is by mode, not enum value"),
        FImpactMath::Restitution(0.4f, 0.6f, EImpactCombine::Maximum, EImpactCombine::Minimum, 300.0f, 200.0f),
        0.6f, 1e-5f);

    // Durability.
    const FShipBody Body = MakeDamageBody();
    FDamageModel Model;
    Model.Initialize(Body);
    TestEqual(TEXT("Two parts initialize"), Model.GetPartCount(), 2);
    TestEqual(TEXT("Total health sums part health"), Model.GetTotalMaxDurability(), 150.0f, 1e-4f);
    TestFalse(TEXT("Slower than the threshold does nothing"),
        Model.ApplyCollisionEnergy(0, 1.0f, 100.0f, 1.0f, 0.0));
    TestEqual(TEXT("Threshold contact keeps full health"), Model.GetDurability(0), 100.0f, 1e-4f);
    if (!TestTrue(TEXT("A fast contact damages the part"),
        Model.ApplyCollisionEnergy(0, 1.0f, 500.0f, 1.0f, 0.0)))
    {
        return false;
    }
    TestEqual(TEXT("Damage is energy times the multiplier"), Model.GetDurability(0), 98.95f, 0.001f);
    TestTrue(TEXT("Damage above remaining health destroys the part"), Model.ApplyDamage(0, 200.0f, 0.0));
    TestEqual(TEXT("Durability clamps at zero"), Model.GetDurability(0), 0.0f, 1e-4f);
    TestTrue(TEXT("The part reports destroyed"), Model.IsDestroyed(0));
    TestFalse(TEXT("Direct damage is not a collision kill"), Model.WasDestroyedByCollision(0));
    TArray<int32> Destroyed;
    Model.CollectDestroyed(Destroyed);
    TestEqual(TEXT("One part is destroyed"), Destroyed.Num(), 1);

    // Cooldown, blast protection, scaling and disabling.
    FDamageModel Rules;
    Rules.Initialize(Body);
    Rules.SetCollisionCooldownSeconds(0.5f);
    TestTrue(TEXT("First hit lands"), Rules.ApplyCollisionEnergy(1, 1.0f, 500.0f, 1.0f, 1.0));
    TestFalse(TEXT("Second hit inside the cooldown is ignored"),
        Rules.ApplyCollisionEnergy(1, 1.0f, 500.0f, 1.0f, 1.2));
    TestTrue(TEXT("The cooldown expires at its boundary"),
        Rules.ApplyCollisionEnergy(1, 1.0f, 500.0f, 1.0f, 1.5));

    Rules.Reset();
    Rules.SetMaximumHealthFraction(0.5f);
    TestTrue(TEXT("A capped hit lands"), Rules.ApplyCollisionEnergy(1, 1.0f, 3000.0f, 1.0f, 0.0));
    TestEqual(TEXT("The cap limits one hit to half the maximum health"), Rules.GetDurability(1), 25.0f, 1e-4f);

    Rules.Reset();
    Rules.SetCollisionScale(0.5f);
    Rules.ApplyCollisionEnergy(1, 1.0f, 500.0f, 1.0f, 0.0);
    TestEqual(TEXT("The scaling field halves the damage"), Rules.GetDurability(1), 50.0f - 0.525f, 1e-3f);

    Rules.Reset();
    Rules.ProtectFromExplosion(2.0);
    TestFalse(TEXT("Blast protection suppresses collision damage"),
        Rules.ApplyCollisionEnergy(1, 1.0f, 500.0f, 1.0f, 1.0));
    TestTrue(TEXT("Protection ends at its boundary"),
        Rules.ApplyCollisionEnergy(1, 1.0f, 500.0f, 1.0f, 2.0));

    Rules.Reset();
    Rules.SetEnabled(1, false);
    TestFalse(TEXT("A disabled part ignores collision damage"),
        Rules.ApplyCollisionEnergy(1, 1.0f, 500.0f, 1.0f, 0.0));
    TestEqual(TEXT("Disabling does not change health"), Rules.GetDurability(1), 50.0f, 1e-4f);

    // Contact partitioning: two parts touched by one static collision share the dissipated energy.
    FDamageModel ContactModel;
    ContactModel.Initialize(Body);
    FContactDamageResolver Resolver;
    FContactPoint First = MakeDamageContact(0, FVector(0, 0, 1), 2000.0f, 0.1f);
    FContactPoint Second = MakeDamageContact(1, FVector(0, 0, 1), 2000.0f, 0.1f);
    const TArray<FContactPoint> Contacts = {First, Second};
    FContactEvent Event;
    Event.bOtherStatic = true;
    Event.TimeSeconds = 1.0;
    Event.BodyMassKg = 4.0f;
    Event.OtherMassKg = 0.0f;
    Event.RelativeVelocityCmPerSec = FVector(0, 0, -500);
    Event.bIsPlayerUnit = true;
    Event.Contacts = Contacts;
    TOptional<FPlayerImpact> PlayerImpact;
    TestTrue(TEXT("A contact with targets is recorded"), Resolver.Record(Event, PlayerImpact));
    TestTrue(TEXT("Pending damage waits for the flush"), Resolver.HasPendingDamage());
    TestTrue(TEXT("Player impact is reported"), PlayerImpact.IsSet());
    if (PlayerImpact.IsSet())
    {
        TestEqual(TEXT("Impact energy converts from centimeters"), PlayerImpact->EnergyJ, 45.4545f, 0.001f);
        TestEqual(TEXT("Impact impulse converts to newton seconds"), PlayerImpact->ImpulseNewtonSeconds, 20.0f,
            0.001f);
    }
    Resolver.Flush(ContactModel, Event.TimeSeconds);
    TestFalse(TEXT("The flush clears pending damage"), Resolver.HasPendingDamage());
    // Reduced mass 4, effective mass min(4, 2000 / (500 * 1.1)) = 3.636, share 0.495 each.
    TestEqual(TEXT("First part takes its share"), ContactModel.GetDurability(0), 98.1100f, 0.001f);
    TestEqual(TEXT("Second part takes the same share"), ContactModel.GetDurability(1), 48.1100f, 0.001f);
    Resolver.Flush(ContactModel, Event.TimeSeconds + 0.1);
    TestEqual(TEXT("A second flush changes nothing"), ContactModel.GetDurability(0), 98.1100f, 0.001f);

    // Ignored, kinematic and protected events record nothing.
    FContactEvent Skipped = Event;
    Skipped.bIgnored = true;
    TestFalse(TEXT("Ignored layers skip the event"), Resolver.Record(Skipped, PlayerImpact));
    Skipped = Event;
    Skipped.bBodySimulating = false;
    TestFalse(TEXT("Kinematic bodies skip the event"), Resolver.Record(Skipped, PlayerImpact));
    Skipped = Event;
    Skipped.UnitProtectionUntil = 2.0;
    TestFalse(TEXT("Blast-protected units skip the event"), Resolver.Record(Skipped, PlayerImpact));

    // A target without a durability owner still contributes speed, but receives nothing.
    FContactPoint Untargeted = MakeDamageContact(INDEX_NONE, FVector(0, 0, 1), 2000.0f, 0.1f);
    const TArray<FContactPoint> UntargetedContacts = {Untargeted};
    Skipped = Event;
    Skipped.Contacts = UntargetedContacts;
    TestFalse(TEXT("A contact without a target records nothing"), Resolver.Record(Skipped, PlayerImpact));

    // The strongest event wins when one part is touched twice in a frame.
    FDamageModel StrongestModel;
    StrongestModel.Initialize(Body);
    FContactDamageResolver StrongestResolver;
    const TArray<FContactPoint> SlowContacts = {MakeDamageContact(0, FVector(0, 0, 1), 2000.0f, 0.1f)};
    FContactEvent Slow = Event;
    Slow.Contacts = SlowContacts;
    Slow.RelativeVelocityCmPerSec = FVector(0, 0, -300);
    const TArray<FContactPoint> FastContacts = {MakeDamageContact(0, FVector(0, 0, 1), 2000.0f, 0.1f)};
    FContactEvent Fast = Event;
    Fast.Contacts = FastContacts;
    Fast.RelativeVelocityCmPerSec = FVector(0, 0, -500);
    StrongestResolver.Record(Slow, PlayerImpact);
    StrongestResolver.Record(Fast, PlayerImpact);
    StrongestResolver.Flush(StrongestModel, 1.0);
    TestEqual(TEXT("Only the strongest contact damages the part"), StrongestModel.GetDurability(0), 96.22f, 0.001f);

    // Reset restores every part.
    ContactModel.Reset();
    TestEqual(TEXT("Reset restores health"), ContactModel.GetTotalDurability(), 150.0f, 1e-4f);
    TestFalse(TEXT("Reset clears the destroyed state"), ContactModel.IsDestroyed(0));
    return true;
}
#endif
