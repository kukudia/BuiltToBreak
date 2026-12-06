#include "Navigation/FleetAvoidanceSubsystem.h"

#include "HAL/IConsoleManager.h"
#include "Sim/BTBSimulationSubsystem.h"

namespace
{
TAutoConsoleVariable<int32> CVarFleetRvo(TEXT("BTB.FleetRVO"), 1,
    TEXT("1 = reciprocal horizontal passing for autonomous hulls, 0 = off."), ECVF_Default);
}

void UBTBFleetAvoidanceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Solver.Reset();
    Solver.SetEnabled(!BTB::Nav::IsFleetAvoidanceDisabledByCommandLine() &&
        CVarFleetRvo.GetValueOnGameThread() != 0);
}

bool UBTBFleetAvoidanceSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

FVector2D UBTBFleetAvoidanceSubsystem::Evaluate(const BTB::Nav::FFleetAvoidanceSample& Sample,
    double NowSeconds)
{
    Solver.SetEnabled(!BTB::Nav::IsFleetAvoidanceDisabledByCommandLine() &&
        CVarFleetRvo.GetValueOnGameThread() != 0);
    return Solver.Evaluate(NowSeconds, UBTBSimulationSubsystem::FixedStepSeconds, Sample);
}
