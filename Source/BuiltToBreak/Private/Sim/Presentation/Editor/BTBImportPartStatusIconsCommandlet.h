// Imports the checked-in status PNGs as editable textures and a palette.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBImportPartStatusIconsCommandlet.generated.h"

UCLASS()
class UBTBImportPartStatusIconsCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UBTBImportPartStatusIconsCommandlet();
    virtual int32 Main(const FString& Params) override;
};
