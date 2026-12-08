// Bakes the editable jet mesh and unlit material used by the flight presentation.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBBakeThrusterJetCommandlet.generated.h"

UCLASS()
class UBTBBakeThrusterJetCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UBTBBakeThrusterJetCommandlet();
    virtual int32 Main(const FString& Params) override;
};
