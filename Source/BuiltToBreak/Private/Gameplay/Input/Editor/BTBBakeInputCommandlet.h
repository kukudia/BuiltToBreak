// Saves the first editable Enhanced Input profile; run with -run=BTBBakeInput.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBBakeInputCommandlet.generated.h"

UCLASS()
class UBTBBakeInputCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UBTBBakeInputCommandlet();
    virtual int32 Main(const FString& Params) override;
};
