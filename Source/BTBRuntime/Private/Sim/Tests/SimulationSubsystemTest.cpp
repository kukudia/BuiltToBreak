// Exercises the engine's world tick through activation, power, hover and periodic wake auditing.
#include "Sim/BTBSimulationSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSimulationSubsystemTest, "BTB.Sim.World",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

namespace
{
// Records what the fixed step pushes into the owning body.
class FMockUnitBody final : public BTB::Sim::IUnitBody
{
public:
    virtual void ApplyHoverThrust(int32 ThrusterIndex, const FVector& LocalPositionCm,
        float ForceKgCmPerSec2) override
    {
        ++ForceCalls;
        LastThrusterIndex = ThrusterIndex;
        LastLocalPositionCm = LocalPositionCm;
        LastForceKgCmPerSec2 = ForceKgCmPerSec2;
    }

    virtual void SetWorldAngularVelocity(const FVector& RadPerSec) override
    {
        ++AngularVelocityCalls;
        LastAngularVelocityRadPerSec = RadPerSec;
    }

    int32 ForceCalls = 0;
    int32 LastThrusterIndex = INDEX_NONE;
    FVector LastLocalPositionCm = FVector::ZeroVector;
    float LastForceKgCmPerSec2 = 0.0f;
    int32 AngularVelocityCalls = 0;
    FVector LastAngularVelocityRadPerSec = FVector::ZeroVector;
};
}

bool FBTBSimulationSubsystemTest::RunTest(const FString& Parameters)
{
    using namespace BTB::Sim;
    using namespace BTB::Power;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Game world"), World))
    {
        return false;
    }
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };

    UBTBSimulationSubsystem* Sim = World->GetSubsystem<UBTBSimulationSubsystem>();
    if (!TestNotNull(TEXT("World owns the subsystem"), Sim))
    {
        return false;
    }

    FPowerNode Generator;
    Generator.Role = EPowerRole::Generator;
    Generator.OutputPower = 200.0f;
    Generator.bEnabled = true;
    FPowerNode Relay;
    Relay.Role = EPowerRole::Relay;
    Relay.bEnabled = true;
    FPowerNode Load;
    Load.Role = EPowerRole::Load;
    Load.MinWorkingPower = 100.0f;
    Load.StandardWorkingPower = 100.0f;
    Load.bEnabled = true;
    FHoverSettings Settings;
    Settings.HeightP = 10.0f;
    Settings.GravityCompensation = 0.0f;

    const FUnitHandle Invalid = Sim->RegisterUnit({Generator, Relay, Load}, 2,
        {{2, FVector::ZeroVector, 500.0f, 6000.0f}}, Settings);
    TestEqual(TEXT("Controller cannot also be its own thruster load"), Invalid.Slot, INDEX_NONE);
    FMockUnitBody Body;
    const FUnitHandle Unit = Sim->RegisterUnit({Generator, Relay, Load, Load}, 2,
        {{3, FVector(10, 0, 0), 500.0f, 6000.0f}}, Settings, &Body);
    if (!TestNotNull(TEXT("Registered unit output"), Sim->FindOutput(Unit)))
    {
        return false;
    }
    TestFalse(TEXT("Units do not simulate before BeginPlay"), Sim->IsTickable());

    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    const auto AdvanceFrame = [World](float DeltaSeconds = 1.0f / 60.0f)
    {
        World->Tick(LEVELTICK_All, DeltaSeconds);
    };

    FUnitInput Input;
    Input.bHoverRequested = true;
    Input.MassKg = 10.0f;
    Input.HeightErrorCm = 10.0f;
    Sim->SubmitInput(Unit, Input);
    AdvanceFrame();
    TestEqual(TEXT("UE dispatches a single simulation step"), Sim->GetStepCount(), uint64(1));
    TestTrue(TEXT("Hover can get power and publish a command on the first step"), Sim->FindOutput(Unit)->bHoverPowered);
    TestEqual(TEXT("Powered lift"), Sim->FindOutput(Unit)->HoverForces[0], 100.0f, 0.001f);
    TestEqual(TEXT("The world frame applies the resolved thrust to the body"), Body.ForceCalls, 1);
    TestTrue(TEXT("Thrust is applied at the thruster mount"),
        Body.LastLocalPositionCm.Equals(FVector(10, 0, 0), 0.001));
    TestEqual(TEXT("Body receives the computed force"), Body.LastForceKgCmPerSec2, 100.0f, 0.001f);
    TestEqual(TEXT("Rotation correction writes the body angular velocity"), Body.AngularVelocityCalls, 1);
    const auto States = Sim->GetPowerStates(Unit);
    if (!TestEqual(TEXT("Power state follows node order"), States.Num(), 4))
    {
        return false;
    }
    TestEqual(TEXT("Thruster request is allocated"), States[3].CurrentPower, 100.0f);

    Sim->SetPowerNodeEnabled(Unit, 1, false);
    AdvanceFrame();
    TestFalse(TEXT("Losing the relay cuts the controller"), Sim->FindOutput(Unit)->bHoverPowered);
    TestEqual(TEXT("Controller loss clears prior force"), Sim->FindOutput(Unit)->HoverForces[0], 0.0f);
    TestEqual(TEXT("Controller loses power"), Sim->GetPowerStates(Unit)[2].CurrentPower, 0.0f);
    TestEqual(TEXT("An unpowered unit stops pushing the body"), Body.ForceCalls, 1);
    TestEqual(TEXT("An unpowered unit stops writing angular velocity"), Body.AngularVelocityCalls, 1);
    Sim->SetPowerNodeEnabled(Unit, 1, true);
    AdvanceFrame();
    TestTrue(TEXT("Reconnecting restores hover"), Sim->FindOutput(Unit)->bHoverPowered);
    TestEqual(TEXT("Reconnecting resumes body thrust"), Body.ForceCalls, 2);

    Input.bHoverRequested = false;
    Sim->SubmitInput(Unit, Input);
    for (int32 Frame = 0; Frame < 65; ++Frame)
    {
        AdvanceFrame();
    }
    TestEqual(TEXT("Quiet distant unit sleeps"), Sim->FindOutput(Unit)->State, EUnitState::Sleeping);
    TestEqual(TEXT("Wake audit runs once per ten world frames"), Sim->GetWakeAuditCount(), uint64(6));
    TestEqual(TEXT("Sleep clears supply"), Sim->GetPowerStates(Unit)[3].CurrentPower, 0.0f);
    Sim->QueueWake(Unit, EWakeReason::NeighborStateChange);
    AdvanceFrame();
    TestEqual(TEXT("Queued event wakes the unit on the next fixed step"), Sim->FindOutput(Unit)->State,
        EUnitState::Active);

    AdvanceFrame(0.2f);
    TestEqual(TEXT("A hitch runs at most two fixed steps"), Sim->GetStepCount(), uint64(71));
    TestTrue(TEXT("Dropped time is observable"), Sim->GetDroppedSeconds() > 0.0);

    Input.bHoverRequested = true;
    Sim->SubmitInput(Unit, Input);
    AdvanceFrame();
    int32 ForceBefore = Body.ForceCalls;
    uint64 StepsBefore = Sim->GetStepCount();
    AdvanceFrame(1.0f / 6000.0f);
    TestEqual(TEXT("High-frame-rate frame need not advance the fixed controller"), Sim->GetStepCount(), StepsBefore);
    TestEqual(TEXT("A frame without a controller step keeps applying lift"), Body.ForceCalls, ForceBefore + 1);
    ForceBefore = Body.ForceCalls;
    StepsBefore = Sim->GetStepCount();
    AdvanceFrame(2.0f / 60.0f);
    TestEqual(TEXT("A longer frame advances the fixed controller twice"), Sim->GetStepCount(), StepsBefore + 2);
    TestEqual(TEXT("Catch-up does not double-apply lift in Chaos"), Body.ForceCalls, ForceBefore + 1);

    TestTrue(TEXT("Unit releases"), Sim->ReleaseUnit(Unit));
    TestFalse(TEXT("No registered units leaves Tick idle"), Sim->IsTickable());
    const FUnitHandle Replacement = Sim->RegisterUnit({});
    TestEqual(TEXT("Slot was reused"), Replacement.Slot, Unit.Slot);
    TestFalse(TEXT("An old handle cannot submit to the reused slot"), Sim->SubmitInput(Unit, Input));
    TestNull(TEXT("An old handle cannot read the reused slot"), Sim->FindOutput(Unit));
    return true;
}
// A deliberately slow physical fixture distinguishes loss of authorization from residual momentum.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBHoverInertiaTest, "BTB.Sim.HoverInertia",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBHoverInertiaTest::RunTest(const FString& Parameters)
{
    using namespace BTB::Sim;
    using namespace BTB::Power;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    auto* Sim = World->GetSubsystem<UBTBSimulationSubsystem>();
    FPowerNode Generator;
    Generator.Role = EPowerRole::Generator;
    Generator.OutputPower = 200.0f;
    Generator.bEnabled = true;
    FPowerNode Relay;
    Relay.Role = EPowerRole::Relay;
    Relay.bEnabled = true;
    FPowerNode Load;
    Load.Role = EPowerRole::Load;
    Load.bEnabled = true;
    Load.MinWorkingPower = 50.0f;
    Load.StandardWorkingPower = 50.0f;
    FHoverSettings Settings;
    Settings.HeightP = 10.0f;
    Settings.GravityCompensation = 0.0f;
    FMockUnitBody Body;
    const auto Unit = Sim->RegisterUnit({Generator, Relay, Load, Load}, 2,
        {{3, FVector::ZeroVector, 500.0f, 60.0f}}, Settings, &Body);
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    FUnitInput Input;
    Input.bHoverRequested = true;
    Input.MassKg = 10;
    Input.HeightErrorCm = 10;
    Sim->SubmitInput(Unit, Input);
    const auto Step = [&]() { World->Tick(LEVELTICK_All, 1.0f / 60.0f); };
    for (int32 Index = 0; Index < 20; ++Index)
    {
        Step();
    }
    const float Before = Sim->FindOutput(Unit)->HoverForces[0];
    TestEqual(TEXT("Rated force rise is bounded to one unit per step"), Before, 20.0f, 0.001f);
    Sim->SetPowerNodeEnabled(Unit, 0, false);
    Step();
    TestFalse(TEXT("Authorization ends immediately"), Sim->FindOutput(Unit)->bHoverPowered);
    TestEqual(TEXT("Controller power loss ramps instead of resetting"), Sim->FindOutput(Unit)->HoverForces[0],
        Before - 1.0f, 0.001f);
    TestEqual(TEXT("Residual force reaches the real body adapter"), Body.LastForceKgCmPerSec2, Before - 1.0f, 0.001f);
    for (int32 Index = 0; Index < 20; ++Index)
    {
        Step();
    }
    TestEqual(TEXT("Power loss eventually reaches zero"), Sim->FindOutput(Unit)->HoverForces[0], 0.0f);
    Sim->SetPowerNodeEnabled(Unit, 0, true);
    Step();
    TestEqual(TEXT("Power restoration obeys the same rate"), Sim->FindOutput(Unit)->HoverForces[0], 1.0f, 0.001f);
    Input.bHoverRequested = false;
    Sim->SubmitInput(Unit, Input);
    Step();
    TestEqual(TEXT("Request release obeys the same rate"), Sim->FindOutput(Unit)->HoverForces[0], 0.0f);
    Sim->ReleaseUnit(Unit);
    const auto Rebound = Sim->RegisterUnit({Generator, Relay, Load}, INDEX_NONE,
        {{2, FVector::ZeroVector, 500.0f, 60.0f, 20.0f}}, Settings, &Body);
    if (!TestTrue(TEXT("A surviving thruster can rebind after its controller is destroyed"), Rebound.Slot != INDEX_NONE))
    {
        return false;
    }
    Sim->SubmitInput(Rebound, Input);
    Step();
    TestEqual(TEXT("Rebinding preserves and decays the inherited force"),
        Sim->FindOutput(Rebound)->HoverForces[0], 19.0f, 0.001f);
    TestEqual(TEXT("Controller-less residual force still reaches the hull"), Body.LastForceKgCmPerSec2, 19.0f, 0.001f);
    return true;
}
#endif
