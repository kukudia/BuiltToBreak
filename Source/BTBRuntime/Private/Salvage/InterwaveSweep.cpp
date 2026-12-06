// Ports SiegeCleanupSweep's timing: a band sweeps once across the area, each scan retires a bounded
// number of eligible enemy wreck groups, and the sweep ends only after the band passes and none remain.
#include "Salvage/InterwaveSweep.h"

namespace BTB::Salvage
{
namespace
{
double BandPosition(const FBox& Area, double Elapsed, double Duration)
{
    const double Fraction = Duration > 0.0 ? FMath::Frac(Elapsed / Duration) : 0.0;
    // The source sweeps its horizontal Z axis; UE keeps that ground plane on Y.
    return FMath::Lerp(Area.Min.Y, Area.Max.Y, Fraction);
}
}

void FInterwaveSweep::Begin(int32 CompletedWave, double TimeSeconds, const FBox& AreaCm)
{
    if (CompletedWave <= Wave || !AreaCm.IsValid)
    {
        return;
    }
    Wave = CompletedWave;
    Area = AreaCm;
    StartedAt = TimeSeconds;
    NextScanAt = TimeSeconds;
    FirstSeenAt.Reset();
    RetiredGroups = 0;
    RetiredModules = 0;
    PendingGroups = 0;
    Progress = 0.0f;
    BandYCm = Area.Min.Y;
    bActive = true;
    bComplete = false;
}

FInterwaveSweepFrame FInterwaveSweep::Tick(double TimeSeconds, TConstArrayView<FInterwaveCandidate> Candidates)
{
    FInterwaveSweepFrame Frame;
    if (!bActive || !Area.IsValid)
    {
        Frame.bComplete = bComplete;
        return Frame;
    }

    const double Duration = FMath::Max(0.5, Settings.SweepSeconds);
    const double Elapsed = FMath::Max(0.0, TimeSeconds - StartedAt);
    Progress = static_cast<float>(FMath::Clamp(Elapsed / Duration, 0.0, 1.0));
    BandYCm = BandPosition(Area, Elapsed, Duration);

    if (TimeSeconds >= NextScanAt)
    {
        NextScanAt = TimeSeconds + FMath::Max(0.05, Settings.ScanIntervalSeconds);
        // The source lets the band finish its pass before recycling anything ahead of it.
        const bool bBandArrived = Progress >= 1.0f;

        // Eligible groups are only enemy wrecks with modules left; friendly hulls and buildings never
        // enter the list, so they can never be retired by the sweep.
        TArray<const FInterwaveCandidate*> Eligible;
        for (const FInterwaveCandidate& Candidate : Candidates)
        {
            if (Candidate.Id.IsEmpty() || !Candidate.bEnemyWreck || Candidate.bProtected || Candidate.ModuleCount <= 0)
            {
                continue;
            }
            Eligible.Add(&Candidate);
            if (!FirstSeenAt.Contains(Candidate.Id))
            {
                FirstSeenAt.Add(Candidate.Id, TimeSeconds);
            }
        }
        Eligible.Sort([](const FInterwaveCandidate& A, const FInterwaveCandidate& B)
        {
            return A.LocationCm.Y < B.LocationCm.Y;
        });

        const int32 Budget = FMath::Max(1, Settings.GroupsPerScan);
        for (const FInterwaveCandidate* Candidate : Eligible)
        {
            if (Frame.RetiredGroups >= Budget)
            {
                break;
            }
            // A group still inside its display period keeps its physical appearance.
            if (Candidate->RemainingLifetimeSeconds > 0.0)
            {
                continue;
            }
            const double SeenAt = FirstSeenAt.FindRef(Candidate->Id);
            if (TimeSeconds - SeenAt < Settings.MinimumFragmentLifetimeSeconds)
            {
                continue;
            }
            if (!bBandArrived && Candidate->LocationCm.Y > BandYCm)
            {
                continue;
            }
            Frame.RetireIds.Add(Candidate->Id);
            Frame.RetireModuleCounts.Add(Candidate->ModuleCount);
            FirstSeenAt.Remove(Candidate->Id);
            ++Frame.RetiredGroups;
            Frame.RetiredModules += Candidate->ModuleCount;
            ++RetiredGroups;
            RetiredModules += Candidate->ModuleCount;
        }
        PendingGroups = Eligible.Num() - Frame.RetiredGroups;
    }

    if (Progress >= 1.0f && PendingGroups <= 0)
    {
        bActive = false;
        bComplete = true;
    }
    Frame.PendingGroups = PendingGroups;
    Frame.Progress = Progress;
    Frame.BandYCm = BandYCm;
    Frame.bActive = bActive;
    Frame.bComplete = bComplete;
    return Frame;
}

void FInterwaveSweep::Stop()
{
    bActive = false;
    FirstSeenAt.Reset();
}
}
