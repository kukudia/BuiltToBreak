// Fixed-size simultaneous fracture burst and its frame cost/backlog report.
#include "Diagnostics/BTBFractureBurstGameMode.h"

#include "Assembly/ShipAssembly.h"
#include "Design/DesignStore.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "UObject/UObjectGlobals.h"

ABTBFractureBurstGameMode::ABTBFractureBurstGameMode()
{
    DefaultPawnClass = nullptr;
    HUDClass = nullptr;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ABTBFractureBurstGameMode::StartPlay()
{
    Super::StartPlay();
    FParse::Value(FCommandLine::Get(), TEXT("FractureShips="), ShipsToBreak);
    ShipsToBreak = FMath::Clamp(ShipsToBreak, 1, 32);
    OutputPath = FPaths::ProjectSavedDir() / TEXT("BTBFracture/fracture-burst.json");
    FString Override;
    if (FParse::Value(FCommandLine::Get(), TEXT("FractureReport="), Override) && !Override.IsEmpty())
    {
        OutputPath = FPaths::ConvertRelativePathToFull(Override);
    }

    for (int32 Index = 0; Index < ShipsToBreak; ++Index)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        ABTBVehicle* Ship = GetWorld()->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(),
            FVector(-6000.0f + Index * 1600.0f, 0.0f, 2500.0f), FRotator::ZeroRotator, Params);
        if (!Ship)
        {
            continue;
        }
        Ship->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
        Ship->PartCatalogFile.FilePath = TEXT("Config/DesignParts.json");
        // Keep the fixture intact until the scripted hit even if a hull contacts the map.
        Ship->GetDamageModel().SetCollisionScale(0.0f);
        FString Error;
        if (!Ship->InitializeVehicle(Error))
        {
            Ship->Destroy();
            continue;
        }
        Ship->GetHull()->SetSimulatePhysics(true);
        Ship->GetHull()->SetPhysicsLinearVelocity(FVector(500.0f, 0.0f, 0.0f));
        Ships.Add(Ship);
    }

    StartSeconds = GetWorld()->GetTimeSeconds();
}

int32 ABTBFractureBurstGameMode::FindArticulationPart(const ABTBVehicle& Vehicle) const
{
    const BTB::Assembly::FShipBody& Body = Vehicle.GetAssembly();
    for (int32 Removed = 0; Removed < Body.Parts.Num(); ++Removed)
    {
        if (Removed == Body.CockpitPartIndex)
        {
            continue;
        }
        TBitArray<> Visited(false, Body.Parts.Num());
        Visited[Removed] = true;
        int32 Components = 0;
        TArray<int32> Stack;
        for (int32 Root = 0; Root < Body.Parts.Num() && Components <= 1; ++Root)
        {
            if (Visited[Root])
            {
                continue;
            }
            ++Components;
            Visited[Root] = true;
            Stack.Reset();
            Stack.Add(Root);
            while (!Stack.IsEmpty())
            {
                const int32 Current = Stack.Pop(EAllowShrinking::No);
                for (const int32 Neighbor : Vehicle.GetGraph().GetNeighbors(Current))
                {
                    if (!Visited[Neighbor])
                    {
                        Visited[Neighbor] = true;
                        Stack.Add(Neighbor);
                    }
                }
            }
        }
        if (Components > 1)
        {
            return Removed;
        }
    }
    return INDEX_NONE;
}

void ABTBFractureBurstGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bFinished)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (!bBurstDone)
    {
        if (Now - StartSeconds < 0.5)
        {
            return;
        }

        TArray<int32> Targets;
        Targets.Reserve(Ships.Num());
        for (const ABTBVehicle* Ship : Ships)
        {
            Targets.Add(IsValid(Ship) ? FindArticulationPart(*Ship) : INDEX_NONE);
        }
        ObjectsBefore = GUObjectArray.GetObjectArrayNum();
        const double Start = FPlatformTime::Seconds();
        for (int32 Index = 0; Index < Ships.Num(); ++Index)
        {
            ABTBVehicle* Ship = Ships[Index];
            const int32 Articulation = Targets[Index];
            if (!IsValid(Ship) || Articulation == INDEX_NONE)
            {
                continue;
            }
            Ship->GetDamageModel().ApplyDamage(Articulation, 1.0e6f, Now);
            if (Ship->FractureDestroyedParts())
            {
                ++Fractured;
                Fragments += Ship->GetFragmentCount();
                Retained += Ship->GetRetainedPartCount();
            }
        }
        BurstMs = (FPlatformTime::Seconds() - Start) * 1000.0;
        BurstSeconds = Now;
        ObjectsAfterBurst = GUObjectArray.GetObjectArrayNum();
        bBurstDone = true;
        return;
    }

    if (Now - BurstSeconds >= SettleSeconds)
    {
        ObjectsAfterSettle = GUObjectArray.GetObjectArrayNum();
        Finish();
    }
}

void ABTBFractureBurstGameMode::Finish()
{
    if (bFinished)
    {
        return;
    }
    bFinished = true;
    SetActorTickEnabled(false);

    const int32 ObjectDelta = ObjectsAfterSettle - ObjectsBefore;
    const bool bPassed = Ships.Num() == ShipsToBreak && Fractured == ShipsToBreak && Fragments > 0 && Retained > 0 &&
        BurstMs <= 33.0 && ObjectDelta <= 1000;
    TSharedPtr<FJsonObject> Report = MakeShared<FJsonObject>();
    Report->SetNumberField(TEXT("schemaVersion"), 1);
    Report->SetStringField(TEXT("tool"), TEXT("BTBFractureBurst"));
    Report->SetBoolField(TEXT("passed"), bPassed);
    Report->SetNumberField(TEXT("ships"), Ships.Num());
    Report->SetNumberField(TEXT("requestedShips"), ShipsToBreak);
    Report->SetNumberField(TEXT("fractured"), Fractured);
    Report->SetNumberField(TEXT("fragments"), Fragments);
    Report->SetNumberField(TEXT("retainedParts"), Retained);
    Report->SetNumberField(TEXT("burstMs"), BurstMs);
    Report->SetNumberField(TEXT("objectsBefore"), ObjectsBefore);
    Report->SetNumberField(TEXT("objectsAfterBurst"), ObjectsAfterBurst);
    Report->SetNumberField(TEXT("objectsAfterSettle"), ObjectsAfterSettle);
    Report->SetNumberField(TEXT("objectDeltaAfterSettle"), ObjectDelta);
    Report->SetNumberField(TEXT("settleSeconds"), SettleSeconds);

    FString Json;
    const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
    FJsonSerializer::Serialize(Report.ToSharedRef(), Writer);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutputPath), true);
    const bool bSaved = FFileHelper::SaveStringToFile(Json, *OutputPath);
    UE_LOG(LogTemp, Display, TEXT("BTBFractureBurst: %s | %s | ships=%d fractured=%d fragments=%d burst=%.3fms"),
        bPassed && bSaved ? TEXT("PASS") : TEXT("FAIL"), *OutputPath, Ships.Num(), Fractured, Fragments, BurstMs);
    FPlatformMisc::RequestExitWithStatus(false, bPassed && bSaved ? 0 : 1);
}
