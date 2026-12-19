// Creates the editable flight-surface definitions and merges them into the shipped catalog.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBAddFlightSurfacePartsCommandlet.generated.h"

UCLASS()
class UBTBAddFlightSurfacePartsCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    int32 Main(const FString& Params) override;
};
