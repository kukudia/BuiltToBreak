// Defines power participants and the catalog metadata exported from the pinned Unity prefabs.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Power
{
// Unity's PowerGeneratingUnit, PowerTransmissionDevice and Power components map to these roles.
enum class EPowerRole : uint8
{
    None = 0,
    Generator,
    Relay,
    Load,
};

// Catalog metadata for one part type. Ranges are centimeters; the offset is relative to the part origin.
struct FPowerPartDefinition
{
    EPowerRole Role = EPowerRole::None;
    FVector OffsetCm = FVector::ZeroVector;
    float OutputPower = 0.0f;
    float PowerRangeCm = 0.0f;
    float ConnectionRangeCm = 0.0f;
    float MinWorkingPower = 0.0f;
    float StandardWorkingPower = 0.0f;
};

// Resolved participant for one placed part. Refresh the unit-local position and request flags before rebuilding.
struct FPowerNode
{
    int32 PartIndex = INDEX_NONE;
    EPowerRole Role = EPowerRole::None;
    // Unit-local centimeters. Coverage is measured in the hull frame so a hull rotation cannot change it.
    FVector LocalPositionCm = FVector::ZeroVector;
    float OutputPower = 0.0f;
    float PowerRangeCm = 0.0f;
    float ConnectionRangeCm = 0.0f;
    float MinWorkingPower = 0.0f;
    float StandardWorkingPower = 0.0f;
    bool bEnabled = false;
    // Set while the load wants to work. Idle loads consume no power.
    bool bWorkRequested = false;
    // Registers coverage for capability checks without drawing power.
    bool bTrackAvailability = false;
};

// Per-node result of the last rebuild. Relays report AvailableNetworkPower, loads report supply.
struct FPowerNodeState
{
    float CurrentPower = 0.0f;
    float PotentialPower = 0.0f;
    float SupplyEfficiency = 1.0f;
    float AvailableNetworkPower = 0.0f;
    bool bWorking = false;
};
}
