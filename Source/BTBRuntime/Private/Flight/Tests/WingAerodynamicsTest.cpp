// Verifies low-speed cutoff, lift and drag direction, stall fade, and additive wing area.
#include "Flight/WingAerodynamics.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWingAerodynamicsTest, "BTB.Flight.WingAerodynamics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBWingAerodynamicsTest::RunTest(const FString& Parameters)
{
    BTB::Flight::FWingAerodynamicsInput Input;
    Input.LocalVelocityCmPerSec = FVector(2000.0, 0.0, 0.0);
    Input.AreaM2 = 2.0f;
    Input.LiftSlopePerRadian = 4.0f;
    Input.IncidenceRadians = FMath::DegreesToRadians(4.0f);
    Input.MaximumLiftCoefficient = 1.2f;
    Input.DragCoefficient = 0.08f;
    Input.StallAngleRadians = FMath::DegreesToRadians(24.0f);

    const auto Cruise = BTB::Flight::FWingAerodynamics::Evaluate(Input);
    TestTrue(TEXT("Positive incidence produces upward lift"), Cruise.LocalForceKgCmPerSecSquared.Z > 0.0);
    TestTrue(TEXT("Drag opposes forward motion"), Cruise.LocalForceKgCmPerSecSquared.X < 0.0);
    TestTrue(TEXT("Cruise lift coefficient is positive"), Cruise.LiftCoefficient > 0.0f);

    Input.LocalVelocityCmPerSec.X = 25.0;
    TestTrue(TEXT("Below minimum airspeed produces no force"),
        BTB::Flight::FWingAerodynamics::Evaluate(Input).LocalForceKgCmPerSecSquared.IsNearlyZero());

    Input.LocalVelocityCmPerSec.X = 2000.0;
    Input.IncidenceRadians = FMath::DegreesToRadians(50.0f);
    const auto Stalled = BTB::Flight::FWingAerodynamics::Evaluate(Input);
    TestTrue(TEXT("Stall reduces lift"), Stalled.LiftCoefficient < Cruise.LiftCoefficient);
    TestTrue(TEXT("Stall does not reverse drag"), Stalled.LocalForceKgCmPerSecSquared.X < 0.0);

    const float MaxDeflection = FMath::DegreesToRadians(14.0f);
    const float RightWing = BTB::Flight::FWingSurfaceControl::TargetDeflectionRadians(1.0f, 1.0f,
        MaxDeflection, true);
    const float LeftWing = BTB::Flight::FWingSurfaceControl::TargetDeflectionRadians(1.0f, -1.0f,
        MaxDeflection, true);
    TestTrue(TEXT("Roll drives opposite aileron angles"), RightWing < 0.0f && LeftWing > 0.0f);
    TestEqual(TEXT("A wing without a powered controller cannot deflect"),
        BTB::Flight::FWingSurfaceControl::TargetDeflectionRadians(1.0f, 1.0f, MaxDeflection, false), 0.0f);

    Input.IncidenceRadians = Cruise.AngleOfAttackRadians;
    Input.AreaM2 *= 2.0f;
    const auto DoubledArea = BTB::Flight::FWingAerodynamics::Evaluate(Input);
    TestEqual(TEXT("Doubling wing area doubles lift"), DoubledArea.LocalForceKgCmPerSecSquared.Z,
        Cruise.LocalForceKgCmPerSecSquared.Z * 2.0, 0.1);
    return true;
}
#endif
