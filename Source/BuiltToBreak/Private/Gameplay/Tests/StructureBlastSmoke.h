// Packaged-game probe for the cockpit-to-structure explosion path.
#pragma once

#include "CoreMinimal.h"

class ABTBStructureActor;

namespace BTB::Tests
{
void RunStructureBlastSmoke(ABTBStructureActor& Structure, TFunction<void(bool, const FString&)> Report);
}
