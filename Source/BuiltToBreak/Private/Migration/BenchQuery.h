
#pragma once

#include "CoreMinimal.h"

class FJsonObject;

namespace BTB::Migration
{
/** Replays deterministic synthetic AABBs and checks sweep results against exhaustive enumeration. */
bool RunQueryProbe(FJsonObject& Report);
bool RunFleetQueryProbe(FJsonObject& Report, const FBox& Hull, int32 Ships, bool bSweep);
}
