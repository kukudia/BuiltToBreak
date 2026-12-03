// Covers the ported throttle ramp, brake hysteresis, turning detection and capacity caching.
#include "Flight/PropulsionControl.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Flight;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBPropulsionTest, "BTB.Flight.Propulsion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBPropulsionTest::RunTest(const FString& Parameters)
{
    constexpr float DeltaTime = 1.0f / 60.0f;
    int32 CapacityCalls = 0;
    const auto ConstantCapacity = [&CapacityCalls](float Value)
    {
        return [&CapacityCalls, Value](const FVector&)
        {
            ++CapacityCalls;
            return Value;
        };
    };

    FPropulsionControl Control;
    FPropulsionCommand Command = Control.Evaluate(FVector::ZeroVector, FVector(500, 0, 0), FVector(1, 0, 0), false,
        500.0f, 5.0f, DeltaTime, 0.0f, ConstantCapacity(1000.0f));
    TestTrue(TEXT("Throttle points along the reference"), Command.Direction.Equals(FVector(1, 0, 0), 0.001));
    TestEqual(TEXT("Throttle ramps at the response rate"), Command.Throttle, 5.0f / 60.0f, 0.0001f);
    TestFalse(TEXT("Cruising does not brake"), Command.bBraking);

    Command = Control.Evaluate(FVector::ZeroVector, FVector(500, 0, 0), FVector(1, 0, 0), false, 500.0f, 5.0f,
        DeltaTime, 0.0f, ConstantCapacity(1000.0f));
    TestEqual(TEXT("Throttle keeps ramping"), Command.Throttle, 10.0f / 60.0f, 0.0001f);
    TestEqual(TEXT("Capacity is cached for one direction"), CapacityCalls, 1);

    // A zero reference stops the nozzles and keeps the fallback heading.
    Command = Control.Evaluate(FVector::ZeroVector, FVector::ZeroVector, FVector(0, 1, 0), false, 500.0f, 5.0f,
        DeltaTime, 0.0f, ConstantCapacity(1000.0f));
    TestEqual(TEXT("Stopping zeroes the throttle"), Command.Throttle, 0.0f, 0.0001f);
    TestTrue(TEXT("Stopping keeps the fallback heading"), Command.Direction.Equals(FVector(0, 1, 0), 0.001));
    TestFalse(TEXT("Stopping does not count as braking"), Command.bBraking);

    // An explicit brake request above the target speed reverses the nozzles.
    Control.Reset();
    Command = Control.Evaluate(FVector(1000, 0, 0), FVector::ZeroVector, FVector(1, 0, 0), false, 500.0f, 5.0f,
        DeltaTime, 0.0f, ConstantCapacity(1000.0f));
    TestTrue(TEXT("Moving with no reference brakes"), Command.bBraking);
    TestTrue(TEXT("Braking points against the velocity"), Command.Direction.Equals(FVector(-1, 0, 0), 0.001));
    TestEqual(TEXT("Braking ignores the response ramp"), Command.Throttle, 0.5f, 0.0001f);

    // Overspeed hysteresis: the idle margin is wider than the braking margin.
    Control.Reset();
    Command = Control.Evaluate(FVector(600, 0, 0), FVector(500, 0, 0), FVector(1, 0, 0), false, 500.0f, 5.0f,
        DeltaTime, 0.0f, ConstantCapacity(1000.0f));
    TestTrue(TEXT("Overspeed beyond the idle margin brakes"), Command.bBraking);
    Command = Control.Evaluate(FVector(550, 0, 0), FVector(500, 0, 0), FVector(1, 0, 0), false, 500.0f, 5.0f,
        DeltaTime, 0.0f, ConstantCapacity(1000.0f));
    TestTrue(TEXT("Braking persists inside the narrower margin"), Command.bBraking);
    Command = Control.Evaluate(FVector(510, 0, 0), FVector(500, 0, 0), FVector(1, 0, 0), false, 500.0f, 5.0f,
        DeltaTime, 0.0f, ConstantCapacity(1000.0f));
    TestFalse(TEXT("Braking releases below the braking margin"), Command.bBraking);

    FPropulsionControl Fresh;
    Command = Fresh.Evaluate(FVector(550, 0, 0), FVector(500, 0, 0), FVector(1, 0, 0), false, 500.0f, 5.0f,
        DeltaTime, 0.0f, ConstantCapacity(1000.0f));
    TestFalse(TEXT("A fresh controller does not brake inside the idle margin"), Command.bBraking);

    // A large heading error turns the nozzles toward the merged acceleration.
    Control.Reset();
    Command = Control.Evaluate(FVector(0, 500, 0), FVector(500, 0, 0), FVector(1, 0, 0), false, 500.0f, 5.0f,
        DeltaTime, 0.0f, ConstantCapacity(1000.0f));
    TestTrue(TEXT("Turning points diagonally"), Command.Direction.Equals(FVector(1.0 / FMath::Sqrt(2.0),
        -1.0 / FMath::Sqrt(2.0), 0.0), 0.001));
    Command = Control.Evaluate(FVector(450, -50, 0), FVector(500, 0, 0), FVector(1, 0, 0), false, 500.0f, 5.0f,
        DeltaTime, 0.0f, ConstantCapacity(1000.0f));
    TestTrue(TEXT("Turning releases inside the exit angle"),
        Command.Direction.Equals(FVector(1, 0, 0), 0.01) || Command.Direction.X > 0.999f);

    // Response zero holds the throttle at zero, and an unpowered thruster set still requests full throttle.
    Control.Reset();
    Command = Control.Evaluate(FVector::ZeroVector, FVector(500, 0, 0), FVector(1, 0, 0), false, 500.0f, 0.0f,
        DeltaTime, 0.0f, ConstantCapacity(1000.0f));
    TestEqual(TEXT("Zero response keeps the throttle closed"), Command.Throttle, 0.0f, 0.0001f);
    Control.Reset();
    Command = Control.Evaluate(FVector::ZeroVector, FVector(500, 0, 0), FVector(1, 0, 0), false, 500.0f, 5.0f,
        DeltaTime, 0.0f, ConstantCapacity(0.0f));
    TestEqual(TEXT("An unpowered set still requests full thrust"), Command.Throttle, 5.0f / 60.0f, 0.0001f);

    // Braking memory clears on reset.
    Control.Reset();
    TestFalse(TEXT("Reset releases the brake"), Control.IsBraking());
    TestEqual(TEXT("Reset closes the throttle"), Control.GetThrottle(), 0.0f, 0.0001f);
    return true;
}
#endif
