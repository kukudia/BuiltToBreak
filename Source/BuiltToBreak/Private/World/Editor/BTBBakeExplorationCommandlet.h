// Saves the playable exploration host and the editable outpost scene.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBBakeExplorationCommandlet.generated.h"

UCLASS()
class UBTBBakeExplorationCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UBTBBakeExplorationCommandlet();
    virtual int32 Main(const FString& Params) override;
};
