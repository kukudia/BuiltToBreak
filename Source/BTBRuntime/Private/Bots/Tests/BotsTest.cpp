// Covers bot navigation/docking math and the collection mission state machine.
#include "Bots/BotNavigation.h"
#include "Bots/CollectionMission.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Bots;

namespace
{
FCollectionMissionInput MakeMissionInput(double TimeSeconds)
{
    FCollectionMissionInput Input;
    Input.TimeSeconds = TimeSeconds;
    Input.bHomeValid = true;
    Input.bOwnerOperational = true;
    Input.bPowerAvailable = true;
    Input.bDocked = true;
    Input.BotPosition = FVector::ZeroVector;
    Input.HomePosition = FVector::ZeroVector;
    Input.HomeOwnerId = TEXT("player");

    FBotLootView Loot;
    Loot.Id = TEXT("drop-1");
    Loot.Position = FVector(1000.0, 0.0, 0.0);
    Loot.Kind = BTB::Salvage::ECargoKind::SpecialPart;
    Loot.bAvailable = true;
    Input.Loot.Add(Loot);

    FBotHoldView Hold;
    Hold.Id = TEXT("hold-1");
    Hold.OwnerId = TEXT("player");
    Hold.Position = FVector::ZeroVector;
    Hold.bOperational = true;
    Hold.Kind = BTB::Salvage::ECargoKind::SpecialPart;
    Hold.Free = 8;
    Input.Holds.Add(Hold);
    return Input;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBBotNavigationTest, "BTB.Bots.Navigation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBBotNavigationTest::RunTest(const FString& Parameters)
{
    // Braking curve: the last step still stops before the target.
    TestEqual(TEXT("Zero distance requests zero speed"), ComputeDesiredSpeedCmPerSec(0.0f), 0.0f);
    TestTrue(TEXT("Speed grows with distance"),
        ComputeDesiredSpeedCmPerSec(1000.0f) > ComputeDesiredSpeedCmPerSec(100.0f));
    const float Expected = FMath::Sqrt(2.0f * 4800.0f * 1000.0f) * 0.8f;
    TestTrue(TEXT("The source braking formula is preserved"),
        FMath::IsNearlyEqual(ComputeDesiredSpeedCmPerSec(1000.0f), Expected, 0.01f));

    // Moving-home capture distance.
    TestEqual(TEXT("A stationary home docks within tolerance"),
        ComputeDockingCaptureDistanceCm(0.0f, 0.016f), FBotNavigationPolicy::DockingApproachToleranceCm);
    TestTrue(TEXT("A fast home widens the capture distance"),
        ComputeDockingCaptureDistanceCm(1000.0f, 0.016f) > FBotNavigationPolicy::DockingApproachToleranceCm);

    // Direction steering.
    const FVector Turned = RotateDirectionTowards(FVector::ForwardVector, FVector::RightVector, 5.0f, 0.1f);
    const float Angle = FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(Turned, FVector::ForwardVector)),
        -1.0f, 1.0f));
    TestTrue(TEXT("A short turn is limited by the response rate"), FMath::IsNearlyEqual(Angle, 0.5f, 0.01f));
    TestTrue(TEXT("The turn moves toward the target"), FVector::DotProduct(Turned, FVector::RightVector) > 0.0f);
    TestTrue(TEXT("A large step reaches the target"),
        RotateDirectionTowards(FVector::ForwardVector, FVector::RightVector, 5.0f, 1.0f).Equals(FVector::RightVector, 0.001));
    const FVector Opposite = RotateDirectionTowards(FVector::ForwardVector, FVector::BackwardVector, 5.0f, 0.1f);
    TestFalse(TEXT("An opposite turn never produces a NaN"), Opposite.ContainsNaN());
    TestTrue(TEXT("An opposite turn stays normalized"), FMath::IsNearlyEqual(Opposite.Size(), 1.0, 0.001));

    // Braking priority.
    const FVector Braking = ConstrainAcceleration(FVector(-4800.0f, 0.0f, 0.0f), FVector(3000.0f, 0.0f, 0.0f), 4800.0f);
    TestTrue(TEXT("Full braking is allowed"), FMath::IsNearlyEqual(Braking.X, -4800.0f, 0.01f));
    const FVector Turning = ConstrainAcceleration(FVector(-4800.0f, 4800.0f, 0.0f), FVector(3000.0f, 0.0f, 0.0f), 4800.0f);
    TestTrue(TEXT("Braking keeps its budget"), FMath::IsNearlyEqual(Turning.X, -4800.0f, 0.01f));
    TestTrue(TEXT("A hard brake leaves no turning budget"), FMath::IsNearlyZero(Turning.Y, 0.01f));
    const FVector Slow = ConstrainAcceleration(FVector(0.0f, 9000.0f, 0.0f), FVector(50.0f, 0.0f, 0.0f), 4800.0f);
    TestTrue(TEXT("A slow bot only clamps the total acceleration"), FMath::IsNearlyEqual(Slow.Size(), 4800.0f, 0.01f));

    // Docking step.
    const FTransform Home(FRotator::ZeroRotator, FVector(1000.0f, 0.0f, 0.0f));
    const FVector Approach = ComputeDockingApproachPosition(Home, FVector::ZeroVector);
    TestTrue(TEXT("The approach sits above the dock"), Approach.Equals(FVector(1000.0f, 0.0f, 100.0f), 0.001));

    FDockingStep Step;
    Step.Position = FVector(0.0f, 0.0f, 0.0f);
    Step.Rotation = FQuat::Identity;
    Step = StepDocking(Step, FVector(1000.0f, 0.0f, 0.0f), FQuat::Identity, 1.0f);
    TestTrue(TEXT("Position moves at the docking speed"), Step.Position.Equals(FVector(300.0f, 0.0f, 0.0f), 0.001));
    TestFalse(TEXT("A distant bot is not docked"), Step.bDocked);

    FDockingStep Near;
    Near.Position = FVector(795.0f, 0.0f, 0.0f);
    Near.Rotation = FQuat::Identity;
    Near = StepDocking(Near, FVector(1000.0f, 0.0f, 0.0f), FQuat::Identity, 1.0f);
    TestTrue(TEXT("A step clamps to the dock"), Near.Position.Equals(FVector(1000.0f, 0.0f, 0.0f), 0.001));
    TestTrue(TEXT("Position and alignment tolerances dock the bot"), Near.bDocked);

    FDockingStep Misaligned;
    Misaligned.Position = FVector(1000.0f, 0.0f, 0.0f);
    Misaligned.Rotation = FQuat(FRotator(0.0f, 180.0f, 0.0f));
    Misaligned = StepDocking(Misaligned, FVector(1000.0f, 0.0f, 0.0f), FQuat::Identity, 0.01f);
    TestFalse(TEXT("A misaligned bot is not docked"), Misaligned.bDocked);

    // World boundary.
    const FBox World(FVector(-10000.0f, -1000.0f, -10000.0f), FVector(10000.0f, 10000.0f, 10000.0f));
    const FVector Clamped = ClampToWorldBounds(FVector(20000.0f, 55.0f, 20000.0f), FVector(200.0f, 100.0f, 200.0f), World);
    TestTrue(TEXT("X is clamped inside the footprint"), FMath::IsNearlyEqual(Clamped.X, 9700.0f, 0.01f));
    TestTrue(TEXT("Z is clamped inside the footprint"), FMath::IsNearlyEqual(Clamped.Z, 9700.0f, 0.01f));
    TestTrue(TEXT("Y is untouched by the horizontal clamp"), FMath::IsNearlyEqual(Clamped.Y, 55.0f, 0.001f));
    TestTrue(TEXT("A safe position is unchanged"),
        ClampToWorldBounds(FVector(1.0f, 2.0f, 3.0f), FVector(100.0f), World).Equals(FVector(1.0f, 2.0f, 3.0f), 0.001));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBCollectionMissionTest, "BTB.Bots.CollectionMission",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBCollectionMissionTest::RunTest(const FString& Parameters)
{
    FString ClaimedDrop;
    FString ClaimedHold;
    auto Claim = [&ClaimedDrop, &ClaimedHold](const FString& DropId, const FString& HoldId)
    {
        ClaimedDrop = DropId;
        ClaimedHold = HoldId;
        return true;
    };

    // Scan, claim, fly, pick up, return and deliver.
    FCollectionMission Mission;
    FCollectionMissionInput Input = MakeMissionInput(0.0);
    Input.TryClaim = Claim;
    FCollectionMissionOutput Output;
    Mission.Tick(Input, Output);
    TestTrue(TEXT("A claim starts the mission"), Output.bStarted);
    TestTrue(TEXT("The nearest special drop is claimed"), ClaimedDrop == TEXT("drop-1"));
    TestTrue(TEXT("The nearest compatible hold is the receiver"), ClaimedHold == TEXT("hold-1"));
    TestTrue(TEXT("The bot flies to the drop"), Output.Command == EBotCommand::MoveToDrop);
    TestTrue(TEXT("The target position is published"), Output.TargetPosition.Equals(FVector(1000.0, 0.0, 0.0), 0.001));

    Input = MakeMissionInput(0.1);
    Input.TryClaim = Claim;
    Input.Loot[0].bClaimedByMe = true;
    Input.BotPosition = FVector(950.0, 0.0, 0.0);
    Mission.Tick(Input, Output);
    TestTrue(TEXT("Within pickup distance the bot picks up"), Output.Command == EBotCommand::Pickup);

    Input = MakeMissionInput(0.2);
    Input.TryClaim = Claim;
    Input.Loot[0].bClaimedByMe = true;
    Input.Loot[0].bCarried = true;
    Input.bDocked = false;
    Mission.Tick(Input, Output);
    TestTrue(TEXT("A carried packet returns home"), Output.Command == EBotCommand::ReturnHome);

    Input = MakeMissionInput(0.3);
    Input.TryClaim = Claim;
    Input.Loot[0].bClaimedByMe = true;
    Input.Loot[0].bCarried = true;
    Input.bDocked = true;
    Mission.Tick(Input, Output);
    TestTrue(TEXT("Only a docked bot delivers"), Output.Command == EBotCommand::Deliver);
    Mission.NotifyDelivered(0.3);
    TestFalse(TEXT("Delivery clears the mission"), Mission.HasTarget());

    // The scan interval throttles searches.
    FCollectionMission Throttled;
    Input = MakeMissionInput(0.0);
    Input.Loot.Reset();
    Input.TryClaim = Claim;
    Throttled.Tick(Input, Output);
    Input = MakeMissionInput(0.2);
    Input.TryClaim = Claim;
    Throttled.Tick(Input, Output);
    TestFalse(TEXT("A scan inside the interval is skipped"), Throttled.HasTarget());
    Input = MakeMissionInput(0.5);
    Input.TryClaim = Claim;
    Throttled.Tick(Input, Output);
    TestTrue(TEXT("The next scan claims"), Throttled.HasTarget());

    // Lost claim, full hold and timeout all abandon.
    for (int32 Cause = 0; Cause < 3; ++Cause)
    {
        FCollectionMission Abandoning;
        Input = MakeMissionInput(0.0);
        Input.TryClaim = Claim;
        Abandoning.Tick(Input, Output);
        TestTrue(TEXT("The abandonment fixture starts"), Abandoning.HasTarget());

        Input = MakeMissionInput(0.1);
        Input.TryClaim = Claim;
        Input.Loot[0].bClaimedByMe = false;
        if (Cause == 1)
        {
            Input.Loot[0].bClaimedByMe = true;
            Input.Holds[0].Free = 0;
        }
        if (Cause == 2)
        {
            Input.Loot[0].bClaimedByMe = true;
            Input.TimeSeconds = 46.0;
        }
        Abandoning.Tick(Input, Output);
        TestTrue(TEXT("The invalid mission is abandoned"), Output.bAbandoned);
        TestFalse(TEXT("No replacement claim before releasing the old one"), Abandoning.HasTarget());
    }

    // Power gates only the launch from home.
    FCollectionMission Powered;
    Input = MakeMissionInput(0.0);
    Input.TryClaim = Claim;
    Powered.Tick(Input, Output);
    TestTrue(TEXT("The powered mission starts"), Powered.HasTarget());
    Input = MakeMissionInput(0.1);
    Input.TryClaim = Claim;
    Input.Loot[0].bClaimedByMe = true;
    Input.bPowerAvailable = false;
    Input.bDocked = true;
    Powered.Tick(Input, Output);
    TestTrue(TEXT("An unpowered docked bot waits"), Output.Command == EBotCommand::Idle);
    Input.bDocked = false;
    Powered.Tick(Input, Output);
    TestTrue(TEXT("An airborne bot finishes without power"), Output.Command == EBotCommand::MoveToDrop);

    // Owner shutdown abandons the mission.
    FCollectionMission OwnerLost;
    Input = MakeMissionInput(0.0);
    Input.TryClaim = Claim;
    OwnerLost.Tick(Input, Output);
    Input = MakeMissionInput(0.1);
    Input.bOwnerOperational = false;
    OwnerLost.Tick(Input, Output);
    TestTrue(TEXT("Losing the owner abandons the claim"), Output.bAbandoned);

    // Non-special loot is never collected.
    FCollectionMission CoinsOnly;
    Input = MakeMissionInput(0.0);
    Input.Loot[0].Kind = BTB::Salvage::ECargoKind::Coins;
    Input.TryClaim = Claim;
    CoinsOnly.Tick(Input, Output);
    TestFalse(TEXT("Collection bots ignore coin packets"), CoinsOnly.HasTarget());
    return true;
}
#endif
