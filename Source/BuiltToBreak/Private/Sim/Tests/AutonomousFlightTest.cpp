// Observes an assembled production ship following a bounded route through real Chaos obstacles in PIE.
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

namespace
{
struct FAutonomousFlightSample
{
    TWeakObjectPtr<ABTBVehicle> Ship;
    double InitialTime = 0.0;
    double GreatestSideCm = 0.0;
    int32 InitialContacts = 0;
};

const FVector AutonomousFlightFixtureOrigin(0, 0, 35000);

void AddBarrier(UWorld& World, const FVector& Center, const FVector& Extents)
{
    auto* Barrier = World.SpawnActor<AActor>();
    auto* Shape = NewObject<UBoxComponent>(Barrier);
    Barrier->SetRootComponent(Shape);
    Shape->InitBoxExtent(Extents);
    Shape->SetCollisionProfileName(TEXT("BlockAll"));
    Shape->RegisterComponent();
    Shape->SetWorldLocation(AutonomousFlightFixtureOrigin + Center);
}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckAutonomousFlight, FAutomationTestBase*, Test,
    TSharedRef<FAutonomousFlightSample>, Sample);

bool FCheckAutonomousFlight::Update()
{
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    const bool bTimedOut = FPlatformTime::Seconds() - StartTime > 60.0;
    if (!World)
    {
        if (bTimedOut)
        {
            Test->AddError(TEXT("Exploration PIE did not start"));
        }
        return bTimedOut;
    }
    if (!Sample->Ship.IsValid())
    {
        auto* Ship = World->SpawnActor<ABTBVehicle>(AutonomousFlightFixtureOrigin, FRotator::ZeroRotator);
        if (!Test->TestNotNull(TEXT("Spawn the independent flight fixture"), Ship))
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
        Ship->SetHoverRequested(true);
        Sample->Ship = Ship;
        Sample->InitialContacts = Ship->GetHitEventCount();
        Sample->InitialTime = World->GetTimeSeconds();

        // The ship starts inside the U, with its only exit behind it. Roof and floor rule out
        // straight vertical alternatives even with the full source climb/descent allowance.
        AddBarrier(*World, FVector(1900, 0, 0), FVector(180, 2200, 4200));
        AddBarrier(*World, FVector(250, -2000, 0), FVector(1800, 180, 4200));
        AddBarrier(*World, FVector(250, 2000, 0), FVector(1800, 180, 4200));
        AddBarrier(*World, FVector(250, 0, 1200), FVector(1800, 2200, 100));
        AddBarrier(*World, FVector(250, 0, -950), FVector(1800, 2200, 100));
    }

    auto& Ship = *Sample->Ship.Get();
    const FVector Offset = Ship.GetActorLocation() - AutonomousFlightFixtureOrigin;
    Sample->GreatestSideCm = FMath::Max(Sample->GreatestSideCm, FMath::Abs(Offset.Y));
    if (Offset.X > 2800.0)
    {
        Test->TestTrue(TEXT("The ship passed around the side of the roofed trap"), Sample->GreatestSideCm > 2200.0);
        Test->TestEqual(TEXT("The powered hull did not touch an obstacle"), Ship.GetHitEventCount(),
            Sample->InitialContacts);
        return true;
    }
    if (bTimedOut || World->GetTimeSeconds() - Sample->InitialTime > 50.0)
    {
        Test->AddError(FString::Printf(TEXT("Ship did not clear the U trap: offset %s, side %.1f, contacts %d, lift %d"),
            *Offset.ToString(), Sample->GreatestSideCm, Ship.GetHitEventCount(), Ship.IsHoverPowered()));
        return true;
    }

    BTB::AI::FFleetUnitView View;
    View.LocationCm = Ship.GetActorLocation();
    View.TargetLocationCm = AutonomousFlightFixtureOrigin + FVector(7500, 0, 0);
    View.PreferredRangeCm = 1500.0f;
    View.TimeSeconds = World->GetTimeSeconds();
    Ship.ApplyAutonomousFlight(View);
    return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBAutonomousFlightTest, "BTB.Editor.AutonomousFlight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBAutonomousFlightTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckAutonomousFlight(this, MakeShared<FAutonomousFlightSample>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
