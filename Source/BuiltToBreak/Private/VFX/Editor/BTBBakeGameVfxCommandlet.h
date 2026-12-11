// Editor entry point for copying VFX dependencies and creating the default profile.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBBakeGameVfxCommandlet.generated.h"

UCLASS()
class UBTBBakeGameVfxCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    virtual int32 Main(const FString& Params) override;
};
