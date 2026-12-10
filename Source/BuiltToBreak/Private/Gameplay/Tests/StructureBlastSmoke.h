// Packaged-game probe for the cockpit-to-structure explosion path.
#pragma once

#include "CoreMinimal.h"

class ABTBStructureActor;

namespace BTB::Tests
{
bool CheckStructureBlast(ABTBStructureActor& Structure, FString& OutError);
}
