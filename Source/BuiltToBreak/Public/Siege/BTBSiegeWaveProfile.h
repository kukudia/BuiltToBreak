// Authoring asset for the Siege enemy roster and wave progression.
#pragma once
#include "Engine/DataAsset.h"
#include "BTBSiegeWaveProfile.generated.h"

UCLASS()
class BUILTTOBREAK_API UBTBSiegeWaveProfile : public UDataAsset
{
    GENERATED_BODY()

public:
    static constexpr const TCHAR* ObjectPath = TEXT("/Game/BTB/Data/Siege/DA_SiegeWaves.DA_SiegeWaves");

    // Project-relative JSON paths for enemy designs. Normal waves draw from this roster;
    // elite waves use the design with the most modules.
    UPROPERTY(EditAnywhere, Category = "Roster")
    TArray<FFilePath> EnemyDesigns;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "1"))
    int32 FirstWaveSize = 2;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "0"))
    int32 WaveGrowth = 1;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "1"))
    int32 MaximumWaveSize = 48;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "1"))
    int32 MaximumActiveEnemies = 4;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "0"))
    int32 KillReward = 120;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "0"))
    int32 CompletionReward = 350;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "0"))
    int32 EliteEveryNWaves = 5;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "1"))
    int32 EliteRewardMultiplier = 2;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "0"))
    int32 SwarmEveryNWaves = 3;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "1"))
    int32 SwarmSizeMultiplier = 2;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "0"))
    int32 SpawnSeed = 14741;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "0.1", Units = "s"))
    float FirstSpawnDelay = 5.0f;

    UPROPERTY(EditAnywhere, Category = "Waves", meta = (ClampMin = "0.1", Units = "s"))
    float SpawnInterval = 3.0f;
};
