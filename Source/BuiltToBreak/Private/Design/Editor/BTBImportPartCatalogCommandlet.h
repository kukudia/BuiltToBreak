// Editor entry point for importing the legacy catalog once or validating the saved assets.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBImportPartCatalogCommandlet.generated.h"

UCLASS()
class UBTBImportPartCatalogCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UBTBImportPartCatalogCommandlet();
    virtual int32 Main(const FString& Params) override;
};
