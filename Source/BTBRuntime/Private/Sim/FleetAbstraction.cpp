// M9 statistical fleet integration and hysteresis.
#include "Sim/FleetAbstraction.h"

namespace BTB::Sim
{
float IntegrateHealth(float Health, float DamagePerSecond, float DeltaSeconds)
{
    if (Health <= 0.0f || DamagePerSecond <= 0.0f || DeltaSeconds <= 0.0f)
    {
        return FMath::Max(0.0f, Health);
    }
    return FMath::Max(0.0f, Health - DamagePerSecond * DeltaSeconds);
}

void FFleetAbstraction::Configure(const FFleetAbstractionSettings& InSettings)
{
    Settings = InSettings;
    Settings.EnterDistanceCm = FMath::Max(Settings.ExitDistanceCm, Settings.EnterDistanceCm);
    Settings.StepSeconds = FMath::Max(0.05f, Settings.StepSeconds);
}

bool FFleetAbstraction::ShouldAbstract(float DistanceCm, bool bOffscreen, bool bInteractive) const
{
    return !bInteractive && bOffscreen && DistanceCm > Settings.EnterDistanceCm;
}

bool FFleetAbstraction::ShouldResume(float DistanceCm, bool bOffscreen, bool bInteractive) const
{
    return bInteractive || !bOffscreen || DistanceCm < Settings.ExitDistanceCm;
}

void FFleetAbstraction::SetShips(TArray<FAbstractShipState> InShips)
{
    Ships = MoveTemp(InShips);
    StepCount = 0;
}

void FFleetAbstraction::Advance(float DeltaSeconds, float DamagePerSecond)
{
    if (DeltaSeconds <= 0.0f)
    {
        return;
    }
    for (FAbstractShipState& Ship : Ships)
    {
        if (Ship.Health <= 0.0f)
        {
            continue;
        }
        Ship.PositionCm += Ship.VelocityCmPerSec * DeltaSeconds;
        Ship.Health = IntegrateHealth(Ship.Health, DamagePerSecond, DeltaSeconds);
        if (Ship.Health <= 0.0f)
        {
            Ship.AliveParts = 0;
        }
    }
    ++StepCount;
}

void FFleetAbstraction::AdvanceTimeSkip(float Seconds, float DamagePerSecond)
{
    if (Seconds <= 0.0f)
    {
        return;
    }
    const float Step = Settings.StepSeconds;
    float Remaining = Seconds;
    while (Remaining > KINDA_SMALL_NUMBER)
    {
        const float Delta = FMath::Min(Step, Remaining);
        Advance(Delta, DamagePerSecond);
        Remaining -= Delta;
    }
}

float FFleetAbstraction::GetHealthFraction() const
{
    double Health = 0.0;
    double MaxHealth = 0.0;
    for (const FAbstractShipState& Ship : Ships)
    {
        Health += FMath::Max(0.0f, Ship.Health);
        MaxHealth += FMath::Max(0.0f, Ship.MaxHealth);
    }
    return MaxHealth > 0.0 ? static_cast<float>(Health / MaxHealth) : 0.0f;
}

int32 FFleetAbstraction::GetAliveParts() const
{
    int32 Alive = 0;
    for (const FAbstractShipState& Ship : Ships)
    {
        Alive += Ship.AliveParts;
    }
    return Alive;
}
}
