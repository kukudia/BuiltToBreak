// Exercises world-space particle ownership, total-speed emission, per-puff brightness and cleanup.
#include "VFX/BTBDebrisSmoke.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBWorldVfx.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBDebrisSmokeTest, "BTB.VFX.DebrisSmoke",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBDebrisSmokeTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    auto* Smoke = World->GetSubsystem<UBTBDebrisSmoke>();
    const auto* Profile = World->GetSubsystem<UBTBWorldVfx>()->GetProfile();
    if (!TestTrue(TEXT("Real saved smoke mesh is configured"), Profile && Profile->DebrisSmokeMesh))
    {
        return false;
    }
    // Saved V4 tuning: header defaults alone do not change DA_GameVFX.
    TestEqual(TEXT("Saved smoke diameter is thickened to 400 cm"), Profile->DebrisSmokeDiameter, 400.0f, 0.01f);
    TestEqual(TEXT("Saved spawn rate coefficient is raised to 100 per second"), Profile->DebrisSmokeRate, 100.0f, 0.01f);
    TestEqual(TEXT("Saved minimum total speed is 70 cm/s"), Profile->DebrisSmokeMinimumSpeed, 70.0f, 0.01f);
    TestEqual(TEXT("Saved full total speed is 800 cm/s"), Profile->DebrisSmokeFullSpeed, 800.0f, 0.01f);
    TestEqual(TEXT("Saved smoke budget stays 2048"), Profile->DebrisSmokeParticleBudget, 2048);
    TestTrue(TEXT("Saved per-puff brightness range is valid"), Profile->DebrisSmokeBrightnessMin > 0.0f &&
        Profile->DebrisSmokeBrightnessMax > Profile->DebrisSmokeBrightnessMin);

    AActor* Actor = World->SpawnActor<AActor>();
    auto* Body = NewObject<UStaticMeshComponent>(Actor);
    Actor->SetRootComponent(Body);
    Actor->AddInstanceComponent(Body);
    Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Body->RegisterComponent();
    Body->SetSimulatePhysics(true);
    Body->SetEnableGravity(false);
    Smoke->Attach(*Body);
    Smoke->Tick(0.25f);
    TestEqual(TEXT("Stationary debris emits no smoke"), Smoke->GetParticleCount(), 0);

    const float Minimum = Profile->DebrisSmokeMinimumSpeed;
    const float Full = Profile->DebrisSmokeFullSpeed;
    Body->SetPhysicsLinearVelocity(FVector(Minimum * 0.5f, 0, 0));
    Smoke->Tick(0.25f);
    TestEqual(TEXT("Horizontal motion below the minimum total speed emits no smoke"), Smoke->GetParticleCount(), 0);

    // Total speed drives emission: pure horizontal motion now reaches the full rate.
    Body->SetPhysicsLinearVelocity(FVector(Full, 0, 0));
    const uint64 HorizontalStart = Smoke->GetEmittedCount(*Body);
    Smoke->Tick(0.5f);
    const int32 HorizontalCount = static_cast<int32>(Smoke->GetEmittedCount(*Body) - HorizontalStart);
    TestEqual(TEXT("Full-speed horizontal motion emits at the full rate"), HorizontalCount, 50);

    const int32 BrightPuffs = Smoke->GetParticleCount();
    TestEqual(TEXT("Horizontal full-speed debris creates puffs"), BrightPuffs, HorizontalCount);
    const auto* Batch = Smoke->GetBatch();
    if (TestTrue(TEXT("Shared smoke batch exists"), Batch != nullptr))
    {
        TestEqual(TEXT("Smoke batch carries fade and brightness custom data"), Batch->NumCustomDataFloats, 2);
        float MinBrightness = TNumericLimits<float>::Max();
        float MaxBrightness = -TNumericLimits<float>::Max();
        bool bBrightnessMatches = true;
        bool bFadeInRange = true;
        for (int32 Index = 0; Index < BrightPuffs; ++Index)
        {
            const float Brightness = Smoke->GetPuffBrightness(Index);
            MinBrightness = FMath::Min(MinBrightness, Brightness);
            MaxBrightness = FMath::Max(MaxBrightness, Brightness);
            bBrightnessMatches &= Batch->PerInstanceSMCustomData.IsValidIndex(Index * 2 + 1) &&
                FMath::IsNearlyEqual(Batch->PerInstanceSMCustomData[Index * 2 + 1], Brightness, 1e-4f);
            bFadeInRange &= Batch->PerInstanceSMCustomData.IsValidIndex(Index * 2) &&
                Batch->PerInstanceSMCustomData[Index * 2] >= 0.0f &&
                Batch->PerInstanceSMCustomData[Index * 2] <= 1.0f;
        }
        TestTrue(TEXT("Puff brightness stays inside the configured range"),
            MinBrightness >= Profile->DebrisSmokeBrightnessMin - 0.001f &&
            MaxBrightness <= Profile->DebrisSmokeBrightnessMax + 0.001f);
        TestTrue(TEXT("Brightness varies between puffs"), MaxBrightness - MinBrightness > 0.05f);
        TestTrue(TEXT("Batch custom data 1 matches each puff brightness"), bBrightnessMatches);
        TestTrue(TEXT("Batch custom data 0 keeps fade in range"), bFadeInRange);
        FTransform First;
        if (TestTrue(TEXT("First instance transform resolves"), Batch->GetInstanceTransform(0, First, true)))
        {
            const float Scale = First.GetScale3D().X;
            const float MinScale = Profile->DebrisSmokeDiameter / 100.0f * 0.65f * 0.45f;
            const float MaxScale = Profile->DebrisSmokeDiameter / 100.0f * 1.15f * 1.45f;
            TestTrue(TEXT("Rendered puff scale reflects the thicker smoke diameter"),
                Scale >= MinScale - 0.01f && Scale <= MaxScale + 0.01f);
        }
    }

    // Vertical motion at the same total speed keeps the same rate: no axis is special anymore.
    Body->SetPhysicsLinearVelocity(FVector(0, 0, -Full));
    const uint64 VerticalStart = Smoke->GetEmittedCount(*Body);
    Smoke->Tick(0.5f);
    const int32 VerticalCount = static_cast<int32>(Smoke->GetEmittedCount(*Body) - VerticalStart);
    TestEqual(TEXT("Full-speed vertical motion emits at the same total-speed rate"), VerticalCount, HorizontalCount);

    const float HalfSpeed = (Minimum + Full) * 0.5f;
    Body->SetPhysicsLinearVelocity(FVector(HalfSpeed, 0, 0));
    const uint64 HalfStart = Smoke->GetEmittedCount(*Body);
    Smoke->Tick(0.5f);
    const int32 HalfCount = static_cast<int32>(Smoke->GetEmittedCount(*Body) - HalfStart);
    TestTrue(TEXT("Half-speed horizontal motion emits at a lower rate"), HalfCount > 0 && HalfCount < VerticalCount);

    Body->SetPhysicsLinearVelocity(FVector(0, 0, -Full));
    for (int32 Frame = 0; Frame < 150; ++Frame)
    {
        const uint64 Before = Smoke->GetEmittedCount(*Body);
        Smoke->Tick(0.1f);
        TestTrue(TEXT("Moving debris emits in every interval beyond the former duration"),
            Smoke->GetEmittedCount(*Body) > Before);
    }
    TestEqual(TEXT("Emitter has no elapsed-time cap"), Smoke->GetSourceCount(), 1);
    Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
    const uint64 Stopped = Smoke->GetEmittedCount(*Body);
    for (int32 Frame = 0; Frame < 60; ++Frame)
    {
        Smoke->Tick(0.05f);
    }
    TestEqual(TEXT("Stopping reduces spawn rate to zero"), Smoke->GetEmittedCount(*Body), Stopped);
    TestEqual(TEXT("Old smoke drains while the source stays alive"), Smoke->GetParticleCount(), 0);
    Body->SetPhysicsLinearVelocity(FVector(0, 0, -Full));
    Smoke->Tick(0.25f);
    TestTrue(TEXT("Motion resumes emission without reattaching"), Smoke->GetParticleCount() > 0);
    Actor->Destroy();
    Smoke->Tick(0.1f);
    TestEqual(TEXT("Destroyed source is released"), Smoke->GetSourceCount(), 0);
    TestTrue(TEXT("Existing puffs outlive the source"), Smoke->GetParticleCount() > 0);
    for (int32 Frame = 0; Frame < 160; ++Frame)
    {
        Smoke->Tick(0.05f);
    }
    TestEqual(TEXT("World smoke naturally drains"), Smoke->GetParticleCount(), 0);

    // Force saturation cheaply, restoring the real authored asset value at scope exit.
    auto* EditableProfile = const_cast<UBTBVfxProfile*>(Profile);
    const int32 OriginalBudget = EditableProfile->DebrisSmokeParticleBudget;
    ON_SCOPE_EXIT { EditableProfile->DebrisSmokeParticleBudget = OriginalBudget; };
    EditableProfile->DebrisSmokeParticleBudget = 64;
    TArray<UStaticMeshComponent*> Sources;
    for (int32 Index = 0; Index < 8; ++Index)
    {
        auto* Debris = World->SpawnActor<AActor>();
        auto* Part = NewObject<UStaticMeshComponent>(Debris);
        Debris->SetRootComponent(Part);
        Debris->AddInstanceComponent(Part);
        Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
        Part->RegisterComponent();
        Part->SetEnableGravity(false);
        Part->SetSimulatePhysics(true);
        Part->SetPhysicsLinearVelocity(FVector(0, 0, -Full));
        Sources.Add(Part);
        Smoke->Attach(*Part);
    }
    for (int32 Interval = 0; Interval < 30; ++Interval)
    {
        TArray<uint64> Before;
        for (auto* Part : Sources)
        {
            Before.Add(Smoke->GetEmittedCount(*Part));
        }
        Smoke->Tick(0.5f);
        TestTrue(TEXT("Shared particle budget stays bounded under saturation"), Smoke->GetParticleCount() <= 64);
        for (int32 Index = 0; Index < Sources.Num(); ++Index)
        {
            TestTrue(TEXT("No emitter is starved when the shared budget fills"),
                Smoke->GetEmittedCount(*Sources[Index]) > Before[Index]);
        }
    }
    return true;
}
#endif
