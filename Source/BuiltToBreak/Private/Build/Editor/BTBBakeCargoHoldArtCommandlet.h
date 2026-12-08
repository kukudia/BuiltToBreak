// Bakes the three storage shells into editable Art assets and verifies saved packages.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBBakeCargoHoldArtCommandlet.generated.h"

UCLASS()
class UBTBBakeCargoHoldArtCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    virtual int32 Main(const FString& Params) override;
};
