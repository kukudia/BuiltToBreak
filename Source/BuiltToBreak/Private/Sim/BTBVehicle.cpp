// Builds a vehicle from its design and routes commands through the world simulation subsystem.
#include "Sim/BTBVehicle.h"

#include "Design/DesignTopology.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Engine/World.h"
#include "Flight/ThrustModel.h"
#include "Misc/Paths.h"
#include "Power/PowerNetwork.h"
#include "Sim/BTBHullBody.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
// Unity Newtons to UE force units: 1 N = 100 kg·cm/s².
constexpr float ForceUnitsPerNewton = 100.0f;
// HoverFlightController.HeightP is a private constant applied per kilogram; it is not serialized.
constexpr float SourceHeightPPerKilogram = 0.5f;

FString ResolveProjectPath(const FString& Path)
{
    return FPaths::IsRelative(Path) ? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Path) : Path;
}
}

ABTBVehicle::ABTBVehicle()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    // The root exists from construction so spawn transforms apply to the hull before BeginPlay.
    Hull = CreateDefaultSubobject<UBTBHullBody>(TEXT("Hull"));
    SetRootComponent(Hull);
    VisualParts = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("VisualParts"));
    VisualParts->SetupAttachment(Hull);
    VisualParts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    VisualParts->SetCastShadow(true);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    VisualParts->SetStaticMesh(Cube.Object);
    CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
    CameraBoom->SetupAttachment(Hull);
    CameraBoom->TargetArmLength = 1800.0f;
    CameraBoom->SetRelativeLocation(FVector(0.0f, 0.0f, 450.0f));
    CameraBoom->SetRelativeRotation(FRotator(-12.0f, 0.0f, 0.0f));
    CameraBoom->bEnableCameraLag = true;
    CameraBoom->SetUsingAbsoluteRotation(true);
    CameraBoom->CameraLagSpeed = 4.0f;
    CameraBoom->bDoCollisionTest = false;
    FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
    FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
}

bool ABTBVehicle::BuildAssemblies(const FString& DesignPath, const FString& CatalogPath, FString& OutError)
{
    if (!BTB::Design::FDesignStore::LoadCatalog(CatalogPath, Catalog, OutError))
    {
        return false;
    }
    if (!BTB::Design::FDesignStore::Load(DesignPath, Catalog, Design, OutError))
    {
        return false;
    }
    return BTB::Assembly::FShipBody::Build(Design, Catalog, Body, OutError);
}

bool ABTBVehicle::InitializeVehicle(FString& OutError)
{
    if (bInitialized)
    {
        return true;
    }
    if (DesignFile.FilePath.IsEmpty() || PartCatalogFile.FilePath.IsEmpty())
    {
        OutError = TEXT("A vehicle needs both a design file and a part catalog");
        return false;
    }
    const FTransform SpawnPose = GetActorTransform();
    if (!BuildAssemblies(ResolveProjectPath(DesignFile.FilePath), ResolveProjectPath(PartCatalogFile.FilePath),
        OutError))
    {
        return false;
    }

    if (!Hull)
    {
        OutError = TEXT("The vehicle has no hull component");
        return false;
    }
    if (!Hull->IsRegistered())
    {
        Hull->RegisterComponent();
    }
    if (!Hull->Initialize(Body, OutError))
    {
        return false;
    }
    VisualParts->ClearInstances();
    for (const BTB::Assembly::FPartPhysics& Part : Body.Parts)
    {
        const FVector Scale = Part.Box.SizeCm / 100.0;
        const FTransform PartTransform(Part.Box.Rotation, Part.Box.CenterCm, Scale);
        VisualParts->AddInstance(PartTransform, false);
    }
    SetActorTransform(SpawnPose);
    Hull->SetLinearDamping(GroupLinearDamping);
    Hull->SetAngularDamping(GroupAngularDamping);
    Hull->SetSimulatePhysics(true);
    if (!Hull->IsSimulatingPhysics())
    {
        OutError = TEXT("Chaos did not create a simulated body for the hull");
        return false;
    }
    Hull->SetMassOverrideInKg(NAME_None, Body.MassKg, true);
    TargetHeightCm = Hull->GetComponentLocation().Z;
    Damage.Initialize(Body);
    if (!RegisterSimulationUnit(OutError))
    {
        Hull->DestroyComponent();
        Hull = nullptr;
        return false;
    }
    LastSimulationStep = 0;
    bInitialized = true;
    return true;
}

bool ABTBVehicle::RegisterSimulationUnit(FString& OutError)
{
    UBTBSimulationSubsystem* Sim = GetWorld() ? GetWorld()->GetSubsystem<UBTBSimulationSubsystem>() : nullptr;
    if (!Sim)
    {
        OutError = TEXT("The world has no simulation subsystem");
        return false;
    }
    if (Body.HoverControllerPartIndex == INDEX_NONE)
    {
        OutError = TEXT("The design has no hover controller");
        return false;
    }
    if (!BTB::Power::FPowerNetwork::BuildNodes(Design, Catalog, PowerNodes, OutError))
    {
        return false;
    }

    int32 ControllerNode = INDEX_NONE;
    for (int32 Index = 0; Index < PowerNodes.Num(); ++Index)
    {
        if (PowerNodes[Index].PartIndex == Body.HoverControllerPartIndex)
        {
            ControllerNode = Index;
            break;
        }
    }
    if (ControllerNode == INDEX_NONE)
    {
        OutError = TEXT("The hover controller part has no power node");
        return false;
    }

    const BTB::Design::FDesignPartDefinition* Controller = Catalog.FindByPredicate(
        [this](const BTB::Design::FDesignPartDefinition& Entry)
        {
            return Entry.Id.Equals(Design.Parts[Body.HoverControllerPartIndex].TypeId, ESearchCase::CaseSensitive);
        });
    if (!Controller || !Controller->Hover.IsSet())
    {
        OutError = TEXT("The hover controller part has no hover settings");
        return false;
    }
    const BTB::Design::FDesignHoverDefinition& Hover = Controller->Hover.GetValue();
    BTB::Sim::FHoverSettings Settings;
    // The source scales the height gain by the current mass, so the fixed body mass is used here.
    Settings.HeightP = SourceHeightPPerKilogram * Body.MassKg;
    Settings.HeightI = Hover.HeightI;
    Settings.HeightD = Hover.HeightD;
    Settings.HeightToleranceCm = Hover.ToleranceCm;
    Settings.GravityCompensation = Hover.GravityCompensation;
    Settings.MaximumTiltCos = FMath::Cos(FMath::DegreesToRadians(Hover.MaxTiltDeg));
    Settings.TiltP = Hover.TiltP * ForceUnitsPerNewton;
    Settings.TiltD = Hover.TiltD * ForceUnitsPerNewton;
    Settings.RotationSmoothing = Hover.RotationSmoothing;
    Settings.HeadingResponse = Hover.HeadingResponse;

    HoverThrusters.Reset();
    HoverThrusterPartIndices.Reset();
    PropulsionMounts.Reset();
    for (int32 PartIndex = 0; PartIndex < Design.Parts.Num(); ++PartIndex)
    {
        const BTB::Design::FDesignPartDefinition* Definition = Catalog.FindByPredicate(
            [this, PartIndex](const BTB::Design::FDesignPartDefinition& Entry)
            {
                return Entry.Id.Equals(Design.Parts[PartIndex].TypeId, ESearchCase::CaseSensitive);
            });
        if (!Definition || !Definition->Thrust.IsSet())
        {
            continue;
        }
        const BTB::Design::FDesignThrustDefinition& Thrust = Definition->Thrust.GetValue();
        int32 NodeIndex = INDEX_NONE;
        for (int32 Index = 0; Index < PowerNodes.Num(); ++Index)
        {
            if (PowerNodes[Index].PartIndex == PartIndex)
            {
                NodeIndex = Index;
                break;
            }
        }
        if (NodeIndex == INDEX_NONE)
        {
            OutError = FString::Printf(TEXT("Thruster %s has no power node"), *Design.Parts[PartIndex].Id);
            return false;
        }
        const FVector MountCm = Design.Parts[PartIndex].LocalTransform.GetLocation();
        if (Thrust.Kind == BTB::Flight::EThrusterKind::Hover)
        {
            HoverThrusters.Add({NodeIndex, MountCm, Thrust.MaxThrustN * ForceUnitsPerNewton,
                Thrust.MaxThrustChangeRateNPerSec * ForceUnitsPerNewton});
            HoverThrusterPartIndices.Add(PartIndex);
        }
        else if (Thrust.Kind == BTB::Flight::EThrusterKind::Universal)
        {
            FPropulsionMount& Mount = PropulsionMounts.AddDefaulted_GetRef();
            Mount.PowerNodeIndex = NodeIndex;
            Mount.LocalPositionCm = MountCm;
            Mount.MaxForceKgCmPerSec2 = Thrust.MaxThrustN * ForceUnitsPerNewton;
        }
    }
    if (HoverThrusters.IsEmpty())
    {
        OutError = TEXT("The design has no hover thrusters");
        return false;
    }

    Unit = Sim->RegisterUnit(PowerNodes, ControllerNode, HoverThrusters, Settings, Hull);
    if (Unit.Slot == INDEX_NONE)
    {
        OutError = TEXT("The simulation subsystem rejected the vehicle registration");
        return false;
    }
    return true;
}

void ABTBVehicle::BeginPlay()
{
    Super::BeginPlay();
    if (DesignFile.FilePath.IsEmpty() || PartCatalogFile.FilePath.IsEmpty())
    {
        // A placed vehicle without configured paths waits for InitializeVehicle instead of logging on spawn.
        return;
    }
    FString Error;
    if (!InitializeVehicle(Error))
    {
        UE_LOG(LogTemp, Error, TEXT("BTBVehicle failed to initialize: %s"), *Error);
    }
}

void ABTBVehicle::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (Unit.Slot != INDEX_NONE)
    {
        if (UBTBSimulationSubsystem* Sim = GetWorld() ? GetWorld()->GetSubsystem<UBTBSimulationSubsystem>() : nullptr)
        {
            Sim->ReleaseUnit(Unit);
        }
        Unit = {};
    }
    bInitialized = false;
    Super::EndPlay(EndPlayReason);
}

void ABTBVehicle::SetLiftHeld(bool bUp, bool bDown)
{
    bLiftUp = bUp && !bDown;
    bLiftDown = bDown && !bUp;
}

bool ABTBVehicle::IsHoverPowered() const
{
    const UBTBSimulationSubsystem* Sim = GetWorld() ? GetWorld()->GetSubsystem<UBTBSimulationSubsystem>() : nullptr;
    const BTB::Sim::FUnitOutput* Output = Sim ? Sim->FindOutput(Unit) : nullptr;
    return Output && Output->bHoverPowered;
}

bool ABTBVehicle::SetPowerNodeEnabled(int32 NodeIndex, bool bEnabled)
{
    UBTBSimulationSubsystem* Sim = GetWorld() ? GetWorld()->GetSubsystem<UBTBSimulationSubsystem>() : nullptr;
    if (!Sim || !PowerNodes.IsValidIndex(NodeIndex))
    {
        return false;
    }
    if (!Sim->SetPowerNodeEnabled(Unit, NodeIndex, bEnabled))
    {
        return false;
    }
    PowerNodes[NodeIndex].bEnabled = bEnabled;
    return true;
}

bool ABTBVehicle::ApplyWeaponHit(const FVector& WorldHit, float DamageAmount, double TimeSeconds)
{
    if (!bInitialized || Body.Parts.IsEmpty())
    {
        return false;
    }

    int32 ClosestPart = INDEX_NONE;
    double ClosestDistanceSquared = TNumericLimits<double>::Max();
    const FTransform HullTransform = Hull->GetComponentTransform();
    for (const BTB::Assembly::FPartPhysics& Part : Body.Parts)
    {
        // The trial retains the compound hull until defeat. Subsequent hits penetrate dead parts.
        if (Damage.IsDestroyed(Part.PartIndex))
        {
            continue;
        }
        const FVector PartCenter = HullTransform.TransformPosition(Part.Box.CenterCm);
        const double DistanceSquared = FVector::DistSquared(WorldHit, PartCenter);
        if (DistanceSquared < ClosestDistanceSquared)
        {
            ClosestDistanceSquared = DistanceSquared;
            ClosestPart = Part.PartIndex;
        }
    }

    return Damage.ApplyDamage(ClosestPart, DamageAmount, TimeSeconds);
}

bool ABTBVehicle::IsCockpitDestroyed() const
{
    return Damage.IsDestroyed(Body.CockpitPartIndex);
}

FVector ABTBVehicle::GetCockpitLocation() const
{
    return Body.Parts.IsValidIndex(Body.CockpitPartIndex)
        ? GetActorTransform().TransformPosition(Body.Parts[Body.CockpitPartIndex].Box.CenterCm)
        : GetActorLocation();
}

void ABTBVehicle::SetCameraYaw(float Degrees)
{
    CameraBoom->SetWorldRotation(FRotator(-8.0f, Degrees, 0.0f));
}

void ABTBVehicle::SubmitSimulationInput()
{
    UBTBSimulationSubsystem* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    if (!Sim)
    {
        return;
    }
    const FVector Location = Hull->GetComponentLocation();
    BTB::Sim::FUnitInput Input;
    Input.bHoverRequested = bHoverRequested;
    Input.HeightErrorCm = TargetHeightCm - static_cast<float>(Location.Z);
    Input.MassKg = Body.MassKg;
    Input.GravityMagnitudeCmPerSecSquared = FMath::Abs(GetWorld()->GetGravityZ());
    Input.LocalCenterOfMassCm = Body.CenterOfMassCm;
    Input.WorldRotation = Hull->GetComponentQuat();
    Input.WorldAngularVelocityRadPerSec = Hull->GetPhysicsAngularVelocityInRadians();
    Input.Activation.SpeedCmPerSec = Hull->GetPhysicsLinearVelocity().Size();
    Input.Activation.bHasPendingOrders = bHoverRequested || ReferenceVelocityCmPerSec.SizeSquared() > 1.0f;
    Sim->SubmitInput(Unit, Input);
}

void ABTBVehicle::StepPropulsion()
{
    UBTBSimulationSubsystem* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    const auto States = Sim ? Sim->GetPowerStates(Unit) : TConstArrayView<BTB::Power::FPowerNodeState>();
    // Capacity is evaluated for the heading the controller asks about, so build the sources from the live nodes.
    TArray<BTB::Flight::FThrustSource> Sources;
    Sources.Reserve(PropulsionMounts.Num());
    for (const FPropulsionMount& Mount : PropulsionMounts)
    {
        BTB::Flight::FThrustSource& Source = Sources.AddDefaulted_GetRef();
        Source.Kind = BTB::Flight::EThrusterKind::Universal;
        Source.ThrustAxis = Hull->GetForwardVector();
        Source.NozzleAxis = Hull->GetForwardVector();
        Source.MaxThrust = Mount.MaxForceKgCmPerSec2;
        Source.PowerSupplyEfficiency = States.IsValidIndex(Mount.PowerNodeIndex)
            ? States[Mount.PowerNodeIndex].SupplyEfficiency
            : 0.0f;
        Source.bAlignsToDirection = true;
    }
    PropulsionCommand = Propulsion.Evaluate(Hull->GetPhysicsLinearVelocity(), ReferenceVelocityCmPerSec,
        Hull->GetForwardVector(), bBrakeRequested, BrakingAccelerationCmPerSecSquared, ThrottleResponsePerSecond,
        1.0f / 60.0f, Hull->GetLinearDamping(),
        [&Sources, this](const FVector& Direction)
        {
            return BTB::Flight::FThrustModel::AvailableAcceleration(Sources, Direction, Body.MassKg);
        });

    if (PropulsionCommand.Throttle <= 0.0f || PropulsionCommand.Direction.IsNearlyZero())
    {
        return;
    }
    for (const FPropulsionMount& Mount : PropulsionMounts)
    {
        ApplyThrusterForce(PropulsionCommand.Direction * (PropulsionCommand.Throttle * Mount.MaxForceKgCmPerSec2),
            Mount.LocalPositionCm);
    }
}

void ABTBVehicle::ApplyThrusterForce(const FVector& WorldForce, const FVector& LocalPositionCm)
{
    if (!Hull || WorldForce.IsNearlyZero())
    {
        return;
    }
    const FVector WorldLocation = Hull->GetComponentTransform().TransformPositionNoScale(LocalPositionCm);
    Hull->AddForceAtLocation(WorldForce, WorldLocation);
    ++ThrusterApplications;
}

void ABTBVehicle::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    ++TickCount;
    if (!bInitialized || !Hull)
    {
        return;
    }
    SubmitSimulationInput();
    UBTBSimulationSubsystem* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    if (!Sim)
    {
        return;
    }
    // One propulsion evaluation per fixed step keeps acceleration independent of frame rate.
    const uint64 Steps = Sim->GetStepCount();
    if (Steps != LastSimulationStep)
    {
        LastSimulationStep = Steps;
        // Q/E run on the fixed step in the source, so a frame with two steps adjusts twice.
        const bool bLiftHeld = bLiftUp || bLiftDown;
        if (bLiftHeld)
        {
            AdjustTargetHeightCm(bLiftUp ? 20.0f : -20.0f);
        }
        else if (bLiftWasHeld)
        {
            TargetHeightCm = Hull->GetComponentLocation().Z;
        }
        bLiftWasHeld = bLiftHeld;
        StepPropulsion();
    }
}
