// Exposes the repeatable editor bake for the physics debug profile.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBBakePhysicsDebugCommandlet.generated.h"

UCLASS()
class UBTBBakePhysicsDebugCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    virtual int32 Main(const FString& Params) override;
};
