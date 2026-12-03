// Exposes the editor-only Meridian map bake to UnrealEditor-Cmd.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBBakeMeridianCommandlet.generated.h"

UCLASS()
class UBTBBakeMeridianCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UBTBBakeMeridianCommandlet();
    virtual int32 Main(const FString& Params) override;
};
