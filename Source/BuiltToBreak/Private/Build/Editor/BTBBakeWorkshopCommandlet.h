// Exposes the editor-only workshop map bake to UnrealEditor-Cmd.
#pragma once

#include "Commandlets/Commandlet.h"
#include "CoreMinimal.h"
#include "BTBBakeWorkshopCommandlet.generated.h"

UCLASS()
class UBTBBakeWorkshopCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UBTBBakeWorkshopCommandlet();
    virtual int32 Main(const FString& Params) override;
};
