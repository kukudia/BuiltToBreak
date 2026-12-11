// Registers the editable dedicated Base Core in the production part catalog.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBAddBaseCoreCommandlet.generated.h"

UCLASS()
class UBTBAddBaseCoreCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    int32 Main(const FString& Params) override;
};
