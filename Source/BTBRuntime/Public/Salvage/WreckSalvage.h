// Ports Unity's SalvageSettings/WreckSalvage: deterministic wreck conversion into a special part or coin packet.
// The world layer owns the drop actors; this core only decides whether a module survives and what it yields.
#pragma once

#include "CoreMinimal.h"
#include "Salvage/Cargo.h"

namespace BTB::Salvage
{
// Mirrors Assets/Resources/Salvage/Settings.asset of the pinned Unity build.
struct BTBRUNTIME_API FSalvageSettings
{
    int32 CoinsPerBlock = 2;
    float SpecialPartChance = 0.08f;
    float CoinDropChance = 0.3f;
    // Short resource paths such as "Blocks/PowerGeneratingUnit".
    TArray<FString> SpecialPartResources;
    float CleanupDelaySeconds = 5.0f;
    float MinimumFragmentLifetimeSeconds = 10.0f;
    int32 MaxCurrencyPackets = 64;

    static FSalvageSettings FromUnityDefaults();
    bool Validate(FString& OutError) const;
};

// Unity compares BuildManager.ConvertToResourcesPath on both sides. UE accepts either the Unity asset path
// ("Assets/Resources/Blocks/X.prefab") or the short Resources path and normalizes both to "Blocks/X".
BTBRUNTIME_API FString NormalizeResourcePath(const FString& Path);

struct BTBRUNTIME_API FWreckConversion
{
    // True when this call produces a packet. A converted module never produces a second packet.
    bool bHasDrop = false;
    FCargoItem Drop;
};

// bEnemyFaction mirrors UnitFaction.Enemy. Non-enemy wrecks spill authored cargo elsewhere but never roll loot.
// The source rolls the special-part check first and only rolls the coin chance when no special part survived; a
// path outside SpecialPartResources consumes no special roll at all. Callers pass one deterministic stream.
BTBRUNTIME_API FWreckConversion ConvertWreckBlock(const FSalvageSettings& Settings, const FString& ResourcePath,
    bool bEnemyFaction, bool bAlreadyConverted, FRandomStream& Random);

BTBRUNTIME_API bool IsSpecialPartResource(const FSalvageSettings& Settings, const FString& ResourcePath);
}
