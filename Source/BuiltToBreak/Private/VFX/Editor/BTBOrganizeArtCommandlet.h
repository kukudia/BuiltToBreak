// Editor migration entry: rename art with UE reference fixup and bake the shared debris smoke assets.
#pragma once

#include "Commandlets/Commandlet.h"
#include "BTBOrganizeArtCommandlet.generated.h"

UCLASS()
class UBTBOrganizeArtCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    virtual int32 Main(const FString& Params) override;
};
