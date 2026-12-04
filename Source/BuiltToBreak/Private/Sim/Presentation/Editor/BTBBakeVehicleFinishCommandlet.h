// Bakes the shared editable vehicle material.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBBakeVehicleFinishCommandlet.generated.h"

UCLASS()
class UBTBBakeVehicleFinishCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UBTBBakeVehicleFinishCommandlet();
    virtual int32 Main(const FString& Params) override;
};
