// Loads the physics debug asset once per play world and applies it to newly assembled hulls.
#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "BTBPhysicsDebugSubsystem.generated.h"

class UBTBPhysicsDebugProfile;
class UPrimitiveComponent;

UCLASS()
class BUILTTOBREAK_API UBTBPhysicsDebugSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    static void ConfigureHull(UPrimitiveComponent& Hull, float LinearDamping, float AngularDamping);

protected:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
    UPROPERTY(Transient)
    TObjectPtr<const UBTBPhysicsDebugProfile> Profile;
};
