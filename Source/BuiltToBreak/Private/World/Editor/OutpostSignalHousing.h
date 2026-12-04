// Loads or bakes the original, reusable Outpost signal housing mesh.
#pragma once

#if WITH_EDITOR
class UStaticMesh;
class UMaterial;

namespace BTB::Editor
{
UStaticMesh* LoadOrBakeOutpostSignalHousing(UMaterial& Material);
}
#endif
