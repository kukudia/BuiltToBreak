// Editor entry for the original modular outpost layout, lighting and material assets.
#pragma once

#if WITH_EDITOR
class UWorld;
namespace BTB::Editor
{
bool AuthorExplorationOutpost(UWorld& World);
bool AddMissingOutpostApproachMarkers(UWorld& World, bool& bAdded);
bool UpgradeOutpostSignalHousings(UWorld& World, bool& bChanged);
bool RefreshExplorationOutpostMaterials();
}
#endif
