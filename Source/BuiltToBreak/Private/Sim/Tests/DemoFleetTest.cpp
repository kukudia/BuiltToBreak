// Exercise every shipped vehicle in Chaos, including the actual power graph under simultaneous load.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Input/InputFrame.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Power/PowerNetwork.h"
#include "Sim/BTBVehicle.h"
#include "Tests/AutomationEditorCommon.h"

struct FDemoFleetSample
{
    TArray<TWeakObjectPtr<ABTBVehicle>> Ships;
    double Started = 0;
    bool bReleased = false;
};

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FObserveDemoFleet, FAutomationTestBase*, Test,
    TSharedRef<FDemoFleetSample>, Sample);

bool FObserveDemoFleet::Update()
{
    const auto* Context = GEditor->GetPIEWorldContext();
    auto* World = Context ? Context->World() : nullptr;
    if (FPlatformTime::Seconds() - StartTime > 40.0)
    {
        Test->AddError(TEXT("Demo flight timed out"));
        return true;
    }
    if (!World)
    {
        return false;
    }
    constexpr double Height = 35000.0;
    if (Sample->Ships.IsEmpty())
    {
        const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir()) / TEXT("Demo/Vehicles");
        TArray<FString> Files;
        IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*.design.json")), true, false);
        Files.Sort();
        if (!Test->TestTrue(TEXT("Expected small, medium and large examples"), Files.Num() >= 3))
        {
            return true;
        }
        for (const FString& File : Files)
        {
            const TCHAR* Name = *File;
            auto* Ship = World->SpawnActor<ABTBVehicle>(FVector(0, Sample->Ships.Num() * 8000, Height), FRotator::ZeroRotator);
            if (!Test->TestNotNull(Name, Ship))
            {
                return true;
            }
            Ship->DesignFile.FilePath = Folder / File;
            FString Error;
            if (!Ship->InitializeVehicle(Error))
            {
                Test->AddError(Error);
                return true;
            }
            auto Nodes = Ship->GetPowerNodes();
            for (auto& Node : Nodes)
            {
                Node.bWorkRequested = Node.Role == BTB::Power::EPowerRole::Load;
            }
            BTB::Power::FPowerNetwork Grid;
            Grid.Rebuild(Nodes);
            for (int32 Index = 0; Index < Nodes.Num(); ++Index)
            {
                if (Nodes[Index].bWorkRequested && (!Grid.GetState(Index).bWorking || Grid.GetState(Index).SupplyEfficiency < 0.999f))
                {
                    Test->AddError(FString::Printf(TEXT("%s unpowered part %d at %s"), Name, Nodes[Index].PartIndex,
                        *Nodes[Index].LocalPositionCm.ToString()));
                }
            }
            Ship->SetHoverRequested(true);
            BTB::Input::FInputFrame Frame;
            Frame.MoveX = BTB::Input::FInputFrame::Quantize(1.0f);
            Frame.SetButton(BTB::Input::EInputButton::LiftUp, true);
            Ship->ApplyInputFrame(Frame, 0, BTB::Flight::EPropulsionSteering::InputHeading);
            Sample->Ships.Add(Ship);
        }
        Sample->Started = World->GetTimeSeconds();
    }
    const double Elapsed = World->GetTimeSeconds() - Sample->Started;
    if (Elapsed < 6.5)
    {
        return false;
    }
    for (auto Weak : Sample->Ships)
    {
        auto* Ship = Weak.Get();
        if (!Test->TestNotNull(TEXT("Ship survived"), Ship))
        {
            return true;
        }
        if (!Sample->bReleased)
        {
            const double Rise = Ship->GetActorLocation().Z - Height;
            TArray<FBTBThrusterReading> Readings;
            Ship->GatherThrusterReadings(Readings);
            for (const auto& Reading : Readings)
            {
                if (Reading.CurrentNewtons < Reading.MaximumNewtons * 0.995f)
                {
                    Test->AddError(FString::Printf(TEXT("%s %s part %d at %.1f / %.1f N (power %.3f)"),
                        *Ship->DesignFile.FilePath, *Reading.Name, Reading.PartIndex,
                        Reading.CurrentNewtons, Reading.MaximumNewtons, Reading.PowerFraction));
                }
            }
            Test->AddInfo(FString::Printf(TEXT("%s rise %.1f cm, up %.3f"), *Ship->DesignFile.FilePath,
                Rise, Ship->GetActorUpVector().Z));
            Test->TestTrue(*Ship->DesignFile.FilePath, Ship->IsHoverPowered() && Rise > 100 && Ship->GetActorUpVector().Z > 0.8);
            Ship->SetLiftHeld(false, false);
        }
        else if (Elapsed > 7.0)
        {
            Test->TestTrue(TEXT("Released lift captures a new altitude"), Ship->GetTargetHeightCm() > Height + 100);
        }
    }
    Sample->bReleased = true;
    return Elapsed > 7.0;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDemoFleetTest, "BTB.Editor.DemoFleet",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FDemoFleetTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FObserveDemoFleet(this, MakeShared<FDemoFleetSample>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
