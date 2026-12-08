// Combat HUD data shared by the Exploration and Siege stages.
#pragma once

#include "CoreMinimal.h"

class ABTBVehicle;

struct FBTBNameplateTarget
{
    const ABTBVehicle* Ship = nullptr;
    FString Name;
    bool bFriendly = false;
    bool bElite = false;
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
