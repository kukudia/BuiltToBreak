// Combat HUD data shared by the Exploration and Siege stages.
#pragma once

#include "CoreMinimal.h"

class ABTBStructureActor;
class ABTBVehicle;

// Recent destruction feed, newest first. Negative Reward denotes a kill without siege settlement.
struct FBTBCombatNotice
{
    FString Victim;
    FString Killer;
    int32 Reward = -1;
    double ShownAt = 0.0;
};

struct FBTBNameplateTarget
{
    const ABTBVehicle* Ship = nullptr;
    FString Name;
    bool bFriendly = false;
    bool bElite = false;
};

enum class EBTBStructureMarker : uint8
{
    Building,
    Base
};

struct FBTBStructureNameplateTarget
{
    const ABTBStructureActor* Structure = nullptr;
    FString Name;
    EBTBStructureMarker Kind = EBTBStructureMarker::Building;
};

struct FBTBPlayerKillNotice
{
    FString Title;
    FString Detail;
    double ShownAt = -1.0;
};

class BUILTTOBREAK_API FBTBPlayerKillNotices
{
public:
    void Publish(FString Title, FString Detail);
    void Advance(double Now);
    double GetDuration() const;
    const FBTBPlayerKillNotice& GetCurrent() const { return Current; }
    int32 GetCount() const { return Count; }

private:
    FBTBPlayerKillNotice Current;
    TArray<FBTBPlayerKillNotice, TInlineAllocator<4>> Pending;
    int32 Count = 0;
    int32 Combined = 0;
};
