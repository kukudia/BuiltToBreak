#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBGenerateDesignCommandlet.generated.h"

UCLASS()
class UBTBGenerateDesignCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UBTBGenerateDesignCommandlet();
    int32 Main(const FString& Params) override;
};
