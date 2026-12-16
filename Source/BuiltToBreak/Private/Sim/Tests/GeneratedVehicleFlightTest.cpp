// Exercises files emitted by the production generator in real Chaos PIE, not just a power estimate.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Assembly/ShipAssembly.h"
#include "Design/Parts/PartCatalog.h"
#include "DesignGeneration/VehicleGenerator.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "HAL/FileManager.h"
#include "Input/InputFrame.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Power/PowerNetwork.h"
#include "Sim/BTBVehicle.h"
#include "Tests/AutomationEditorCommon.h"

namespace
{
using namespace BTB;
using namespace BTB::DesignGeneration;

struct FGeneratedFlightSample
{
    TArray<TWeakObjectPtr<ABTBVehicle>> Ships;
    TArray<FVector> Starts;
    TArray<double> Locked;
    double StableSince = -1;
    double NextTraceTime = 5;
    double CoastStarted = -1;
    double ForwardStarted = -1;
    FVector ForwardStart = FVector::ZeroVector;
    FVector ForwardAxis = FVector::ForwardVector;
    FString Output;
    double Started = 0;
    double Released = -1;
    double TerrainWaitStarted = -1;
    int32 ClassIndex = 0;
};

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FObserveGeneratedFlight, FAutomationTestBase*, Test,
    TSharedRef<FGeneratedFlightSample>, Sample);

bool FObserveGeneratedFlight::Update()
{
    const auto* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    if (FPlatformTime::Seconds() - StartTime > 260.0)
    {
        Test->AddError(TEXT("Generated vehicle PIE exercise timed out"));
        return true;
    }
    if (!World || !World->HasBegunPlay()) { return false; }

    constexpr EVehicleClass Classes[] = {EVehicleClass::Light, EVehicleClass::Medium, EVehicleClass::Heavy};
    if (Sample->Ships.IsEmpty())
    {
        TOptional<FVector> Ground;
        const auto* Mode = World->GetAuthGameMode<ABTBWorldGameMode>();
        const auto* Player = Mode ? Mode->GetPlayerVehicle() : nullptr;
        const FVector PlayerLocation = Player ? Player->GetActorLocation() : FVector::ZeroVector;
        for (const double Y : {2800.0, -2800.0, 2200.0, -2200.0, 3600.0, -3600.0})
        {
            FHitResult Hit;
            if (FMath::Abs(Y - PlayerLocation.Y) < 1600.0) { continue; }
            if (World->LineTraceSingleByObjectType(Hit, FVector(-750, Y, 150000), FVector(-750, Y, -100000),
                FCollisionObjectQueryParams(ECC_WorldStatic)) && Hit.ImpactNormal.Z > 0.95)
            {
                Ground = Hit.ImpactPoint;
                break;
            }
        }
        if (!Ground.IsSet())
        {
            if (Sample->TerrainWaitStarted < 0) { Sample->TerrainWaitStarted = World->GetTimeSeconds(); }
            if (World->GetTimeSeconds() - Sample->TerrainWaitStarted < 8.0) { return false; }
            Test->AddError(TEXT("Exploration terrain has no loaded, flat launch surface away from the player craft"));
            return true;
        }

        Design::FDesignCatalog Catalog;
        FString Error;
        if (!Design::LoadPartCatalog(Catalog, Error)) { Test->AddError(Error); return true; }
        {
            const auto Class = Classes[Sample->ClassIndex];
            const auto Result = GenerateVehicle({42, 2, Class}, Catalog);
            const FString Name = VehicleClassName(Class);
            if (!Result.Design.IsSet()) { Test->AddError(Name + TEXT(": ") + Result.Report.Detail); return true; }
            Assembly::FShipBody Body;
            if (!Assembly::FShipBody::Build(*Result.Design, Catalog, Body, Error)) { Test->AddError(Error); return true; }
            const FString File = Sample->Output / (Name + TEXT(".design.json"));
            if (!Design::FDesignStore::SaveNew(File, Catalog, *Result.Design, Error))
            { Test->AddError(Error); return true; }

            const FVector Origin = *Ground + FVector(0, 0, -Body.BoundsCm.Min.Z + 22.0);
            FActorSpawnParameters Spawn;
            Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Ship = World->SpawnActor<ABTBVehicle>(Origin, FRotator::ZeroRotator, Spawn);
            if (!Test->TestNotNull(Name + TEXT(" spawned"), Ship)) { return true; }
            Ship->DesignFile.FilePath = File;
            if (!Ship->InitializeVehicle(Error)) { Test->AddError(Name + TEXT(": ") + Error); return true; }
            auto Nodes = Ship->GetPowerNodes();
            for (auto& Node : Nodes) { Node.bWorkRequested = Node.Role == Power::EPowerRole::Load; }
            Power::FPowerNetwork Grid;
            Grid.Rebuild(Nodes);
            for (int32 J = 0; J < Nodes.Num(); ++J)
            {
                if (Nodes[J].bWorkRequested)
                {
                    Test->TestTrue(Name + TEXT(" full-load power"), Grid.GetState(J).bWorking &&
                        Grid.GetState(J).SupplyEfficiency >= 0.999f);
                }
            }
            Ship->SetHoverRequested(true);
            Input::FInputFrame Frame;
            Frame.SetButton(Input::EInputButton::LiftUp, true);
            Frame.SetButton(Input::EInputButton::Brake, true);
            Ship->ApplyInputFrame(Frame, 0, Flight::EPropulsionSteering::InputHeading);
            Sample->Ships.Add(Ship);
            Sample->Starts.Add(Origin);
        }
        Sample->Started = World->GetTimeSeconds();
    }

    const double Now = World->GetTimeSeconds();
    const FString Name(VehicleClassName(Classes[Sample->ClassIndex]));
    auto* Ship = Sample->Ships[0].Get();
    if (!Test->TestNotNull(Name + TEXT(" survived"), Ship)) { return true; }
    const FVector Delta = Ship->GetActorLocation() - Sample->Starts[0];
    if (Sample->CoastStarted < 0)
    {
        if (Delta.Z < 850.0 && Now - Sample->Started < 7.0) { return false; }
        Test->AddInfo(FString::Printf(TEXT("Generated flight %s: rise=%.1fcm up=%.3f"), *Name,
            Delta.Z, Ship->GetActorUpVector().Z));
        Test->TestTrue(Name + TEXT(" left the ground"), Delta.Z > 600 && Ship->IsHoverPowered());
        Test->TestTrue(Name + TEXT(" stable attitude during lift"), Ship->GetActorUpVector().Z > 0.72);
        // A pilot arrests climb with the normal descent input before letting go. Do not set
        // transforms, velocity, or target height directly, even for this deterministic exercise.
        Input::FInputFrame Coast;
        Coast.SetButton(Input::EInputButton::LiftDown, true);
        Coast.SetButton(Input::EInputButton::Brake, true);
        Ship->ApplyInputFrame(Coast, 0, Flight::EPropulsionSteering::InputHeading);
        Sample->CoastStarted = Now;
        return false;
    }
    if (Sample->Released < 0)
    {
        if (Ship->GetVelocity().Z > 60.0 && Now - Sample->CoastStarted < 5.0) { return false; }
        Test->AddInfo(FString::Printf(TEXT("Generated release %s: z=%.1fcm vertical speed=%.1fcm/s"),
            *Name, Ship->GetActorLocation().Z, Ship->GetVelocity().Z));
        Input::FInputFrame Neutral;
        Neutral.SetButton(Input::EInputButton::Brake, true);
        Ship->ApplyInputFrame(Neutral, 0, Flight::EPropulsionSteering::InputHeading);
        Sample->Released = Now;
        return false;
    }
    const double SinceRelease = Now - Sample->Released;
    if (Sample->Locked.IsEmpty() && SinceRelease >= 0.6)
    {
        Sample->Locked.Add(Ship->GetTargetHeightCm());
        Test->TestTrue(Name + TEXT(" captured a new height"), Sample->Locked[0] > Sample->Starts[0].Z + 600);
    }
    if (Sample->ForwardStarted < 0)
    {
        if (Sample->Locked.IsEmpty()) { return false; }
        const double Height = Ship->GetActorLocation().Z;
        const double Error = FMath::Abs(Height - Sample->Locked[0]);
        const double Speed = FMath::Abs(Ship->GetVelocity().Z);
        const bool bWithinBand = Ship->IsHoverPowered() && Height > Sample->Starts[0].Z + 200 &&
            Error < 300.0 && Speed < 120.0 && Ship->GetActorUpVector().Z > 0.90;
        if (!bWithinBand) { Sample->StableSince = -1; }
        else if (Sample->StableSince < 0) { Sample->StableSince = Now; }
        if (SinceRelease >= Sample->NextTraceTime)
        {
            UE_LOG(LogTemp, Display, TEXT("Generated settling %s t=%.1f target=%.1f actual=%.1f speed=%.1f"),
                *Name, SinceRelease, Sample->Locked[0], Height, Speed);
            Sample->NextTraceTime += 5.0;
        }
        const bool bHeld = Sample->StableSince >= 0 && Now - Sample->StableSince >= 2.0;
        if (!bHeld && SinceRelease < 42.0) { return false; }
        Test->AddInfo(FString::Printf(TEXT("Generated hold %s: target=%.1fcm actual=%.1fcm error=%.1fcm speed=%.1fcm/s settle=%.1fs"),
            *Name, Sample->Locked[0], Height, Error, Speed, SinceRelease));
        Test->TestTrue(Name + TEXT(" held actual altitude and attitude for two seconds after releasing lift"), bHeld);
        Sample->ForwardStart = Ship->GetActorLocation();
        const float Yaw = Ship->GetActorRotation().Yaw;
        Sample->ForwardAxis = FRotator(0, Yaw, 0).Vector();
        Input::FInputFrame Forward;
        Forward.MoveX = Input::FInputFrame::Quantize(1.0f);
        Ship->ApplyInputFrame(Forward, Yaw, Flight::EPropulsionSteering::VelocityCorrection);
        Sample->ForwardStarted = Now;
        return false;
    }
    if (Now - Sample->ForwardStarted < 5.0) { return false; }
    TArray<FBTBThrusterReading> Readings;
    Ship->GatherThrusterReadings(Readings);
    bool bForwardThrust = false;
    for (const auto& Read : Readings)
    {
        bForwardThrust |= Read.Kind != Flight::EThrusterKind::Hover && Read.CurrentNewtons > 1.0f &&
            Read.PowerFraction >= 0.999f;
    }
    const double Advance = FVector::DotProduct(Ship->GetActorLocation() - Sample->ForwardStart, Sample->ForwardAxis);
    if ((Advance <= 100 || !bForwardThrust) && Now - Sample->ForwardStarted < 10.0) { return false; }
    Test->AddInfo(FString::Printf(TEXT("Generated forward %s: forward=%.1fcm thrust=%d"), *Name,
        Advance, bForwardThrust));
    Test->TestTrue(Name + TEXT(" moved forward under thrust"), Advance > 100 && bForwardThrust &&
        Ship->GetActorLocation().Z > Sample->Starts[0].Z + 100);
    Ship->Destroy();
    ++Sample->ClassIndex;
    Sample->Ships.Reset();
    Sample->Starts.Reset();
    Sample->Locked.Reset();
    Sample->Released = -1;
    Sample->CoastStarted = -1;
    Sample->ForwardStarted = -1;
    Sample->StableSince = -1;
    Sample->NextTraceTime = 5.0;
    Sample->TerrainWaitStarted = -1;
    return Sample->ClassIndex >= UE_ARRAY_COUNT(Classes);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBGeneratedVehicleFlight, "BTB.Editor.GeneratedVehicleFlight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBGeneratedVehicleFlight::RunTest(const FString&)
{
    auto Sample = MakeShared<FGeneratedFlightSample>();
    Sample->Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("Automation/GeneratedVehicleFlight") /
        FGuid::NewGuid().ToString(EGuidFormats::Digits);
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FObserveGeneratedFlight(this, Sample));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
