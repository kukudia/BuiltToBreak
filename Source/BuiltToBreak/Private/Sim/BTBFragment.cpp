// Creates a detached rigid body and transfers motion from the original hull's center of mass.
#include "Sim/BTBFragment.h"
#include "VFX/BTBDebrisSmoke.h"
#include "VFX/BTBDebrisDissolve.h"

#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Sim/BTBHullBody.h"
#include "Sim/Physics/BTBPhysicsDebugSubsystem.h"
#include "Sim/Presentation/VehicleVisuals.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

ABTBFragment::ABTBFragment()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 0.5f;
    Hull = CreateDefaultSubobject<UBTBHullBody>(TEXT("Hull"));
    SetRootComponent(Hull);
    VisualParts = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("VisualParts"));
    VisualParts->SetupAttachment(Hull);
    BTB::Presentation::ConfigureVehicleInstances(*VisualParts);
}

bool ABTBFragment::AccumulateFarTime(float DistanceCm, float DeltaSeconds, float MaxDistanceCm,
    float GraceSeconds, float& InOutFarSeconds)
{
    if (DistanceCm <= MaxDistanceCm)
    {
        InOutFarSeconds = 0.0f;
        return false;
    }
    InOutFarSeconds += FMath::Max(0.0f, DeltaSeconds);
    return InOutFarSeconds >= GraceSeconds;
}

void ABTBFragment::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
    if (!Pawn)
    {
        FarSeconds = 0.0f;
        return;
    }
    const float Distance = FVector::Dist(GetActorLocation(), Pawn->GetActorLocation());
    const float Step = PrimaryActorTick.TickInterval > 0.0f ? PrimaryActorTick.TickInterval : DeltaSeconds;
    if (AccumulateFarTime(Distance, Step, CullDistanceCm, CullGraceSeconds, FarSeconds))
    {
        UBTBDebrisDissolve::Retire(*this);
    }
}

void ABTBFragment::LifeSpanExpired()
{
    OnFragmentExpired.Broadcast(*this);
    UBTBDebrisDissolve::Retire(*this);
}

bool ABTBFragment::InitializeFragment(const BTB::Assembly::FShipBody& InBody, const FTransform& SourcePose,
    const FVector& LinearVelocityCmPerSec, const FVector& AngularVelocityRadPerSec,
    const FVector& SourceCenterOfMass, const UInstancedStaticMeshComponent& SourceVisual,
    TConstArrayView<int32> SourcePartIndices, TConstArrayView<FLinearColor> SourceColors,
        TConstArrayView<BTB::Design::FDesignPart> SourceParts,
        TConstArrayView<TObjectPtr<UStaticMesh>> SourceMeshes, FString& OutError)
{
    if (InBody.Parts.IsEmpty() || InBody.MassKg <= 0.0f)
    {
        OutError = TEXT("A fragment needs a non-empty, positive-mass body");
        return false;
    }
    if (SourcePartIndices.Num() != InBody.Parts.Num())
    {
        OutError = TEXT("Fragment visual identity must match its source parts");
        return false;
    }
    for (const int32 SourcePartIndex : SourcePartIndices)
    {
        if (!SourceColors.IsValidIndex(SourcePartIndex) || !SourceParts.IsValidIndex(SourcePartIndex) ||
            !SourceMeshes.IsValidIndex(SourcePartIndex))
        {
            OutError = TEXT("Fragment visual identity references a missing source part");
            return false;
        }
    }
    Body = InBody;
    OriginalPartIndices.Append(SourcePartIndices.GetData(), SourcePartIndices.Num());
    SetActorTransform(SourcePose);

    TArray<int32> PartIndices;
    PartIndices.Reserve(Body.Parts.Num());
    for (const BTB::Assembly::FPartPhysics& Part : Body.Parts)
    {
        PartIndices.Add(Part.PartIndex);
    }
    if (!Hull->InitializeSubset(Body, PartIndices, OutError))
    {
        return false;
    }
    UBTBPhysicsDebugSubsystem::ConfigureHull(*Hull, LinearDamping, AngularDamping);
    Hull->SetSimulatePhysics(true);
    Hull->SetPhysicsLinearVelocity(BTB::Assembly::VelocityAtPoint(
        LinearVelocityCmPerSec, AngularVelocityRadPerSec, Hull->GetCenterOfMass(), SourceCenterOfMass));
    Hull->SetPhysicsAngularVelocityInRadians(AngularVelocityRadPerSec, false);

    {
        TRACE_CPUPROFILER_EVENT_SCOPE(BTB_FractureFragmentVisuals);
        VisualParts->SetMaterial(0, SourceVisual.GetMaterial(0));
        BTB::Presentation::FVehicleVisualBatch VisualBatch(Body.Parts.Num());
        for (int32 Index = 0; Index < Body.Parts.Num(); ++Index)
        {
            const int32 SourceIndex = SourcePartIndices[Index];
            VisualBatch.Add(Body.Parts[Index], SourceColors[SourceIndex], SourceParts[SourceIndex],
                SourceMeshes[SourceIndex]);
        }
        TMap<UStaticMesh*, UInstancedStaticMeshComponent*> ArtBatches;
        VisualBatch.Submit(*VisualParts, ArtBatches);
    }
    GetWorld()->GetSubsystem<UBTBDebrisSmoke>()->Attach(*Hull);
    return true;
}
