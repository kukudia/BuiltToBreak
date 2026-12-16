// SFX identifiers and loop identifiers shared by runtime audio and automation tests.
#pragma once

#include "CoreMinimal.h"

class USoundWave;

namespace BTB::Audio
{
enum class EBTBSfx : uint8
{
    Fire = 0,
    Hit,
    Explosion,
    UI,
    Hover,
    // Workshop feedback. Kept after the combat/UI set so existing SFX ids stay stable for saved data
    // and benchmarks.
    BuildPlace,
    BuildDelete,
    BuildRotate,
    BuildError,
    Victory,
    Defeat,
    Cargo,
    Warning,
    Repair,
    Launch,
    Dig,
    Fill,
    Menu,
    Explore,
    Battle,
    Wind,
    Hangar,
    Engine,
    Count,
};

enum class EScene : uint8
{
    Menu, Workshop, Exploration, Deployment, Battle, Returning, Victory, Defeat
};

BTBAUDIO_API const TCHAR* GetName(EBTBSfx Sfx);
BTBAUDIO_API USoundWave* LoadWave(EBTBSfx Sfx);
}
