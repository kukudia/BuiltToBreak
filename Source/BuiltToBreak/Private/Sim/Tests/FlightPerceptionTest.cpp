// Checks crossing traffic against production Chaos observations and the autonomous flight command.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "Sim/FleetPilot.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckFlightPerception, FAutomationTestBase*, Test);

bool FCheckFlightPerception::Update()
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

    const FVector Origin(0, 0, 35000);
    auto* Ship = World->SpawnActor<ABTBVehicle>(Origin, FRotator::ZeroRotator);
    if (!Test->TestNotNull(TEXT("Independent Finch"), Ship))
    {
        return true;
    }
    Ship->PartCatalogFile.FilePath = FPaths::ProjectConfigDir() / TEXT("DesignParts.json");
    Ship->DesignFile.FilePath = FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json");
    FString Error;
    if (!Ship->InitializeVehicle(Error))
    {
        Test->AddError(Error);
        return true;
    }
    Ship->BoostMultiplier = 1.0f;
    Ship->SetHoverRequested(true);
    Ship->SetTargetHeightCm(Ship->GetActorLocation().Z);

    BTB::AI::FFleetUnitView View;
    View.LocationCm = Ship->GetActorLocation();
    View.TargetLocationCm = View.LocationCm + FVector(15000, 0, 0);
    View.PreferredRangeCm = 1500.0f;
    View.TimeSeconds = World->GetTimeSeconds();
    Ship->ApplyAutonomousFlight(View);
    const FVector Original = Ship->GetReferenceVelocityCmPerSec();
    const FVector Forward = Original.GetSafeNormal2D();
    const FVector Across(-Forward.Y, Forward.X, 0);
    const FVector Center = Ship->GetHull()->Bounds.Origin;

    auto* Traffic = World->SpawnActor<AActor>();
    if (!Test->TestNotNull(TEXT("Crossing physics actor"), Traffic))
    {
        return true;
    }
    auto* Shape = NewObject<UBoxComponent>(Traffic);
    Traffic->SetRootComponent(Shape);
    Shape->InitBoxExtent(FVector(180));
    Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
    Shape->RegisterComponent();
    Shape->SetEnableGravity(false);
    Shape->SetSimulatePhysics(true);

    const auto Observe = [&](const FVector& Position, const FVector& Velocity, const AActor* TaskTarget = nullptr)
    {
        Shape->SetWorldLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
        Shape->SetPhysicsLinearVelocity(Velocity);
        View.TimeSeconds += 0.6f; // Advance the sensor clock without evolving the fixture between samples.
        Ship->ApplyAutonomousFlight(View, TaskTarget);
        return Ship->GetReferenceVelocityCmPerSec();
    };

    const FVector FarCrossing = Center + Forward * 4500 + Across * 1750;
    const FVector Early = Observe(FarCrossing, Across * -650);
    Test->TestTrue(TEXT("A crossing beyond the three second horizon reduces the commanded speed on course"),
        Early.Size2D() < Original.Size2D() * 0.98 && Early.Size2D() > Original.Size2D() * 0.65 &&
        FVector::DotProduct(Early.GetSafeNormal2D(), Forward) > 0.99);
    const FVector Near = Observe(Center + Forward * 1600 + Across * 1300, Across * -650);
    Test->TestTrue(TEXT("An imminent crossing requests a stronger response"),
        Near.Size2D() < Early.Size2D() * 0.8 || FVector::DotProduct(Near.GetSafeNormal2D(), Forward) < 0.9);
    const FVector PullingAway = Observe(Center + Forward * 4500, Forward * 1400);
    Test->TestTrue(TEXT("Faster traffic ahead does not trigger false braking"), PullingAway.Equals(Original, 1.0));
    const FVector IgnoredTarget = Observe(FarCrossing, Across * -650, Traffic);
    Test->TestTrue(TEXT("A vessel being pursued is excluded from traffic observations"), IgnoredTarget.Equals(Original, 1.0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBFlightPerceptionTest, "BTB.Editor.FlightPerception",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBFlightPerceptionTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckFlightPerception(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
