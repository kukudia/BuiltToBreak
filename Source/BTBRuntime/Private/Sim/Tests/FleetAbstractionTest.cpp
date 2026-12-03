// Covers M9 hysteresis, statistical integration and full-step consistency.
#include "Sim/FleetAbstraction.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Sim;

namespace
{
FAbstractShipState MakeShip(int32 Id, float Health, const FVector& Velocity)
{
    FAbstractShipState Ship;
    Ship.Id = Id;
    Ship.PositionCm = FVector(Id * 1000.0f, 0.0f, 2000.0f);
    Ship.VelocityCmPerSec = Velocity;
    Ship.Health = Health;
    Ship.MaxHealth = Health;
    Ship.AliveParts = 95;
    Ship.TotalParts = 95;
    return Ship;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBFleetAbstractionTest, "BTB.Sim.FleetAbstraction",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBFleetAbstractionTest::RunTest(const FString& Parameters)
{
    FFleetAbstraction Abstration;
    FFleetAbstractionSettings Settings;
    Settings.EnterDistanceCm = 60000.0f;
    Settings.ExitDistanceCm = 30000.0f;
    Settings.StepSeconds = 0.2f;
    Abstration.Configure(Settings);

    TestFalse(TEXT("A near interactive fleet stays fully simulated"), Abstration.ShouldAbstract(70000.0f, true, true));
    TestFalse(TEXT("A visible fleet stays fully simulated"), Abstration.ShouldAbstract(70000.0f, false, false));
    TestTrue(TEXT("A far offscreen idle fleet may abstract"), Abstration.ShouldAbstract(70000.0f, true, false));
    TestTrue(TEXT("Hysteresis keeps a fleet abstract at mid distance"), !Abstration.ShouldResume(45000.0f, true, false));
    TestTrue(TEXT("Below the exit distance the fleet resumes"), Abstration.ShouldResume(25000.0f, true, false));
    TestTrue(TEXT("Interaction immediately resumes the fleet"), Abstration.ShouldResume(45000.0f, true, true));

    TArray<FAbstractShipState> Ships;
    for (int32 Index = 0; Index < 10; ++Index)
    {
        Ships.Add(MakeShip(Index, 1000.0f, FVector(500.0f, 100.0f * Index, 0.0f)));
    }
    Abstration.SetShips(Ships);
    TestEqual(TEXT("The fleet starts at full health"), Abstration.GetHealthFraction(), 1.0f, 1e-5f);

    // Reference full simulation at 60 Hz with a constant rate.
    float FullHealth[10];
    FVector FullPositions[10];
    for (int32 Index = 0; Index < Ships.Num(); ++Index)
    {
        FullHealth[Index] = 1000.0f;
        FullPositions[Index] = Ships[Index].PositionCm;
    }
    const float DamagePerSecond = 75.0f;
    const float Duration = 10.0f;
    const float Dt = 1.0f / 60.0f;
    for (float Time = 0.0f; Time < Duration; Time += Dt)
    {
        const float Step = FMath::Min(Dt, Duration - Time);
        for (int32 Index = 0; Index < Ships.Num(); ++Index)
        {
            FullPositions[Index] += Ships[Index].VelocityCmPerSec * Step;
            FullHealth[Index] = IntegrateHealth(FullHealth[Index], DamagePerSecond, Step);
        }
    }

    Abstration.AdvanceTimeSkip(Duration, DamagePerSecond);
    for (int32 Index = 0; Index < Abstration.GetShips().Num(); ++Index)
    {
        const FAbstractShipState& Ship = Abstration.GetShips()[Index];
        TestTrue(TEXT("Statistical position matches the full path"),
            Ship.PositionCm.Equals(FullPositions[Index], 1.0f));
        TestTrue(TEXT("Statistical health matches the full path"),
            FMath::IsNearlyEqual(Ship.Health, FullHealth[Index], 0.1f));
    }
    TestTrue(TEXT("The time skip advances in fixed steps"), Abstration.GetStepCount() > 0);

    // Same initial state and same inputs must produce exactly the same result.
    FFleetAbstraction Repeat;
    Repeat.Configure(Settings);
    Repeat.SetShips(Ships);
    Repeat.AdvanceTimeSkip(Duration, DamagePerSecond);
    TestEqual(TEXT("Repeated abstraction has the same health"), Repeat.GetHealthFraction(),
        Abstration.GetHealthFraction(), 1e-6f);
    TestEqual(TEXT("Repeated abstraction has the same parts"), Repeat.GetAliveParts(), Abstration.GetAliveParts());

    // A lethal rate clears alive parts at the same time the full path reaches zero.
    FFleetAbstraction Lethal;
    Lethal.Configure(Settings);
    Lethal.SetShips(Ships);
    Lethal.AdvanceTimeSkip(5.0f, 500.0f);
    TestEqual(TEXT("Lethal damage clears alive parts"), Lethal.GetAliveParts(), 0);
    TestEqual(TEXT("Lethal damage clamps health at zero"), Lethal.GetHealthFraction(), 0.0f);
    return true;
}
#endif
