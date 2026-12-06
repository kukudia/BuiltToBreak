// Grants full searches in round-robin order without changing the order shots are resolved.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Siege
{
inline constexpr int32 DefenderTurretSearchesPerFrame = 16;
inline constexpr double DefenderTurretSearchInterval = 0.2;

template <typename FTryGrant>
void GrantDefenderTurretSearches(int32 MountCount, int32& NextMount, FTryGrant&& TryGrant)
{
    if (MountCount == 0)
    {
        NextMount = 0;
        return;
    }

    int32 Index = NextMount % MountCount;
    int32 Granted = 0;
    for (int32 Visited = 0; Visited < MountCount; ++Visited)
    {
        const int32 Candidate = Index;
        Index = (Index + 1) % MountCount;
        if (TryGrant(Candidate) && ++Granted == DefenderTurretSearchesPerFrame)
        {
            NextMount = Index;
            return;
        }
    }
}
}
