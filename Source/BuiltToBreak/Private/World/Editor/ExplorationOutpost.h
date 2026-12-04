// Editor entry for the original modular outpost layout, lighting and material assets.
#pragma once

#if WITH_EDITOR
class UWorld;
namespace BTB::Editor
{
bool AuthorExplorationOutpost(UWorld& World);
bool RefreshExplorationOutpostMaterials();
}
#endif
