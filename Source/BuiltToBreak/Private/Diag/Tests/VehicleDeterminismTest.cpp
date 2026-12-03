// Runs two identical Finch simulations from the same state and input timeline and checks the 5 percent gate.
#include "Diag/Determinism.h"
#include "Input/InputFrame.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

using namespace BTB::Diag;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBVehicleDeterminismTest, "BTB.Diag.VehicleDeterminism",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBVehicleDeterminismTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Determinism world"), World))
    {
        return false;
    }
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();

    const auto SpawnShip = [World](const FVector& Location)
    {
        ABTBVehicle* Vehicle = World->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), Location,
            FRotator::ZeroRotator);
        if (!Vehicle)
        {
            return static_cast<ABTBVehicle*>(nullptr);
        }
        Vehicle->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
        Vehicle->PartCatalogFile.FilePath = TEXT("Config/DesignParts.json");
        FString Error;
        if (!Vehicle->InitializeVehicle(Error))
        {
            return static_cast<ABTBVehicle*>(nullptr);
        }
        Vehicle->SetHoverRequested(true);
        return Vehicle;
    };

    ABTBVehicle* Baseline = SpawnShip(FVector(0.0, 0.0, 5000.0));
    ABTBVehicle* Candidate = SpawnShip(FVector(200000.0, 0.0, 5000.0));
    if (!TestNotNull(TEXT("Baseline ship assembles"), Baseline) ||
        !TestNotNull(TEXT("Candidate ship assembles"), Candidate))
    {
        return false;
    }

    TArray<FDeterminismSample> BaselineSamples;
    TArray<FDeterminismSample> CandidateSamples;
    const FVector BaselineOrigin = Baseline->GetHull()->GetComponentLocation();
    const FVector CandidateOrigin = Candidate->GetHull()->GetComponentLocation();
    constexpr int32 Steps = 180;
    constexpr float DeltaSeconds = 1.0f / 60.0f;
    for (int32 Step = 0; Step < Steps; ++Step)
    {
        BTB::Input::FInputFrame Frame;
        Frame.MoveX = Step < 60 ? 96 : (Step < 120 ? 64 : -32);
        Frame.MoveY = Step % 90 < 45 ? 48 : -48;
        Frame.Throttle = 255;
        Frame.SetButton(BTB::Input::EInputButton::LiftUp, Step >= 20 && Step < 50);
        Frame.SetButton(BTB::Input::EInputButton::Brake, Step >= 120 && Step < 140);
        Baseline->ApplyInputFrame(Frame, 0.0f);
        Candidate->ApplyInputFrame(Frame, 0.0f);
        Baseline->Tick(DeltaSeconds);
        Candidate->Tick(DeltaSeconds);
        World->Tick(LEVELTICK_All, DeltaSeconds);

        if (Step % 3 == 0)
        {
            FDeterminismSample BaselineSample;
            BaselineSample.Step = Step;
            BaselineSample.PositionCm = Baseline->GetHull()->GetComponentLocation() - BaselineOrigin;
            BaselineSample.VelocityCmPerSec = Baseline->GetHull()->GetPhysicsLinearVelocity();
            BaselineSample.Durability = Baseline->GetDamageModel().GetTotalDurability();
            BaselineSample.StateBits = Baseline->IsHoverPowered() ? 1u : 0u;
            BaselineSamples.Add(BaselineSample);

            FDeterminismSample CandidateSample = BaselineSample;
            CandidateSample.PositionCm = Candidate->GetHull()->GetComponentLocation() - CandidateOrigin;
            CandidateSample.VelocityCmPerSec = Candidate->GetHull()->GetPhysicsLinearVelocity();
            CandidateSample.Durability = Candidate->GetDamageModel().GetTotalDurability();
            CandidateSample.StateBits = Candidate->IsHoverPowered() ? 1u : 0u;
            CandidateSamples.Add(CandidateSample);
        }
    }

    const FDeterminismComparison Comparison = FDeterminismVerifier::Compare(BaselineSamples, CandidateSamples, 1.0f,
        FDeterminismVerifier::DefaultMaxDeviationFraction, /*bRequireHashMatch=*/false);
    AddInfo(FString::Printf(
        TEXT("Vehicle determinism: samples=%d maxDeviationCm=%.4f mismatch=%.2f%% hashEqual=%d"),
        Comparison.Samples, Comparison.MaxPositionDeviationCm, Comparison.DeviationFraction * 100.0f,
        Comparison.bHashEqual ? 1 : 0));
    TestTrue(TEXT("Both runs produced the same sample count"), Comparison.bSameStepCount);
    TestTrue(TEXT("Vehicle replay stays inside the 5 percent deviation gate"), Comparison.bWithinTolerance);
    TestTrue(TEXT("Hull positions stay inside one centimeter"), Comparison.MaxPositionDeviationCm <= 1.0f);
    return true;
}
#endif
