// Runtime-created submix with the dynamic flag set. DynamicConnect refuses non-dynamic parents.
#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundSubmix.h"
#include "BTBDynamicSubmix.generated.h"

UCLASS()
class BTBAUDIO_API UBTBDynamicSubmix : public USoundSubmix
{
    GENERATED_BODY()

public:
    UBTBDynamicSubmix();
};
