// Checks reciprocal passing through the production autonomous flight command in the exploration PIE.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Navigation/FleetAvoidanceSubsystem.h"
#include "Sim/BTBVehicle.h"
#include "Sim/FleetPilot.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckFleetAvoidance, FAutomationTestBase*, Test);

bool FCheckFleetAvoidance::Update()
{
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    if (!World)
    {
        if (FPlatformTime::Seconds() - StartTime > 60.0)
        {
            Test->AddError(TEXT("Exploration PIE did not start"));
            return true;
        }
        return false;
    }

    UBTBFleetAvoidanceSubsystem* Avoidance = World->GetSubsystem<UBTBFleetAvoidanceSubsystem>();
    if (!Test->TestNotNull(TEXT("Fleet avoidance subsystem"), Avoidance))
    {
        return true;
    }
    Avoidance->GetSolver().Reset();

    const FVector LeftOrigin(0, 0, 35000);
    auto SpawnFinch = [&](const FVector& Location) -> ABTBVehicle*
    {
        ABTBVehicle* Ship = World->SpawnActor<ABTBVehicle>(Location, FRotator::ZeroRotator);
        if (!Ship)
        {
            return nullptr;
        }
        Ship->PartCatalogFile.FilePath = FPaths::ProjectConfigDir() / TEXT("DesignParts.json");
        Ship->DesignFile.FilePath = FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json");
        FString Error;
        if (!Ship->InitializeVehicle(Error))
        {
            Test->AddError(Error);
            return nullptr;
        }
        Ship->BoostMultiplier = 1.0f;
        Ship->SetHoverRequested(true);
        Ship->SetTargetHeightCm(Location.Z);
        return Ship;
    };

    ABTBVehicle* Left = SpawnFinch(LeftOrigin);
    if (!Left)
    {
        return true;
    }
    // Keep the pair inside the source's 1.44x clearance window. The pilot orbits with a fixed
    // lateral share, so separation is scaled to the actual hull radius rather than a guessed value.
    const FVector HullExtent = Left->GetAssembly().BoundsCm.GetExtent();
    const double HullRadius = FMath::Max(HullExtent.X, HullExtent.Y);
    const double Separation = FMath::Clamp(3.0 * HullRadius, 1800.0, 6000.0);
    ABTBVehicle* Right = SpawnFinch(FVector(Separation, 0, 35000));
    if (!Right)
    {
        return true;
    }
    UE_LOG(LogTemp, Display, TEXT("FleetAvoidance PIE: map=%s radius=%.1f separation=%.1f"),
        *World->GetMapName(), HullRadius, Separation);

    // Advance the shared clock at the fixed rate so the 0.1 s fleet solve sees fresh samples.
    const double ClockStart = World->GetTimeSeconds();
    double Time = ClockStart;
    FVector2D LeftCommand = FVector2D::ZeroVector;
    FVector2D RightCommand = FVector2D::ZeroVector;
    for (int32 Frame = 0; Frame <= 90; ++Frame)
    {
        Time = ClockStart + Frame / 60.0;
        BTB::AI::FFleetUnitView LeftView;
        LeftView.LocationCm = Left->GetActorLocation();
        LeftView.TargetLocationCm = Right->GetActorLocation();
        LeftView.PreferredRangeCm = 0.0f; // Close the gap head-on; the orbit share stays in the pilot frame.
        LeftView.TimeSeconds = static_cast<float>(Time);
        Left->ApplyAutonomousFlight(LeftView, Right);

        BTB::AI::FFleetUnitView RightView;
        RightView.LocationCm = Right->GetActorLocation();
        RightView.TargetLocationCm = Left->GetActorLocation();
        RightView.PreferredRangeCm = 0.0f; // Close the gap head-on; the orbit share stays in the pilot frame.
        RightView.TimeSeconds = static_cast<float>(Time);
        Right->ApplyAutonomousFlight(RightView, Left);

        LeftCommand = FVector2D(Left->GetReferenceVelocityCmPerSec());
        RightCommand = FVector2D(Right->GetReferenceVelocityCmPerSec());
    }

    const BTB::Nav::FFleetAvoidanceStats& Stats = Avoidance->GetSolver().GetStats();
    UE_LOG(LogTemp, Display,
        TEXT("FleetAvoidance PIE: pairs=%d corrections=%d solves=%d samples=%d lastSolveMs=%.3f "
            "left=(%.1f,%.1f) right=(%.1f,%.1f)"),
        Stats.PairCount, Stats.CorrectionCount, Stats.SolveCount, Stats.SampleCount,
        Stats.LastSolveMilliseconds, LeftCommand.X, LeftCommand.Y, RightCommand.X, RightCommand.Y);

    Test->TestTrue(TEXT("The production flight path submits a head-on pair to the fleet solver"),
        Stats.PairCount > 0);
    Test->TestTrue(TEXT("The production flight path applies horizontal corrections"),
        Stats.CorrectionCount > 0);
    Test->TestTrue(TEXT("The +X hull keeps closing forward"), LeftCommand.X > 0.0);
    Test->TestTrue(TEXT("The -X hull keeps closing forward"), RightCommand.X < 0.0);
    Test->TestTrue(TEXT("The +X hull passes to its starboard (+Y)"), LeftCommand.Y > 0.0);
    Test->TestTrue(TEXT("The -X hull passes to its starboard (-Y)"), RightCommand.Y < 0.0);

    // The source switch must stop the solver, as -no-fleet-rvo does.
    IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("BTB.FleetRVO"));
    if (!Test->TestNotNull(TEXT("Fleet RVO console variable"), Variable))
    {
        return true;
    }
    const int32 PairsBefore = Stats.PairCount;
    const int32 CorrectionsBefore = Stats.CorrectionCount;
    Variable->Set(0, ECVF_SetByCode);
    for (int32 Frame = 0; Frame < 30; ++Frame)
    {
        Time += 1.0 / 60.0;
        BTB::AI::FFleetUnitView LeftOff;
        LeftOff.LocationCm = Left->GetActorLocation();
        LeftOff.TargetLocationCm = Right->GetActorLocation();
        LeftOff.PreferredRangeCm = 0.0f; // Close the gap head-on; the orbit share stays in the pilot frame.
        LeftOff.TimeSeconds = static_cast<float>(Time);
        Left->ApplyAutonomousFlight(LeftOff, Right);
    }
    Test->TestEqual(TEXT("Disabling the solver stops pair solves"), Stats.PairCount, PairsBefore);
    Test->TestEqual(TEXT("Disabling the solver stops corrections"), Stats.CorrectionCount, CorrectionsBefore);
    Test->TestTrue(TEXT("Disabling the solver keeps the forward command"),
        Left->GetReferenceVelocityCmPerSec().X > 0.0f);
    Variable->Set(1, ECVF_SetByCode);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBFleetAvoidanceIntegrationTest, "BTB.Editor.FleetAvoidance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBFleetAvoidanceIntegrationTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckFleetAvoidance(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
