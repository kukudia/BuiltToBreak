// Covers the six-direction thrust budget and the horizontal course step ported from the Unity flight code.
#include "Flight/FlightControlMath.h"
#include "Flight/ThrustModel.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Flight;

namespace
{
FThrustSource MakeThruster(EThrusterKind Kind, float MaxThrust, float PowerSupplyEfficiency = 1.0f)
{
    FThrustSource Source;
    Source.Kind = Kind;
    Source.MaxThrust = MaxThrust;
    Source.PowerSupplyEfficiency = PowerSupplyEfficiency;
    return Source;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBThrustModelTest, "BTB.Flight.ThrustModel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBThrustModelTest::RunTest(const FString& Parameters)
{
    TArray<FThrustSource> Sources;
    Sources.Add(MakeThruster(EThrusterKind::Universal, 1000.0f));
    Sources[0].bAlignsToDirection = true;
    TestEqual(TEXT("Steering universal adds its full thrust along any direction"),
        FThrustModel::AvailableAcceleration(Sources, FVector(0, 1, 0), 1000.0f), 1.0f, 0.0001f);

    FThrustSource Main = MakeThruster(EThrusterKind::Main, 1000.0f);
    Main.ThrustAxis = FVector(1, 0, 0);
    Main.NozzleAxis = FVector(1, 0, 0);
    Sources = {Main};
    TestEqual(TEXT("Main thruster matches the requested direction"),
        FThrustModel::AvailableAcceleration(Sources, FVector(1, 0, 0), 1000.0f), 1.0f, 0.0001f);
    TestEqual(TEXT("Main thruster contributes nothing when facing away"),
        FThrustModel::AvailableAcceleration(Sources, FVector(-1, 0, 0), 1000.0f), 0.0f);
    TestEqual(TEXT("Main thruster at 45 degrees keeps the cosine squared"),
        FThrustModel::AvailableAcceleration(Sources, FVector(0.7071068, 0.7071068, 0), 1000.0f), 0.5f, 0.0001f);

    FThrustSource FixedUniversal = MakeThruster(EThrusterKind::Universal, 1000.0f);
    FixedUniversal.NozzleAxis = FVector(0, 1, 0);
    Sources = {FixedUniversal};
    TestEqual(TEXT("Fixed universal full thrust along its nozzle"),
        FThrustModel::AvailableAcceleration(Sources, FVector(0, 1, 0), 1000.0f), 1.0f, 0.0001f);
    TestEqual(TEXT("Fixed universal contributes nothing across its nozzle"),
        FThrustModel::AvailableAcceleration(Sources, FVector(1, 0, 0), 1000.0f), 0.0f);
    TestEqual(TEXT("Fixed universal projects the cosine"),
        FThrustModel::AvailableAcceleration(Sources, FVector(0.7071068, 0.7071068, 0), 1000.0f), 0.7071068f,
        0.0001f);

    Sources = {MakeThruster(EThrusterKind::Hover, 1000.0f)};
    TestEqual(TEXT("Hover thrusters stay out of the cruise budget"),
        FThrustModel::AvailableAcceleration(Sources, FVector(1, 0, 0), 1000.0f), 0.0f);

    Main.bActive = false;
    Sources = {Main};
    TestEqual(TEXT("Inactive thruster contributes nothing"),
        FThrustModel::AvailableAcceleration(Sources, FVector(1, 0, 0), 1000.0f), 0.0f);
    Main.bActive = true;
    Main.bBelongsToUnit = false;
    Sources = {Main};
    TestEqual(TEXT("Foreign thruster contributes nothing"),
        FThrustModel::AvailableAcceleration(Sources, FVector(1, 0, 0), 1000.0f), 0.0f);
    Main.bBelongsToUnit = true;
    Main.PowerSupplyEfficiency = 0.5f;
    Sources = {Main};
    TestEqual(TEXT("Confirmed power scales the available thrust"),
        FThrustModel::AvailableAcceleration(Sources, FVector(1, 0, 0), 1000.0f), 0.5f, 0.0001f);
    Main.PowerSupplyEfficiency = -1.0f;
    Sources = {Main};
    TestEqual(TEXT("Negative supply efficiency is clamped away"),
        FThrustModel::AvailableAcceleration(Sources, FVector(1, 0, 0), 1000.0f), 0.0f);
    Main.PowerSupplyEfficiency = 1.0f;
    Main.MaxThrust = -500.0f;
    Sources = {Main};
    TestEqual(TEXT("Negative maximum thrust contributes nothing"),
        FThrustModel::AvailableAcceleration(Sources, FVector(1, 0, 0), 1000.0f), 0.0f);
    Main.MaxThrust = 1000.0f;
    Sources = {Main};
    TestEqual(TEXT("Massless input uses the source's 0.01 mass floor"),
        FThrustModel::AvailableAcceleration(Sources, FVector(1, 0, 0), 0.0f), 100000.0f, 0.1f);

    FThrustSource Omni = MakeThruster(EThrusterKind::Universal, 500.0f);
    Omni.bAlignsToDirection = true;
    Sources = {Main, Omni};
    TestEqual(TEXT("Sources sum into one budget"),
        FThrustModel::AvailableAcceleration(Sources, FVector(1, 0, 0), 1000.0f), 1.5f, 0.0001f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBCourseTest, "BTB.Flight.Course",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBCourseTest::RunTest(const FString& Parameters)
{
    const FVector Turned = FFlightControlMath::StepCourse(FVector(1000, 0, 0), FVector(0, 1000, 0), 90.0f, 0.0f,
        0.02f);
    TestEqual(TEXT("Course turn keeps the current speed"), Turned.Size(), 1000.0, 0.01);
    TestEqual(TEXT("Course turn advances along X"), Turned.X, 999.5066, 0.01);
    TestEqual(TEXT("Course turn advances toward the desired heading"), Turned.Y, 31.4108, 0.01);

    const FVector Slowed = FFlightControlMath::StepCourse(FVector(1000, 0, 0), FVector::ZeroVector, 0.0f, 500.0f,
        0.02f);
    TestTrue(TEXT("Stopping decelerates by the acceleration limit"), Slowed.Equals(FVector(990, 0, 0), 0.01));

    const FVector Started = FFlightControlMath::StepCourse(FVector::ZeroVector, FVector(0, 1000, 0), 0.0f, 500.0f,
        0.02f);
    TestTrue(TEXT("Starting from rest heads along the desired course"), Started.Equals(FVector(0, 10, 0), 0.01));

    const FVector CompletedTurn = FFlightControlMath::StepCourse(FVector(1000, 0, 0), FVector(0, 1000, 0), 90.0f,
        0.0f, 1.0f);
    TestTrue(TEXT("A full turn window reaches the desired heading"),
        CompletedTurn.Equals(FVector(0, 1000, 0), 0.01));

    const FVector Held = FFlightControlMath::StepCourse(FVector(1000, 0, 0), FVector(0, 1000, 0), 0.0f, 0.0f, 0.02f);
    TestTrue(TEXT("Zero turn rate holds the current heading"), Held.Equals(FVector(1000, 0, 0), 0.01));

    const FVector FlatTurn = FFlightControlMath::StepCourse(FVector(1000, 0, 500), FVector(0, 1000, -500), 90.0f,
        0.0f, 0.02f);
    TestTrue(TEXT("Course steps ignore vertical components"), FlatTurn.Equals(Turned, 0.01));

    TestEqual(TEXT("Response blend matches the source curve"), FFlightControlMath::ResponseBlend(5.0f, 0.02f),
        0.0951626f, 0.0001f);
    TestEqual(TEXT("Zero response freezes the blend"), FFlightControlMath::ResponseBlend(0.0f, 0.02f), 0.0f);
    TestEqual(TEXT("Negative time freezes the blend"), FFlightControlMath::ResponseBlend(5.0f, -0.02f), 0.0f);
    return true;
}
#endif
