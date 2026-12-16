// Covers the hover PID, gravity compensation, tilt and thruster allocation ported from the Unity flight code.
#include "Flight/HoverControl.h"
#include "Flight/HoverThrust.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Flight;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBHoverControlTest, "BTB.Flight.HoverControl",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBHoverControlTest::RunTest(const FString& Parameters)
{
    FHoverControlSolver Solver;
    Solver.Reset();
    TestEqual(TEXT("Cleared height PID starts from a zero integral"), Solver.StepHeight(2.0f, 1.0f, 1.0f, 1.0f, 0.5f),
        7.0f, 0.001f);

    Solver.Reset();
    TestEqual(TEXT("First height step includes the derivative kick"),
        Solver.StepHeight(5.0f, 100.0f, 10.0f, 1.0f, 0.02f), 751.0f, 0.001f);
    TestEqual(TEXT("Second height step integrates and differentiates"),
        Solver.StepHeight(3.0f, 100.0f, 10.0f, 1.0f, 0.02f), 201.6f, 0.001f);
    TestEqual(TEXT("Third height step carries the integral"),
        Solver.StepHeight(0.0f, 100.0f, 10.0f, 1.0f, 0.02f), -148.4f, 0.001f);
    Solver.Reset();
    TestEqual(TEXT("Reset clears the accumulated integral"),
        Solver.StepHeight(0.0f, 100.0f, 10.0f, 1.0f, 0.02f), 0.0f, 0.001f);

    // Gravity compensation ramps in over the tolerance and never exceeds the full weight force.
    TestEqual(TEXT("No compensation at the target"),
        FHoverControlSolver::CalculateGravityCompensation(1000.0f, 981.0f, 1.0f, 0.0f, 10.0f), 0.0f, 0.001f);
    TestEqual(TEXT("Half the tolerance carries half the weight"),
        FHoverControlSolver::CalculateGravityCompensation(1000.0f, 981.0f, 1.0f, 5.0f, 10.0f), 490500.0f, 0.01f);
    TestEqual(TEXT("Full tolerance cancels the full weight"),
        FHoverControlSolver::CalculateGravityCompensation(1000.0f, 981.0f, 1.0f, 20.0f, 10.0f), 981000.0f, 0.01f);
    TestEqual(TEXT("Compensation factor scales the weight"),
        FHoverControlSolver::CalculateGravityCompensation(1000.0f, 981.0f, 0.5f, 20.0f, 10.0f), 490500.0f, 0.01f);
    TestEqual(TEXT("Zero tolerance still reaches full weight"),
        FHoverControlSolver::CalculateGravityCompensation(1000.0f, 981.0f, 1.0f, 1.0f, 0.0f), 981000.0f, 0.01f);

    const float MaxTiltCos = FMath::Cos(FMath::DegreesToRadians(15.0f));
    TestFalse(TEXT("Upright body needs no tilt correction"),
        FHoverControlSolver::CalculateTilt(FVector::UpVector, FVector::ZeroVector, MaxTiltCos, 8.0f, 2.0f).IsActive());
    const FVector TiltedUp = FVector::UpVector.RotateAngleAxis(30.0f, FVector::ForwardVector);
    const FHoverTiltCorrection Tilt = FHoverControlSolver::CalculateTilt(TiltedUp, FVector(-2, 0, 0),
        MaxTiltCos, 8.0f, 2.0f);
    TestTrue(TEXT("Thirty degrees exceeds the tilt limit"), Tilt.IsActive());
    TestEqual(TEXT("Tilt force combines angle and angular speed"), Tilt.Force, 8.18879f, 0.001f);
    TestTrue(TEXT("Tilt correction points across the tilt axis"), Tilt.Direction.Equals(FVector(-1, 0, 0), 0.001));
    TestEqual(TEXT("Angular speed alone adds no force when still"),
        FHoverControlSolver::CalculateTilt(TiltedUp, FVector::ZeroVector, MaxTiltCos, 8.0f, 2.0f).Force, 4.18879f,
        0.001f);
    const FVector NearlyUp = FVector::UpVector.RotateAngleAxis(5.0f, FVector::ForwardVector);
    TestFalse(TEXT("Tilt inside the limit is ignored"),
        FHoverControlSolver::CalculateTilt(NearlyUp, FVector::ZeroVector, MaxTiltCos, 8.0f, 2.0f).IsActive());

    // Slerp toward upright over one step, then convert to a rate scaled by efficiency.
    const FQuat Tilt20 = FQuat(FVector::ForwardVector, FMath::DegreesToRadians(20.0f));
    const FVector TiltedUp20 = Tilt20.RotateVector(FVector::UpVector);
    FVector Stabilization = FVector::ZeroVector;
    if (!TestTrue(TEXT("Tilted body requests stabilization"),
        FHoverControlSolver::TryCalculateAngularVelocity(Tilt20, TiltedUp20, 5.0f, 0.02f, 0.8f, Stabilization)))
    {
        return false;
    }
    TestEqual(TEXT("Stabilization follows slerp, step and efficiency"), static_cast<float>(Stabilization.X), -1.39626f,
        0.001f);
    TestEqual(TEXT("Stabilization stays on the tilt axis (Y)"), static_cast<float>(Stabilization.Y), 0.0f, 0.0001f);
    TestEqual(TEXT("Stabilization stays on the tilt axis (Z)"), static_cast<float>(Stabilization.Z), 0.0f, 0.0001f);
    TestTrue(TEXT("Low efficiency scales stabilization"),
        FHoverControlSolver::TryCalculateAngularVelocity(Tilt20, TiltedUp20, 5.0f, 0.02f, 0.4f, Stabilization) &&
        FMath::IsNearlyEqual(static_cast<float>(Stabilization.X), -0.69813f, 0.001f));
    TestFalse(TEXT("Upright body needs no stabilization"),
        FHoverControlSolver::TryCalculateAngularVelocity(FQuat::Identity, FVector::UpVector, 5.0f, 0.02f, 1.0f,
            Stabilization));
    TestFalse(TEXT("Smoothing off skips stabilization"),
        FHoverControlSolver::TryCalculateAngularVelocity(Tilt20, TiltedUp20, 0.0f, 0.02f, 1.0f, Stabilization));

    // Heading capture: the first call stores the heading, later calls blend back toward it.
    Solver.Reset();
    TestEqual(TEXT("Heading capture blends out the initial yaw rate"),
        Solver.StepHeading(FVector::ForwardVector, 0.5f, 5.0f, 0.02f, 1.0f), 0.452419f, 0.001f);
    const FVector Yawed10 = FVector::ForwardVector.RotateAngleAxis(10.0f, FVector::UpVector);
    TestEqual(TEXT("Heading error drives a corrective yaw rate"),
        Solver.StepHeading(Yawed10, 0.5f, 5.0f, 0.02f, 1.0f), 0.419205f, 0.001f);
    TestEqual(TEXT("Zero efficiency releases correction"), Solver.StepHeading(Yawed10, 0.5f, 5.0f, 0.02f, 0.0f),
        0.5f, 0.001f);
    TestEqual(TEXT("Response 0 releases the captured heading"),
        Solver.StepHeading(FVector::ForwardVector, 0.7f, 0.0f, 0.02f, 1.0f), 0.7f, 0.001f);
    TestEqual(TEXT("Vertical forward releases the captured heading"),
        Solver.StepHeading(FVector::UpVector, 0.7f, 5.0f, 0.02f, 1.0f), 0.7f, 0.001f);

    Solver.Reset();
    const FVector Back170 = FVector::ForwardVector.RotateAngleAxis(170.0f, FVector::UpVector);
    Solver.StepHeading(Back170, 0.0f, 5.0f, 0.02f, 1.0f);
    const FVector BackMinus170 = FVector::ForwardVector.RotateAngleAxis(-170.0f, FVector::UpVector);
    const float Wrapped = Solver.StepHeading(BackMinus170, 0.0f, 5.0f, 0.02f, 1.0f);
    TestTrue(TEXT("Heading correction takes the short way around the wrap"), Wrapped < 0.0f);
    TestEqual(TEXT("Wrapped correction keeps its magnitude"), Wrapped, -0.066436f, 0.001f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBMeasuredHeightHoldTest, "BTB.Flight.MeasuredHeightHold",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBMeasuredHeightHoldTest::RunTest(const FString&)
{
    using BTB::Flight::FHoverControlSolver;
    FHoverControlSolver Solver;
    constexpr float Mass = 30.0f, Gravity = 980.0f, Limit = 90000.0f, Dt = 0.02f;
    const auto Step = [&](float Error, float Speed)
    {
        return Solver.StepMeasuredHeight(Error, Speed, Mass, Gravity, 1.0f, 0.5f * Mass, 0.1f, 2.0f, Limit, Dt);
    };
    TestEqual(TEXT("At rest on target, thrust balances gravity"), Step(0.0f, 0.0f), Mass * Gravity);
    TestTrue(TEXT("Measured upward speed immediately reduces lift"), Step(0.0f, 100.0f) < Mass * Gravity);
    TestTrue(TEXT("Measured downward speed immediately increases lift"), Step(0.0f, -100.0f) > Mass * Gravity);
    for (int32 I = 0; I < 1000; ++I) { Step(100000.0f, 0.0f); }
    TestEqual(TEXT("Saturated lift does not wind up the integrator"), Step(0.0f, 0.0f), Mass * Gravity);
    float Z = 0.0f, V = 600.0f;
    for (int32 I = 0; I < 500; ++I)
    {
        const float A = Step(-Z, V) / Mass - Gravity;
        V += A * Dt;
        Z += V * Dt;
    }
    TestTrue(TEXT("Released climb returns near the original altitude"), FMath::Abs(Z) < 100.0f && FMath::Abs(V) < 50.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBHoverThrustTest, "BTB.Flight.HoverThrust",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBHoverThrustTest::RunTest(const FString& Parameters)
{
    TArray<FHoverThruster> Thrusters;
    FHoverThruster Small;
    Small.MaxThrust = 100.0f;
    FHoverThruster Medium;
    Medium.MaxThrust = 200.0f;
    FHoverThruster Large;
    Large.MaxThrust = 300.0f;
    Thrusters = {Small, Medium, Large};

    TArray<float> Thrust;
    const FHoverTiltCorrection NoTilt;
    AllocateHoverThrust(Thrusters, FVector::ZeroVector, FVector::UpVector, 600.0f, 100.0f, 600.0f, NoTilt, Thrust);
    TestEqual(TEXT("Allocation returns one value per thruster"), Thrust.Num(), 3);
    TestEqual(TEXT("Full lift follows the thrust ratio"), Thrust[0], 100.0f, 0.001f);
    TestEqual(TEXT("Medium thruster takes twice the small one"), Thrust[1], 200.0f, 0.001f);
    TestEqual(TEXT("Large thruster takes three times the small one"), Thrust[2], 300.0f, 0.001f);

    AllocateHoverThrust(Thrusters, FVector::ZeroVector, FVector::UpVector, 600.0f, 100.0f, 300.0f, NoTilt, Thrust);
    TestEqual(TEXT("Half lift keeps the ratio (small)"), Thrust[0], 50.0f, 0.001f);
    TestEqual(TEXT("Half lift keeps the ratio (medium)"), Thrust[1], 100.0f, 0.001f);
    TestEqual(TEXT("Half lift keeps the ratio (large)"), Thrust[2], 150.0f, 0.001f);

    AllocateHoverThrust(Thrusters, FVector::ZeroVector, FVector::UpVector, 600.0f, 100.0f, -50.0f, NoTilt, Thrust);
    TestTrue(TEXT("Negative height command produces no thrust"), Thrust[0] == 0.0f && Thrust[1] == 0.0f &&
        Thrust[2] == 0.0f);

    AllocateHoverThrust(Thrusters, FVector::ZeroVector, FVector::UpVector, 600.0f, 100.0f, 5000.0f, NoTilt, Thrust);
    TestTrue(TEXT("Excess lift clamps at every maximum"), Thrust[0] == 100.0f && Thrust[1] == 200.0f &&
        Thrust[2] == 300.0f);

    Thrusters[1].bActive = false;
    AllocateHoverThrust(Thrusters, FVector::ZeroVector, FVector::UpVector, 600.0f, 100.0f, 300.0f, NoTilt, Thrust);
    TestEqual(TEXT("Inactive thruster receives nothing"), Thrust[1], 0.0f);
    TestEqual(TEXT("Inactive thruster does not redistribute its share (small)"), Thrust[0], 50.0f, 0.001f);
    TestEqual(TEXT("Inactive thruster does not redistribute its share (large)"), Thrust[2], 150.0f, 0.001f);

    FHoverThruster Arm;
    Arm.PositionCm = FVector(100, 0, 0);
    Arm.MaxThrust = 1000.0f;
    Thrusters = {Arm};
    FHoverTiltCorrection Tilt;
    Tilt.Force = 10.0f;
    Tilt.Direction = FVector(0, -1, 0);
    AllocateHoverThrust(Thrusters, FVector::ZeroVector, FVector::UpVector, 1000.0f, 100.0f, 0.0f, Tilt, Thrust);
    TestEqual(TEXT("Tilt aid scales with the lever arm"), Thrust[0], 10.0f, 0.001f);
    AllocateHoverThrust(Thrusters, FVector::ZeroVector, FVector::UpVector, 1000.0f, 0.0f, 0.0f, Tilt, Thrust);
    TestEqual(TEXT("Missing lever reference uses unit distance weight"), Thrust[0], 1000.0f, 0.001f);
    Tilt.Direction = FVector(0, 1, 0);
    AllocateHoverThrust(Thrusters, FVector::ZeroVector, FVector::UpVector, 1000.0f, 100.0f, 0.0f, Tilt, Thrust);
    TestEqual(TEXT("Opposing tilt aid is clamped away"), Thrust[0], 0.0f);
    Arm.PositionCm = FVector::ZeroVector;
    Thrusters = {Arm};
    Tilt.Direction = FVector(0, -1, 0);
    AllocateHoverThrust(Thrusters, FVector::ZeroVector, FVector::UpVector, 1000.0f, 100.0f, 0.0f, Tilt, Thrust);
    TestEqual(TEXT("Center-of-mass thruster gets no tilt aid"), Thrust[0], 0.0f);

    TestEqual(TEXT("Power scales the target thrust"), ScaleThrustByPower(100.0f, 0.5f, 100.0f), 50.0f, 0.001f);
    TestEqual(TEXT("Power cannot exceed the component maximum"), ScaleThrustByPower(100.0f, 0.5f, 40.0f), 40.0f,
        0.001f);
    TestEqual(TEXT("Lost power removes thrust"), ScaleThrustByPower(100.0f, 0.0f, 100.0f), 0.0f);
    TestEqual(TEXT("Negative thrust is clamped away"), ScaleThrustByPower(-50.0f, 1.0f, 100.0f), 0.0f);
    TestEqual(TEXT("Missing component maximum clamps to zero"), ScaleThrustByPower(100.0f, 1.0f, -1.0f), 0.0f);

    TestEqual(TEXT("Rate limit ramps up from rest"), StepThrustRateLimit(0.0f, 100.0f, 50.0f, 0.02f), 1.0f, 0.0001f);
    TestEqual(TEXT("Rate limit continues from the last output"), StepThrustRateLimit(1.0f, 100.0f, 50.0f, 0.02f),
        2.0f, 0.0001f);
    TestEqual(TEXT("Rate limit reaches the target exactly"), StepThrustRateLimit(99.5f, 100.0f, 50.0f, 0.02f),
        100.0f, 0.0001f);
    TestEqual(TEXT("Rate limit ramps down"), StepThrustRateLimit(100.0f, 0.0f, 50.0f, 0.02f), 99.0f, 0.0001f);
    TestEqual(TEXT("Zero rate holds the last output"), StepThrustRateLimit(42.0f, 100.0f, 0.0f, 0.02f), 42.0f);
    TestEqual(TEXT("Negative delta time is ignored"), StepThrustRateLimit(42.0f, 100.0f, 50.0f, -0.02f), 42.0f);
    return true;
}
#endif
