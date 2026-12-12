// Workshop camera anchor. Disables stock spectator movement before input components are constructed.
#pragma once

#include "GameFramework/SpectatorPawn.h"
#include "BTBWorkshopPawn.generated.h"

UCLASS()
class ABTBWorkshopPawn : public ASpectatorPawn
{
    GENERATED_BODY()
public:
    ABTBWorkshopPawn();
};
