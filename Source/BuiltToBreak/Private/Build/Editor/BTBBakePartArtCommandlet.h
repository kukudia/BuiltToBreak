// Editor entry point for the repeatable POLYGON art and workshop icon bake.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBBakePartArtCommandlet.generated.h"

UCLASS()
class UBTBBakePartArtCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UBTBBakePartArtCommandlet();
    virtual int32 Main(const FString& Params) override;
};
