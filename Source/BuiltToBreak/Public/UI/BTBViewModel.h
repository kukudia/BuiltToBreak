// Base class for UMG view models. Widgets bind to one delegate and never query the game mode directly.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "BTBViewModel.generated.h"

DECLARE_MULTICAST_DELEGATE(FBTBViewModelChanged);

UCLASS(Abstract)
class BUILTTOBREAK_API UBTBViewModel : public UObject
{
    GENERATED_BODY()

public:
    FBTBViewModelChanged OnChanged;

    void MarkChanged()
    {
        ++Version;
        OnChanged.Broadcast();
    }

    int32 GetVersion() const { return Version; }

private:
    int32 Version = 0;
};
