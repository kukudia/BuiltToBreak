// Applies the editable Meridian lighting preset during a map bake or environment update.
#pragma once

#if WITH_EDITOR
#include "CoreTypes.h"

class UWorld;

namespace BTB::Editor
{
void ApplyMeridianEnvironment(UWorld& World);
// Assigns the base palette to untouched slots. Returns the number of changed slots.
int32 ApplyMeridianFinishes(UWorld& World);
}
#endif
