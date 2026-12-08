// Converts simulated force into one instanced plume batch on each visible vehicle.
#include "Sim/BTBVehicle.h"

#include "Algo/BinarySearch.h"
#include "Build/PartArt.h"
#include "Engine/StaticMesh.h"
#include "Math/RotationMatrix.h"
#include "Sim/BTBHullBody.h"

void ABTBVehicle::UpdateThrusterJets(float DeltaSeconds, bool bHasUniversal)
{
    if (!ThrusterJets->GetStaticMesh() || !FApp::CanEverRender())
    {
        return;
    }
    const bool bRunning = Hull->IsSimulatingPhysics() && !IsCockpitDestroyed() && ThrusterJetLengthScale > 0.0f;
    if (!bRunning)
    {
        if (ThrusterJets->GetInstanceCount() > 0)
        {
            ThrusterJets->ClearInstances();
        }
        TimeUntilJetSample = 0;
        return;
    }
    TimeUntilJetSample -= DeltaSeconds;
    if (!bHasUniversal && TimeUntilJetSample > 0.0f)
    {
        return;
    }
    TimeUntilJetSample = 0.05f;
    TArray<FBTBThrusterReading> Readings;
    GatherThrusterReadings(Readings);
    TArray<FTransform> Plumes;
    for (const auto& Reading : Readings)
    {
        if (Reading.CurrentNewtons <= 0.0f || Reading.MaximumNewtons <= 0.0f || Reading.PowerFraction <= 0.0f ||
            !IsPartAlive(Reading.PartIndex))
        {
            continue;
        }
        using BTB::Flight::EThrusterKind;
        const auto& Pose = Design.Parts[Reading.PartIndex].LocalTransform;
        const bool bHover = Reading.Kind == EThrusterKind::Hover;
        const bool bLarge = Reading.Name.EndsWith(TEXT("Big"));
        const int32 Count = bHover ? 1 : (Reading.Kind == EThrusterKind::Main && bLarge ? 4 : 2);
        const bool bUniversal = Reading.Kind == EThrusterKind::Universal;
        FQuat NozzleRotation = FQuat::Identity;
        if (bUniversal)
        {
            // Registration orders mounts by part index. Use the pose updated earlier this frame.
            const int32 Index = Algo::LowerBoundBy(PropulsionMounts, Reading.PartIndex, &FPropulsionMount::PartIndex);
            if (!PropulsionMounts.IsValidIndex(Index) || PropulsionMounts[Index].PartIndex != Reading.PartIndex)
            {
                continue;
            }
            NozzleRotation = PropulsionMounts[Index].LocalVisualRotation;
        }
        const FVector Axis = bUniversal ? -NozzleRotation.GetForwardVector() : -Reading.LocalForceAxis;
        if (Axis.IsNearlyZero())
        {
            continue;
        }
        const float Ratio = FMath::Sqrt(FMath::Clamp(Reading.CurrentNewtons / Reading.MaximumNewtons, 0.0f, 1.0f));
        const float Length = (bLarge ? 440.0f : 300.0f) * Ratio * ThrusterJetLengthScale;
        const float Diameter = (bLarge ? 66.0f : 44.0f) * (0.55f + 0.45f * Ratio);
        const FVector SocketAxis = bHover ? -FVector::UpVector : -Pose.GetUnitAxis(EAxis::X);
        const FVector Side = Pose.GetUnitAxis(EAxis::Y);
        TArray<FVector, TInlineAllocator<4>> Sockets;
        const auto* Mesh = PartMeshes[Reading.PartIndex].Get();
        if (bHover && Mesh && BTB::PartArt::IsHoverMesh(*Mesh))
        {
            Sockets.Add(BTB::PartArt::FitMesh(*Mesh, Pose).TransformPosition(BTB::PartArt::HoverNozzleCenter(*Mesh)));
        }
        else if (!bUniversal || !GetUniversalThrusterSockets(Reading.PartIndex, Sockets))
        {
            const FVector Exhaust = bUniversal ? Axis : SocketAxis;
            const FVector NozzleSide = bUniversal ? NozzleRotation.GetRightVector() : Side;
            for (int32 Nozzle = 0; Nozzle < Count; ++Nozzle)
            {
                Sockets.Add(Reading.LocalMountCm + Exhaust * (bLarge ? 53.0 : 51.0) +
                    NozzleSide * ((Nozzle - (Count - 1) * 0.5) * (bLarge ? 49.0 : 37.0)));
            }
        }
        for (const FVector& Socket : Sockets)
        {
            Plumes.Emplace(FRotationMatrix::MakeFromX(Axis).ToQuat(), Socket,
                FVector(Length / 100.0, Diameter / 100.0, Diameter / 100.0));
        }
    }
    if (ThrusterJets->GetInstanceCount() == Plumes.Num())
    {
        if (!Plumes.IsEmpty())
        {
            ThrusterJets->BatchUpdateInstancesTransforms(0, Plumes, false, true);
        }
    }
    else
    {
        ThrusterJets->ClearInstances();
        ThrusterJets->AddInstances(Plumes, false, false, false);
    }
}
