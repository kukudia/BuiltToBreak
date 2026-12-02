// Exposes the UE editor command line entry for design validation and conversion.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBMigrateDesignCommandlet.generated.h"

UCLASS()
class UBTBMigrateDesignCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UBTBMigrateDesignCommandlet();
    int32 Main(const FString& Params) override;
};
