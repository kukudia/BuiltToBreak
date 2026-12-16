// Stable event IDs resolve to cooked, editable Sound Waves. Load once per GameInstance.
#include "BTBAudioTypes.h"
#include "Sound/SoundWave.h"

namespace BTB::Audio
{
const TCHAR* GetName(EBTBSfx Sfx)
{
    static const TCHAR* Names[] = {
        TEXT("Fire"), TEXT("Hit"), TEXT("Explosion"), TEXT("UI"),
        TEXT("Hover"), TEXT("BuildPlace"), TEXT("BuildDelete"), TEXT("BuildRotate"),
        TEXT("BuildError"), TEXT("Victory"), TEXT("Defeat"), TEXT("Cargo"),
        TEXT("Warning"), TEXT("Repair"), TEXT("Launch"), TEXT("Dig"), TEXT("Fill"), TEXT("Menu"),
        TEXT("Explore"), TEXT("Battle"), TEXT("Wind"), TEXT("Hangar"),
        TEXT("Engine"),
    };
    static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(EBTBSfx::Count));
    return Sfx < EBTBSfx::Count ? Names[static_cast<int32>(Sfx)] : TEXT("Unknown");
}

USoundWave* LoadWave(EBTBSfx Sfx)
{
    const FString Name = GetName(Sfx);
    return LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/BTB/Art/Audio/S_%s.S_%s"), *Name, *Name));
}
}
