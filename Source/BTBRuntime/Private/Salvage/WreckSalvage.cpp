// Wreck conversion rules and salvage settings validation.
#include "Salvage/WreckSalvage.h"

namespace BTB::Salvage
{
FSalvageSettings FSalvageSettings::FromUnityDefaults()
{
    FSalvageSettings Settings;
    Settings.CoinsPerBlock = 2;
    Settings.SpecialPartChance = 0.08f;
    Settings.CoinDropChance = 0.3f;
    Settings.SpecialPartResources = {
        TEXT("Blocks/PowerGeneratingUnit"),
        TEXT("Blocks/Turret"),
        TEXT("Blocks/UniversalThruster"),
        TEXT("Blocks/HoverThruster"),
        TEXT("Blocks/RepairBotContianer")};
    Settings.CleanupDelaySeconds = 5.0f;
    Settings.MinimumFragmentLifetimeSeconds = 10.0f;
    Settings.MaxCurrencyPackets = 64;
    return Settings;
}

bool FSalvageSettings::Validate(FString& OutError) const
{
    if (CoinsPerBlock < 1)
    {
        OutError = TEXT("Salvage coinsPerBlock must be at least 1");
        return false;
    }
    if (SpecialPartChance < 0.0f || SpecialPartChance > 1.0f || CoinDropChance < 0.0f || CoinDropChance > 1.0f ||
        !FMath::IsFinite(SpecialPartChance) || !FMath::IsFinite(CoinDropChance))
    {
        OutError = TEXT("Salvage chances must be finite and within 0..1");
        return false;
    }
    if (MaxCurrencyPackets < 8)
    {
        OutError = TEXT("Salvage maxCurrencyPackets must be at least 8");
        return false;
    }
    if (CleanupDelaySeconds < 0.0f || MinimumFragmentLifetimeSeconds < 0.0f)
    {
        OutError = TEXT("Salvage lifetimes cannot be negative");
        return false;
    }
    OutError.Reset();
    return true;
}

FString NormalizeResourcePath(const FString& Path)
{
    FString Result = Path;
    Result.TrimStartAndEndInline();
    Result.ReplaceInline(TEXT("\\"), TEXT("/"));
    if (Result.StartsWith(TEXT("Assets/Resources/"), ESearchCase::IgnoreCase))
    {
        Result.RightChopInline(17);
    }
    else if (Result.StartsWith(TEXT("Resources/"), ESearchCase::IgnoreCase))
    {
        Result.RightChopInline(10);
    }
    if (Result.EndsWith(TEXT(".prefab"), ESearchCase::IgnoreCase))
    {
        Result.LeftChopInline(7);
    }
    return Result;
}

bool IsSpecialPartResource(const FSalvageSettings& Settings, const FString& ResourcePath)
{
    const FString Candidate = NormalizeResourcePath(ResourcePath);
    for (const FString& Listed : Settings.SpecialPartResources)
    {
        if (NormalizeResourcePath(Listed).Equals(Candidate, ESearchCase::CaseSensitive))
        {
            return true;
        }
    }
    return false;
}

FWreckConversion ConvertWreckBlock(const FSalvageSettings& Settings, const FString& ResourcePath,
    bool bEnemyFaction, bool bAlreadyConverted, FRandomStream& Random)
{
    FWreckConversion Result;
    if (bAlreadyConverted || !bEnemyFaction)
    {
        return Result;
    }

    bool bSpecial = false;
    // Matches the source's short-circuit: the special roll only exists for listed module paths.
    if (IsSpecialPartResource(Settings, ResourcePath))
    {
        bSpecial = Random.FRand() < Settings.SpecialPartChance;
    }

    if (!bSpecial && Random.FRand() >= Settings.CoinDropChance)
    {
        return Result;
    }

    Result.bHasDrop = true;
    Result.Drop.Kind = bSpecial ? ECargoKind::SpecialPart : ECargoKind::Coins;
    Result.Drop.ResourcePath = bSpecial ? NormalizeResourcePath(ResourcePath) : FString();
    Result.Drop.Amount = bSpecial ? 1 : FMath::Max(1, Settings.CoinsPerBlock);
    return Result;
}
}
