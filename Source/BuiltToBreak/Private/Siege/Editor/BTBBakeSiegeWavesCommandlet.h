// Saves the editable default wave profile without overwriting authored changes.
#pragma once
#include "Commandlets/Commandlet.h"
#include "BTBBakeSiegeWavesCommandlet.generated.h"

UCLASS()
class UBTBBakeSiegeWavesCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    int32 Main(const FString& Params) override;
};
