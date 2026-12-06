// Flies two Finch hulls through a physical head-on pass and records the closest approach.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Design/DesignStore.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Navigation/FleetAvoidanceSubsystem.h"
#include "Sim/BTBVehicle.h"
#include "Sim/FleetPilot.h"
#include "Tests/AutomationEditorCommon.h"

namespace
{
struct FFleetPassProbe
{
    int32 Phase = 0;
    double PhaseStartedAt = 0.0;
    TWeakObjectPtr<ABTBVehicle> Left;
    TWeakObjectPtr<ABTBVehicle> Right;
    double RadiusCm = 0.0;
    double MinimumDistanceCm = TNumericLimits<double>::Max();
    bool bPassed = false;
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckFleetAvoidancePass, FAutomationTestBase*, Test,
    TSharedRef<FFleetPassProbe>, Probe);

bool FCheckFleetAvoidancePass::Update()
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

    if (Probe->Phase == 0)
    {
        BTB::Design::FDesignCatalog Catalog;
        BTB::Design::FDesignDocument Design;
        FString Error;
        if (!Test->TestTrue(TEXT("Read the Finch catalog"),
            BTB::Design::FDesignStore::LoadCatalog(FPaths::ProjectConfigDir() / TEXT("DesignParts.json"), Catalog, Error) &&
                BTB::Design::FDesignStore::Load(
                    FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json"), Catalog, Design, Error)))
        {
            Test->AddError(Error);
            return true;
        }
        auto SpawnFinch = [&](const FVector& Location) -> ABTBVehicle*
        {
            ABTBVehicle* Ship = World->SpawnActor<ABTBVehicle>(Location, FRotator::ZeroRotator);
            if (!Ship)
            {
                return nullptr;
            }
            Ship->PartCatalogFile.FilePath = FPaths::ProjectConfigDir() / TEXT("DesignParts.json");
            Ship->DesignFile.FilePath = FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json");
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

        ABTBVehicle* Left = SpawnFinch(FVector(0, 0, 35000));
        if (!Left)
        {
            return true;
        }
        const FVector HullExtent = Left->GetAssembly().BoundsCm.GetExtent();
        Probe->RadiusCm = FMath::Max(HullExtent.X, HullExtent.Y);
        const double Separation = FMath::Clamp(3.0 * Probe->RadiusCm, 1800.0, 6000.0);
        ABTBVehicle* Right = SpawnFinch(FVector(Separation, 0, 35000));
        if (!Right)
        {
            return true;
        }
        Probe->Left = Left;
        Probe->Right = Right;
        Avoidance->GetSolver().Reset();
        Probe->Phase = 1;
        Probe->PhaseStartedAt = World->GetTimeSeconds();
        return false;
    }

    ABTBVehicle* Left = Probe->Left.Get();
    ABTBVehicle* Right = Probe->Right.Get();
    if (!Left || !Right)
    {
        Test->AddError(TEXT("A pass hull was lost"));
        return true;
    }

    const double Now = World->GetTimeSeconds();
    const auto Drive = [Now](ABTBVehicle& Ship, ABTBVehicle& Other)
    {
        BTB::AI::FFleetUnitView View;
        View.LocationCm = Ship.GetActorLocation();
        View.TargetLocationCm = Other.GetActorLocation();
        View.PreferredRangeCm = 0.0f;
        View.TimeSeconds = static_cast<float>(Now);
        Ship.ApplyAutonomousFlight(View, &Other);
    };
    Drive(*Left, *Right);
    Drive(*Right, *Left);

    const FVector LeftLocation = Left->GetActorLocation();
    const FVector RightLocation = Right->GetActorLocation();
    Probe->MinimumDistanceCm = FMath::Min(Probe->MinimumDistanceCm,
        FVector::Dist(LeftLocation, RightLocation));
    if (LeftLocation.X > RightLocation.X + 100.0)
    {
        Probe->bPassed = true;
    }

    if (!Probe->bPassed && Now - Probe->PhaseStartedAt < 7.0)
    {
        return false;
    }

    const BTB::Nav::FFleetAvoidanceStats& Stats = Avoidance->GetSolver().GetStats();
    UE_LOG(LogTemp, Display,
        TEXT("FleetAvoidance pass: min=%.1f cm passed=%d pairs=%d corrections=%d elapsed=%.1f"),
        Probe->MinimumDistanceCm, Probe->bPassed ? 1 : 0, Stats.PairCount, Stats.CorrectionCount,
        Now - Probe->PhaseStartedAt);
    Test->TestTrue(TEXT("The physical pair is solved"), Stats.PairCount > 0);
    Test->TestTrue(TEXT("The physical pair receives corrections"), Stats.CorrectionCount > 0);
    Test->TestTrue(TEXT("The two hulls exchange positions"), Probe->bPassed);
    Test->TestTrue(TEXT("Both cockpits survive the pass"),
        !Left->IsCockpitDestroyed() && !Right->IsCockpitDestroyed());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBFleetAvoidancePassTest, "BTB.Editor.FleetAvoidancePass",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBFleetAvoidancePassTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckFleetAvoidancePass(this, MakeShared<FFleetPassProbe>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
