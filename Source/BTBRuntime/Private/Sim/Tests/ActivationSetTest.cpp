// Covers the six wake reasons, sleep gating, hysteresis, slot reuse and static handling.
#include "Sim/ActivationSet.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Sim;

namespace
{
FActivationSettings QuietSettings()
{
    FActivationSettings Settings;
    Settings.SleepSpeedCmPerSec = 1.0f;
    Settings.SleepDistanceCm = 30000.0f;
    Settings.WakeDistanceCm = 28000.0f;
    Settings.SleepDelaySeconds = 1.0f;
    return Settings;
}

FActivationInput FarQuiet()
{
    FActivationInput Input;
    Input.SpeedCmPerSec = 0.0f;
    Input.DistanceToPlayerCm = 40000.0f;
    return Input;
}

void SleepSlot(FActivationSet& Set, TArray<FActivationInput>& Inputs, int32 Slot)
{
    Inputs.SetNum(FMath::Max(Inputs.Num(), Slot + 1));
    Inputs[Slot] = FarQuiet();
    Set.Step(Inputs, 1.0f);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBActivationSetTest, "BTB.Sim.Activation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBActivationSetTest::RunTest(const FString& Parameters)
{
    FActivationSet Set(4, QuietSettings());
    const int32 First = Set.RegisterUnit();
    const int32 Second = Set.RegisterUnit();
    TestEqual(TEXT("Slots are allocated in order"), First, 0);
    TestEqual(TEXT("Second slot follows the first"), Second, 1);
    TestEqual(TEXT("Registered count"), Set.GetRegisteredCount(), 2);
    TestEqual(TEXT("New units simulate"), Set.GetActiveCount(), 2);
    TestTrue(TEXT("New unit reports active"), Set.GetState(First) == EUnitState::Active);

    TArray<FActivationInput> Inputs;
    Inputs.SetNum(4);
    for (FActivationInput& Input : Inputs)
    {
        Input = FarQuiet();
    }
    Set.Step(Inputs, 0.6f);
    TestTrue(TEXT("Quiet time below the delay keeps the unit active"), Set.GetState(First) == EUnitState::Active);
    Set.Step(Inputs, 0.6f);
    TestTrue(TEXT("Quiet time past the delay sleeps the unit"), Set.GetState(First) == EUnitState::Sleeping);
    TestTrue(TEXT("Second unit sleeps too"), Set.GetState(Second) == EUnitState::Sleeping);
    TestEqual(TEXT("Sleeping units leave the active count"), Set.GetActiveCount(), 0);
    TestFalse(TEXT("Sleeping units do not simulate"), Set.ShouldSimulate(First));

    // Every active condition keeps a quiet unit awake.
    const auto StaysAwake = [](FActivationInput Input)
    {
        FActivationSet Gate(1, QuietSettings());
        TArray<FActivationInput> GateInputs;
        GateInputs.SetNum(1);
        Gate.RegisterUnit();
        GateInputs[0] = Input;
        Gate.Step(GateInputs, 2.0f);
        return Gate.GetState(0) == EUnitState::Active;
    };
    FActivationInput Fast = FarQuiet();
    Fast.SpeedCmPerSec = 5.0f;
    TestTrue(TEXT("Movement blocks sleep"), StaysAwake(Fast));
    FActivationInput Near = FarQuiet();
    Near.DistanceToPlayerCm = 29000.0f;
    TestTrue(TEXT("Distance inside the sleep threshold blocks sleep"), StaysAwake(Near));
    FActivationInput InRange = FarQuiet();
    InRange.bInWeaponRange = true;
    TestTrue(TEXT("Weapon range blocks sleep"), StaysAwake(InRange));
    FActivationInput Orders = FarQuiet();
    Orders.bHasPendingOrders = true;
    TestTrue(TEXT("Pending orders block sleep"), StaysAwake(Orders));
    FActivationInput Damaged = FarQuiet();
    Damaged.bDamaged = true;
    TestTrue(TEXT("Damage blocks sleep"), StaysAwake(Damaged));

    // Each of the six reasons wakes a sleeping unit and is recorded.
    const auto WakeWith = [](auto Change)
    {
        FActivationSet WakeSet(1, QuietSettings());
        TArray<FActivationInput> WakeInputs;
        WakeInputs.SetNum(1);
        WakeSet.RegisterUnit();
        SleepSlot(WakeSet, WakeInputs, 0);
        Change(WakeInputs[0]);
        WakeSet.Step(WakeInputs, 0.016f);
        return WakeSet;
    };
    {
        const FActivationSet Woken = WakeWith([](FActivationInput& Input) { Input.bDamaged = true; });
        TestTrue(TEXT("Damage wakes the unit"), Woken.GetState(0) == EUnitState::Active);
        TestTrue(TEXT("Damage is the recorded reason"), Woken.GetLastWakeReason(0) == EWakeReason::Damage);
        TestEqual(TEXT("Damage wake counted"), Woken.GetWakeCount(EWakeReason::Damage), 1);
    }
    {
        const FActivationSet Woken = WakeWith([](FActivationInput& Input) { Input.DistanceToPlayerCm = 28000.0f; });
        TestTrue(TEXT("Player proximity wakes the unit"), Woken.GetState(0) == EUnitState::Active);
        TestTrue(TEXT("Proximity is the recorded reason"),
            Woken.GetLastWakeReason(0) == EWakeReason::PlayerProximity);
    }
    {
        const FActivationSet Woken = WakeWith([](FActivationInput& Input) { Input.bInWeaponRange = true; });
        TestTrue(TEXT("Weapon range wakes the unit"), Woken.GetState(0) == EUnitState::Active);
        TestTrue(TEXT("Weapon range is the recorded reason"),
            Woken.GetLastWakeReason(0) == EWakeReason::WeaponRange);
    }
    {
        const FActivationSet Woken = WakeWith([](FActivationInput& Input) { Input.bHasPendingOrders = true; });
        TestTrue(TEXT("Order change wakes the unit"), Woken.GetState(0) == EUnitState::Active);
        TestTrue(TEXT("Order change is the recorded reason"),
            Woken.GetLastWakeReason(0) == EWakeReason::OrderChange);
    }
    {
        FActivationSet WakeSet(1, QuietSettings());
        TArray<FActivationInput> WakeInputs;
        WakeInputs.SetNum(1);
        WakeSet.RegisterUnit();
        SleepSlot(WakeSet, WakeInputs, 0);
        TestTrue(TEXT("Neighbor event queues"), WakeSet.QueueWake(0, EWakeReason::NeighborStateChange));
        TestTrue(TEXT("Queued events wait for the next step"), WakeSet.GetState(0) == EUnitState::Sleeping);
        WakeSet.Step(WakeInputs, 0.016f);
        TestTrue(TEXT("Neighbor state change wakes the unit"), WakeSet.GetState(0) == EUnitState::Active);
        TestTrue(TEXT("Neighbor change is the recorded reason"),
            WakeSet.GetLastWakeReason(0) == EWakeReason::NeighborStateChange);
        TestEqual(TEXT("Neighbor wake counted"), WakeSet.GetWakeCount(EWakeReason::NeighborStateChange), 1);
    }
    {
        FActivationSet WakeSet(2, QuietSettings());
        TArray<FActivationInput> WakeInputs;
        WakeInputs.SetNum(2);
        WakeSet.RegisterUnit();
        WakeSet.RegisterUnit();
        SleepSlot(WakeSet, WakeInputs, 0);
        SleepSlot(WakeSet, WakeInputs, 1);
        WakeSet.EndTimeSkip();
        WakeSet.Step(WakeInputs, 0.016f);
        TestTrue(TEXT("Time skip end wakes both units"), WakeSet.GetState(0) == EUnitState::Active &&
            WakeSet.GetState(1) == EUnitState::Active);
        TestTrue(TEXT("Time skip reason recorded"), WakeSet.GetLastWakeReason(0) == EWakeReason::TimeSkipEnd);
        TestEqual(TEXT("Time skip wakes counted"), WakeSet.GetWakeCount(EWakeReason::TimeSkipEnd), 2);
    }

    // Immediate wake skips the queue.
    {
        FActivationSet WakeSet(1, QuietSettings());
        TArray<FActivationInput> WakeInputs;
        WakeInputs.SetNum(1);
        WakeSet.RegisterUnit();
        SleepSlot(WakeSet, WakeInputs, 0);
        TestTrue(TEXT("Immediate wake transitions at once"), WakeSet.Wake(0, EWakeReason::Damage));
        TestTrue(TEXT("Immediate wake reaches active"), WakeSet.GetState(0) == EUnitState::Active);
        TestFalse(TEXT("Immediate wake on an active unit reports no transition"),
            WakeSet.Wake(0, EWakeReason::Damage));
    }

    // Sleep distance vs wake distance keeps the edge from flapping.
    {
        FActivationSet Hysteresis(1, QuietSettings());
        TArray<FActivationInput> HysteresisInputs;
        HysteresisInputs.SetNum(1);
        Hysteresis.RegisterUnit();
        HysteresisInputs[0] = FarQuiet();
        HysteresisInputs[0].DistanceToPlayerCm = 29000.0f;
        Hysteresis.Step(HysteresisInputs, 2.0f);
        TestTrue(TEXT("Distance inside the sleep threshold stays active"), Hysteresis.GetState(0) == EUnitState::Active);
        HysteresisInputs[0].DistanceToPlayerCm = 30000.0f;
        Hysteresis.Step(HysteresisInputs, 2.0f);
        TestTrue(TEXT("Distance at the sleep threshold sleeps"), Hysteresis.GetState(0) == EUnitState::Sleeping);
        HysteresisInputs[0].DistanceToPlayerCm = 28001.0f;
        Hysteresis.Step(HysteresisInputs, 2.0f);
        TestTrue(TEXT("Hysteresis band keeps the unit asleep"), Hysteresis.GetState(0) == EUnitState::Sleeping);
        HysteresisInputs[0].DistanceToPlayerCm = 28000.0f;
        Hysteresis.Step(HysteresisInputs, 0.016f);
        TestTrue(TEXT("Wake distance is inclusive"), Hysteresis.GetState(0) == EUnitState::Active);
    }

    // Static units keep their data but never simulate, wake or sleep.
    {
        FActivationSet StaticSet(1, QuietSettings());
        TArray<FActivationInput> StaticInputs;
        StaticInputs.SetNum(1);
        StaticSet.RegisterUnit();
        StaticInputs[0] = FarQuiet();
        TestTrue(TEXT("Static registration succeeds"), StaticSet.SetStatic(0, true));
        TestFalse(TEXT("Static units do not simulate"), StaticSet.ShouldSimulate(0));
        StaticInputs[0].bDamaged = true;
        StaticSet.Step(StaticInputs, 2.0f);
        TestTrue(TEXT("Static units ignore wake inputs"), StaticSet.GetState(0) == EUnitState::Static);
        TestFalse(TEXT("Static units ignore immediate wakes"), StaticSet.Wake(0, EWakeReason::Damage));
        TestFalse(TEXT("Static units cannot queue wakes"),
            StaticSet.QueueWake(0, EWakeReason::NeighborStateChange));
        TestTrue(TEXT("Clearing static resumes simulation"), StaticSet.SetStatic(0, false));
        TestTrue(TEXT("Cleared static unit is active"), StaticSet.ShouldSimulate(0));
        StaticInputs[0] = FarQuiet();
        StaticSet.Step(StaticInputs, 2.0f);
        TestTrue(TEXT("Cleared static unit can sleep"), StaticSet.GetState(0) == EUnitState::Sleeping);
    }

    // Released slots are reusable and capacity is hard.
    {
        FActivationSet Pool(2, QuietSettings());
        TestEqual(TEXT("First pool slot"), Pool.RegisterUnit(), 0);
        TestEqual(TEXT("Second pool slot"), Pool.RegisterUnit(), 1);
        TestEqual(TEXT("Full pool rejects registration"), Pool.RegisterUnit(), INDEX_NONE);
        TestTrue(TEXT("Release succeeds"), Pool.ReleaseUnit(0));
        TestEqual(TEXT("Registered count after release"), Pool.GetRegisteredCount(), 1);
        TestEqual(TEXT("Released slot is reused"), Pool.RegisterUnit(), 0);
        TestFalse(TEXT("Invalid slots are not registered"), Pool.IsRegistered(9));
        TestFalse(TEXT("Invalid slots ignore wakes"), Pool.Wake(9, EWakeReason::Damage));
    }
    return true;
}
#endif
