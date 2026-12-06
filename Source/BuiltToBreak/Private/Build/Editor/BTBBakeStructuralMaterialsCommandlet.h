// Exposes the repeatable structural surface bake; existing authored assets are preserved.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBBakeStructuralMaterialsCommandlet.generated.h"

UCLASS()
class UBTBBakeStructuralMaterialsCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    virtual int32 Main(const FString& Params) override;
};
