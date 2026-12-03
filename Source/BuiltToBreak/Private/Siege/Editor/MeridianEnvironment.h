// Applies the editable Meridian lighting preset during a map bake or environment update.
#pragma once

#if WITH_EDITOR
class UWorld;

namespace BTB::Editor
{
void ApplyMeridianEnvironment(UWorld& World);
}
#endif
