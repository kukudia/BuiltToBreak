// Editable debug controls for world gravity and Chaos hulls. Values are read when play starts.
#pragma once

#include "Engine/DataAsset.h"
#include "BTBPhysicsDebugProfile.generated.h"

UCLASS(DisplayName = "BTB Physics Debug Profile")
class BUILTTOBREAK_API UBTBPhysicsDebugProfile : public UDataAsset
{
    GENERATED_BODY()

public:
    static constexpr const TCHAR* PackagePath = TEXT("/Game/BTB/Data/Physics/DA_PhysicsDebug");
    static constexpr const TCHAR* ObjectPath = TEXT("/Game/BTB/Data/Physics/DA_PhysicsDebug.DA_PhysicsDebug");

    UPROPERTY(EditAnywhere, Category = "World Gravity")
    bool bOverrideGravity = false;

    // Zero is weightlessness; negative values pull down. Actors with gravity disabled stay exempt.
    UPROPERTY(EditAnywhere, Category = "World Gravity",
        meta = (EditCondition = "bOverrideGravity", Units = "cm/s^2", ClampMin = "-9800", ClampMax = "0"))
    float GravityZ = -980.0f;

    // Scale each hull or detached fragment's authored drag without replacing its base settings.
    UPROPERTY(EditAnywhere, Category = "Hull Damping", meta = (ClampMin = "0", ClampMax = "10"))
    float LinearDampingScale = 1.0f;

    UPROPERTY(EditAnywhere, Category = "Hull Damping", meta = (ClampMin = "0", ClampMax = "10"))
    float AngularDampingScale = 1.0f;

    UPROPERTY(EditAnywhere, Category = "Chaos Solver")
    bool bOverrideSolverIterations = false;

    UPROPERTY(EditAnywhere, Category = "Chaos Solver",
        meta = (EditCondition = "bOverrideSolverIterations", ClampMin = "1", ClampMax = "64"))
    int32 PositionIterations = 8;

    UPROPERTY(EditAnywhere, Category = "Chaos Solver",
        meta = (EditCondition = "bOverrideSolverIterations", ClampMin = "0", ClampMax = "64"))
    int32 VelocityIterations = 2;
};
