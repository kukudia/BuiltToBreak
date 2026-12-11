// Applies the debug profile to real Chaos bodies and the world gravity read by flight control.
#include "Sim/Physics/BTBPhysicsDebugSubsystem.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Sim/Physics/BTBPhysicsDebugProfile.h"

bool UBTBPhysicsDebugSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBTBPhysicsDebugSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (auto* Asset = LoadObject<UBTBPhysicsDebugProfile>(nullptr, UBTBPhysicsDebugProfile::ObjectPath))
    {
        // PIE edits are used by the next session, including for hulls spawned mid-wave.
        Profile = DuplicateObject(Asset, this);
    }
    if (Profile && Profile->bOverrideGravity)
    {
        AWorldSettings& Settings = *InWorld.GetWorldSettings();
        // The world may already have cached GetGravityZ before BeginPlay.
        Settings.WorldGravityZ = FMath::Clamp(Profile->GravityZ, -9800.0f, 0.0f);
        Settings.bWorldGravitySet = true;
    }
}

void UBTBPhysicsDebugSubsystem::ConfigureHull(UPrimitiveComponent& Hull, float LinearDamping, float AngularDamping)
{
    const UWorld* World = Hull.GetWorld();
    const auto* Debug = World ? World->GetSubsystem<UBTBPhysicsDebugSubsystem>() : nullptr;
    const auto* Tuning = Debug ? Debug->Profile.Get() : nullptr;
    Hull.SetLinearDamping(LinearDamping * (Tuning ? FMath::Clamp(Tuning->LinearDampingScale, 0.0f, 10.0f) : 1.0f));
    Hull.SetAngularDamping(AngularDamping * (Tuning ? FMath::Clamp(Tuning->AngularDampingScale, 0.0f, 10.0f) : 1.0f));
    if (Tuning && Tuning->bOverrideSolverIterations)
    {
        if (FBodyInstance* Body = Hull.GetBodyInstance())
        {
            Body->SetPositionSolverIterationCount(FMath::Clamp(Tuning->PositionIterations, 1, 64));
            Body->SetVelocitySolverIterationCount(FMath::Clamp(Tuning->VelocityIterations, 0, 64));
            Body->SetOverrideIterationCounts(true);
        }
    }
}
