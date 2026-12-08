// Creates the shared, editable vehicle status lamp material.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBBakeStatusLampCommandlet.generated.h"

UCLASS()
class UBTBBakeStatusLampCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UBTBBakeStatusLampCommandlet();
    virtual int32 Main(const FString& Params) override;
};
