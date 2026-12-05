// Converts simulated force into one instanced plume batch on each visible vehicle.
#include "Sim/BTBVehicle.h"

#include "Math/RotationMatrix.h"
#include "Sim/BTBHullBody.h"

void ABTBVehicle::UpdateThrusterJets(float DeltaSeconds)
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
    if (TimeUntilJetSample > 0.0f)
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
        const FVector Axis = bHover ? -FVector::UpVector :
            Reading.Kind == EThrusterKind::Main ? -Pose.GetUnitAxis(EAxis::X) :
            -Hull->GetComponentTransform().InverseTransformVectorNoScale(PropulsionCommand.Direction).GetSafeNormal();
        if (Axis.IsNearlyZero())
        {
            continue;
        }
        const float Ratio = FMath::Sqrt(FMath::Clamp(Reading.CurrentNewtons / Reading.MaximumNewtons, 0.0f, 1.0f));
        const float Length = (bLarge ? 440.0f : 300.0f) * Ratio * ThrusterJetLengthScale;
        const float Diameter = (bLarge ? 66.0f : 44.0f) * (0.55f + 0.45f * Ratio);
        const FVector SocketAxis = bHover ? -FVector::UpVector : -Pose.GetUnitAxis(EAxis::X);
        const FVector Side = Pose.GetUnitAxis(EAxis::Y);
        for (int32 Nozzle = 0; Nozzle < Count; ++Nozzle)
        {
            // The UE hull uses block stand-ins, so place the sockets on the visible face of each block.
            const FVector Socket = Reading.LocalMountCm + SocketAxis * (bLarge ? 53.0 : 51.0) +
                Side * ((Nozzle - (Count - 1) * 0.5) * (bLarge ? 49.0 : 37.0));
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
