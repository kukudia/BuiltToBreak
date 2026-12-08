#include "Combat/ProjectileLead.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBProjectileLeadTest, "BTB.Combat.ProjectileLead",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBProjectileLeadTest::RunTest(const FString&)
{
    using BTB::Combat::ResolveProjectileAim;
    const FVector Origin = FVector::ZeroVector;
    const FVector Target(800, 0, 0);
    TestTrue(TEXT("Crossing target meets the shell after one second"),
        ResolveProjectileAim(Origin, Target, Origin, FVector(0, 600, 0), 1000, 2, 1100)
            .Equals(FVector(800, 600, 0)));
    TestTrue(TEXT("Lateral muzzle motion offsets the aim in the opposite direction"),
        ResolveProjectileAim(Origin, Target, FVector(0, 600, 0), Origin, 1000, 2, 1100)
            .Equals(FVector(800, -600, 0)));
    TestTrue(TEXT("Equal speeds still intersect head on"),
        ResolveProjectileAim(Origin, Target, Origin, FVector(-1000, 0, 0), 1000, 1, 500)
            .Equals(FVector(400, 0, 0)));
    TestTrue(TEXT("The earlier of two positive roots fits the shell lifetime"),
        ResolveProjectileAim(Origin, Target, Origin, FVector(-1500, 0, 0), 1000, 0.4, 500)
            .Equals(FVector(320, 0, 0)));
    TestTrue(TEXT("The actual world path must fit the range even with shared drift"),
        ResolveProjectileAim(Origin, Target, FVector(0, 600, 0), FVector(0, 1200, 0), 1000, 2, 1300)
            .Equals(Target));
    TestTrue(TEXT("No lead when the shell expires before the target crosses"),
        ResolveProjectileAim(Origin, Target, Origin, FVector(0, 600, 0), 1000, 0.9, 1100).Equals(Target));
    TestTrue(TEXT("No lead when the target outruns the shell"),
        ResolveProjectileAim(Origin, Target, Origin, FVector(1500, 600, 0), 1000, 2, 3000).Equals(Target));
    return true;
}
#endif
