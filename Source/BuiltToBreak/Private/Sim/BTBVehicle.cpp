// Builds a vehicle from its design and routes commands through the world simulation subsystem.
#include "Sim/BTBVehicle.h"
#include "Algo/Count.h"

#include "Design/Parts/PartCatalog.h"

#include "Build/PartArt.h"

#include "Bots/BTBRepairBot.h"

#include "Design/DesignTopology.h"
#include "Camera/CameraComponent.h"
#include "BTBAudioSubsystem.h"
#include "Combat/ExplosionSeparation.h"
#include "Combat/ProjectileLead.h"
#include "Engine/GameInstance.h"
#include "VFX/BTBWorldVfx.h"
#include "VFX/BTBDebrisDissolve.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Sim/Physics/BTBPhysicsDebugSubsystem.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Gameplay/BTBEnvironmentBlast.h"
#include "Flight/ThrustModel.h"
#include "Flight/WingAerodynamics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Power/PowerNetwork.h"
#include "Sim/BTBFragment.h"
#include "Sim/BTBHullBody.h"
#include "Sim/Presentation/VehicleVisuals.h"
#include "UObject/ConstructorHelpers.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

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
    BTB::Presentation::ConfigureVehicleInstances(*VisualParts);
    VisualParts->SetMaterial(0, BTB::Presentation::HullFinish());
    ThrusterJets = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ThrusterJets"));
    ThrusterJets->SetupAttachment(Hull);
    ThrusterJets->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ThrusterJets->SetGenerateOverlapEvents(false);
    ThrusterJets->SetCanEverAffectNavigation(false);
    ThrusterJets->SetCastShadow(false);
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

bool ABTBVehicle::InitializeVehicle(FString& OutError)
{
    if (bInitialized)
    {
        return true;
    }
    if (DesignFile.FilePath.IsEmpty())
    {
        OutError = TEXT("A vehicle needs a design file");
        return false;
    }
    if (!BTB::Design::LoadPartCatalog(Catalog, OutError) ||
        !BTB::Design::FDesignStore::Load(ResolveProjectPath(DesignFile.FilePath), Catalog, Design, OutError))
    {
        return false;
    }
    return InitializeResolvedDesign(OutError, false);
}

bool ABTBVehicle::InitializeFromDesign(const BTB::Design::FDesignDocument& InDesign,
    const BTB::Design::FDesignCatalog& InCatalog, FString& OutError)
{
    if (bInitialized)
    {
        return true;
    }
    Design = InDesign;
    Catalog = InCatalog;
    return InitializeResolvedDesign(OutError, true);
}

bool ABTBVehicle::InitializeResolvedDesign(FString& OutError, bool bAllowNoHover)
{
    const FTransform SpawnPose = GetActorTransform();
    if (!BTB::Design::ValidateNonBaseParts(Design, Catalog, OutError) ||
        !BTB::Assembly::FShipBody::Build(Design, Catalog, Body, OutError) ||
        !BTB::Design::FBlockGraph::Build(Design, Catalog, Graph, OutError))
    {
        return false;
    }
    bPartAlive.Init(true, Body.Parts.Num());
    LastSplitBoxes.Reset();
    LastBurstRadius = LastFractureMs = 0;
    Connectivity.Initialize(Body.Parts.Num(), [&](int32 I) { return Design.Parts[I].LocalTransform.GetLocation(); });
    const TArray<TArray<int32>> InitialComponents = Graph.FindComponents();
    const auto* CockpitGroup = InitialComponents.FindByPredicate([this](const TArray<int32>& Group)
    {
        return Group.Contains(Body.CockpitPartIndex);
    });
    if (!CockpitGroup)
    {
        OutError = TEXT("No cockpit in the vehicle connector graph.");
        return false;
    }
    // Older Designs may contain separate groups. Keep the full fracture scan enabled for them.
    bOwnedPartsConnected = InitialComponents.Num() == 1;
    if (!bOwnedPartsConnected)
    {
        UE_LOG(LogTemp, Warning, TEXT("Vehicle %s (%s): %d parts disconnected from cockpit across %d separate groups."),
            *GetName(), *DesignFile.FilePath, Body.Parts.Num() - CockpitGroup->Num(), InitialComponents.Num() - 1);
    }
    TurretMountsLocal.Reset();
    TurretPartIndices.Reset();
    for (int32 PartIndex = 0; PartIndex < Design.Parts.Num(); ++PartIndex)
    {
        if (Design.Parts[PartIndex].bTurret)
        {
            TurretMountsLocal.Add(Design.Parts[PartIndex].LocalTransform.GetLocation());
            TurretPartIndices.Add(PartIndex);
        }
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
    TMap<FString, const BTB::Design::FDesignPartDefinition*> CatalogById;
    CatalogById.Reserve(Catalog.Num());
    for (const BTB::Design::FDesignPartDefinition& Definition : Catalog)
    {
        CatalogById.Add(Definition.Id, &Definition);
    }
    PartColors.SetNumUninitialized(Design.Parts.Num());
    PartMeshes.SetNum(Design.Parts.Num());
    TurretRigs.SetNum(TurretPartIndices.Num());
    NextTurretVolley.Init(0.0, TurretPartIndices.Num());
    ShellTurretMounts.Init(false, TurretPartIndices.Num());
    ArticulatedTurretParts.Init(false, Design.Parts.Num());
    for (int32 Index = 0; Index < TurretRigs.Num(); ++Index)
    {
        const int32 PartIndex = TurretPartIndices[Index];
        const auto& Part = Design.Parts[PartIndex];
        TurretRigs[Index].Initialize(*VisualParts, Part.LocalTransform, Part.ResourcePath,
            BTB::PartArt::LoadArticulatedMesh(*CatalogById.FindChecked(Part.TypeId)));
        const FString Type = FPaths::GetBaseFilename(Part.ResourcePath);
        ShellTurretMounts[Index] = Type == TEXT("ProjectileTurretSingle") || Type == TEXT("ProjectileTurretDouble");
        ArticulatedTurretParts[PartIndex] = true;
    }
    TMap<FString, UStaticMesh*> MeshesByType;
    BTB::Presentation::FVehicleVisualBatch VisualBatch(Body.Parts.Num());
    for (const BTB::Assembly::FPartPhysics& Part : Body.Parts)
    {
        const BTB::Design::FDesignPart& DesignPart = Design.Parts[Part.PartIndex];
        const FLinearColor Tint = BTB::Presentation::PartTint(DesignPart,
            CatalogById.FindRef(DesignPart.TypeId), bIsPlayerVehicle);
        PartColors[Part.PartIndex] = Tint;
        UStaticMesh** Cached = MeshesByType.Find(DesignPart.TypeId);
        UStaticMesh* Art = Cached ? *Cached : MeshesByType.Add(DesignPart.TypeId,
            BTB::PartArt::LoadMesh(*CatalogById.FindChecked(DesignPart.TypeId)));
        PartMeshes[Part.PartIndex] = Art;
        const auto* PartDefinition = CatalogById.FindRef(DesignPart.TypeId);
        if (PartDefinition && PartDefinition->Wing.IsSet())
        {
            UpdateWingSurfaceVisual(Part.PartIndex, 0.0f);
        }
        else if (!ArticulatedTurretParts[Part.PartIndex] && !EnsureUniversalThrusterVisual(Part.PartIndex))
        {
            VisualBatch.Add(Part, Tint, DesignPart, Art);
        }
    }
    VisualBatch.Submit(*VisualParts, ArtBatches);
    if (FApp::CanEverRender())
    {
        ThrusterJets->SetStaticMesh(ThrusterJetMesh.LoadSynchronous());
    }
    SetActorTransform(SpawnPose);
    UBTBPhysicsDebugSubsystem::ConfigureHull(*Hull, GroupLinearDamping, GroupAngularDamping);
    Hull->SetSimulatePhysics(true);
    if (!Hull->IsSimulatingPhysics())
    {
        OutError = TEXT("Chaos did not create a simulated body for the hull");
        return false;
    }
    Hull->SetMassOverrideInKg(NAME_None, Body.MassKg, true);
    Hull->OnComponentHit.AddDynamic(this, &ABTBVehicle::HandleHullHit);
    TargetHeightCm = Hull->GetComponentLocation().Z;
    Damage.OnDurabilityChanged.BindUObject(this, &ABTBVehicle::RefreshPartWear);
    Damage.Initialize(Body);
    bCockpitBurstEmitted = false;
    ContactResolver.Reset();
    bPreviousHoverButton = bHoverRequested;
    bPreviousFireButton = false;
    if (!RegisterSimulationUnit(OutError, bAllowNoHover))
    {
        Hull->DestroyComponent();
        Hull = nullptr;
        return false;
    }
    bInitialized = true;
    InitializeStatusLamps(CatalogById);
    SpawnRepairBots();
    return true;
}

void ABTBVehicle::SpawnRepairBots(const TBitArray<>* PreviouslyAlive)
{
    RepairBots.RemoveAll([](const auto& Bot) { return !Bot.IsValid(); });
    for (int32 Index = 0; Index < Design.Parts.Num(); ++Index)
    {
        if (PreviouslyAlive && (*PreviouslyAlive)[Index])
        {
            continue;
        }
        if (!Design.Parts[Index].ResourcePath.EndsWith(TEXT("/RepairBotContianer.prefab"), ESearchCase::IgnoreCase))
        {
            continue;
        }
        if (RepairBots.ContainsByPredicate([Index](const auto& Bot)
            { return Bot.IsValid() && Bot->GetBayIndex() == Index; }))
        {
            continue;
        }
        FActorSpawnParameters Params;
        Params.Owner = this;
        Params.OverrideLevel = GetLevel();
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const FTransform Bay = GetPartWorldTransform(Index);
        UClass* BotClass = RepairBotClass ? RepairBotClass.Get() : ABTBRepairBot::StaticClass();
        if (auto* Bot = GetWorld()->SpawnActor<ABTBRepairBot>(BotClass, Bay.GetLocation(), Bay.Rotator(), Params))
        {
            Bot->Initialize(*this, Index);
            RepairBots.Add(Bot);
        }
    }
}

bool ABTBVehicle::RegisterSimulationUnit(FString& OutError, bool bAllowNoHover)
{
    UBTBSimulationSubsystem* Sim = GetWorld() ? GetWorld()->GetSubsystem<UBTBSimulationSubsystem>() : nullptr;
    if (!Sim)
    {
        OutError = TEXT("The world has no simulation subsystem");
        return false;
    }
    if (!BTB::Power::FPowerNetwork::BuildNodes(Design, Catalog, PowerNodes, OutError))
    {
        return false;
    }

    // Fracture rebuilds the binding arrays from the still-alive parts. Old node indices are stable
    // source indices; the new unit uses compact indices in the filtered array.
    TArray<BTB::Power::FPowerNode> AllNodes;
    AllNodes = PowerNodes;
    PowerNodes.Reset();
    TMap<int32, int32> NodeRemap;
    NodeRemap.Reserve(AllNodes.Num());
    for (int32 OldIndex = 0; OldIndex < AllNodes.Num(); ++OldIndex)
    {
        const int32 PartIndex = AllNodes[OldIndex].PartIndex;
        if (!bPartAlive.IsValidIndex(PartIndex) || !bPartAlive[PartIndex])
        {
            continue;
        }
        NodeRemap.Add(OldIndex, PowerNodes.Num());
        PowerNodes.Add(AllNodes[OldIndex]);
        // Collection readiness must be visible while idle, without requesting power or claiming loot.
        if (Design.Parts[AllNodes[OldIndex].PartIndex].ResourcePath.EndsWith(
            TEXT("CollectionBotContainer.prefab"), ESearchCase::IgnoreCase))
        {
            PowerNodes.Last().bTrackAvailability = true;
        }
    }

    // The power subsystem compacts nodes after every fracture. Rebind each mount to its new index.
    TurretPowerNodes.Reset(TurretPartIndices.Num());
    for (const int32 PartIndex : TurretPartIndices)
    {
        TurretPowerNodes.Add(PowerNodes.IndexOfByPredicate([PartIndex](const BTB::Power::FPowerNode& Node)
        {
            return Node.PartIndex == PartIndex && Node.Role == BTB::Power::EPowerRole::Load;
        }));
    }

    const bool bHasHoverController = Body.HoverControllerPartIndex != INDEX_NONE &&
        bPartAlive.IsValidIndex(Body.HoverControllerPartIndex) && bPartAlive[Body.HoverControllerPartIndex];
    if (!bHasHoverController && !bAllowNoHover)
    {
        OutError = TEXT("The design has no live hover controller");
        return false;
    }

    int32 ControllerNode = INDEX_NONE;
    if (bHasHoverController)
    {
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
    }

    BTB::Sim::FHoverSettings Settings;
    if (bHasHoverController)
    {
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
        // Unity scales height gain with the mass left on the current rigid body.
        Settings.HeightP = SourceHeightPPerKilogram * GetHullMassKg();
        Settings.HeightI = Hover.HeightI;
        Settings.HeightD = Hover.HeightD;
        Settings.HeightToleranceCm = Hover.ToleranceCm;
        Settings.GravityCompensation = Hover.GravityCompensation;
        Settings.MaximumTiltCos = FMath::Cos(FMath::DegreesToRadians(Hover.MaxTiltDeg));
        Settings.TiltP = Hover.TiltP * ForceUnitsPerNewton;
        Settings.TiltD = Hover.TiltD * ForceUnitsPerNewton;
        Settings.RotationSmoothing = Hover.RotationSmoothing;
        Settings.HeadingResponse = Hover.HeadingResponse;
    }

    HoverThrusters.Reset();
    HoverThrusterPartIndices.Reset();
    // A hull rebuild remaps power nodes. Surviving nozzles keep their pose through that remap.
    const TArray<FPropulsionMount> PreviousMounts = MoveTemp(PropulsionMounts);
    const TArray<FWingMount> PreviousWings = MoveTemp(WingMounts);
    WingControllerNode = INDEX_NONE;
    WingControllerResponseDegreesPerSecond = 90.0f;
    for (int32 PartIndex = 0; PartIndex < Design.Parts.Num(); ++PartIndex)
    {
        if (!bPartAlive.IsValidIndex(PartIndex) || !bPartAlive[PartIndex])
        {
            continue;
        }
        const BTB::Design::FDesignPartDefinition* Definition = Catalog.FindByPredicate(
            [this, PartIndex](const BTB::Design::FDesignPartDefinition& Entry)
            {
                return Entry.Id.Equals(Design.Parts[PartIndex].TypeId, ESearchCase::CaseSensitive);
            });
        if (!Definition)
        {
            continue;
        }
        if (Definition->WingController.IsSet())
        {
            for (int32 OldIndex = 0; OldIndex < AllNodes.Num(); ++OldIndex)
            {
                if (AllNodes[OldIndex].PartIndex == PartIndex)
                {
                    if (const int32* Remapped = NodeRemap.Find(OldIndex))
                    {
                        WingControllerNode = *Remapped;
                        WingControllerResponseDegreesPerSecond = Definition->WingController->SurfaceResponseDegreesPerSecond;
                    }
                    break;
                }
            }
        }
        if (Definition->Wing.IsSet())
        {
            FWingMount& Wing = WingMounts.AddDefaulted_GetRef();
            Wing.PartIndex = PartIndex;
            Wing.LocalPositionCm = Design.Parts[PartIndex].LocalTransform.GetLocation();
            Wing.LocalRotation = Design.Parts[PartIndex].LocalTransform.GetRotation();
            Wing.Definition = Definition->Wing.GetValue();
            if (const auto* Previous = PreviousWings.FindByPredicate([PartIndex](const FWingMount& Entry)
                { return Entry.PartIndex == PartIndex; }))
            {
                Wing.DeflectionRadians = Previous->DeflectionRadians;
            }
        }
        if (!Definition->Thrust.IsSet())
        {
            continue;
        }
        const BTB::Design::FDesignThrustDefinition& Thrust = Definition->Thrust.GetValue();
        int32 OldNodeIndex = INDEX_NONE;
        for (int32 Index = 0; Index < AllNodes.Num(); ++Index)
        {
            if (AllNodes[Index].PartIndex == PartIndex)
            {
                OldNodeIndex = Index;
                break;
            }
        }
        const int32* Remapped = NodeRemap.Find(OldNodeIndex);
        if (OldNodeIndex == INDEX_NONE || !Remapped)
        {
            // A destroyed thruster also loses its power node; nothing remains to bind.
            continue;
        }
        const FVector MountCm = Design.Parts[PartIndex].LocalTransform.GetLocation();
        if (Thrust.Kind == BTB::Flight::EThrusterKind::Hover)
        {
            HoverThrusters.Add({*Remapped, MountCm, Thrust.MaxThrustN * ForceUnitsPerNewton,
                Thrust.MaxThrustChangeRateNPerSec * ForceUnitsPerNewton,
                RetainedHoverForces.FindRef(PartIndex)});
            HoverThrusterPartIndices.Add(PartIndex);
        }
        else if (Thrust.Kind == BTB::Flight::EThrusterKind::Universal ||
            Thrust.Kind == BTB::Flight::EThrusterKind::Main)
        {
            FPropulsionMount& Mount = PropulsionMounts.AddDefaulted_GetRef();
            Mount.PowerNodeIndex = *Remapped;
            Mount.PartIndex = PartIndex;
            Mount.LocalPositionCm = MountCm;
            Mount.LocalForward = Design.Parts[PartIndex].LocalTransform.GetUnitAxis(EAxis::X);
            const auto* Previous = PreviousMounts.FindByPredicate([PartIndex](const FPropulsionMount& Entry)
            {
                return Entry.PartIndex == PartIndex;
            });
            Mount.LocalVisualRotation = Previous ? Previous->LocalVisualRotation :
                Design.Parts[PartIndex].LocalTransform.GetRotation();
            Mount.Kind = Thrust.Kind;
            Mount.LocalForceAxis = Mount.Kind == BTB::Flight::EThrusterKind::Universal
                ? Mount.LocalVisualRotation.GetForwardVector() : Mount.LocalForward;
            Mount.MaxForceKgCmPerSec2 = Thrust.MaxThrustN * ForceUnitsPerNewton;
            Mount.MaxForceChangePerSecond = Thrust.MaxThrustChangeRateNPerSec * ForceUnitsPerNewton;
            Mount.CurrentForceKgCmPerSec2 = Previous ? Previous->CurrentForceKgCmPerSec2 : 0.0f;
            if (Mount.Kind == BTB::Flight::EThrusterKind::Universal)
            {
                UpdateUniversalThrusterVisual(PartIndex, Mount.LocalVisualRotation);
            }
        }
    }

    if (PowerNodes.IsEmpty())
    {
        // Nothing remains that the simulation can drive. The caller keeps the actor for visuals.
        Unit = {};
        bInitialized = true;
        return true;
    }

    // A split hull can keep the controller after losing its last hover thruster.
    // Keep its power network active without binding an unusable hover system.
    if (HoverThrusters.IsEmpty())
    {
        ControllerNode = INDEX_NONE;
    }
    Unit = Sim->RegisterUnit(PowerNodes, ControllerNode, HoverThrusters, Settings, Hull);
    if (Unit.Slot == INDEX_NONE)
    {
        OutError = TEXT("The simulation subsystem rejected the vehicle registration");
        return false;
    }
    LastSimulationStep = Sim->GetStepCount();
    RetainedHoverForces.Reset();
    return true;
}

void ABTBVehicle::BeginPlay()
{
    Super::BeginPlay();
    if (DesignFile.FilePath.IsEmpty())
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
    for (const auto& Bot : RepairBots)
    {
        if (Bot.IsValid())
        {
            Bot->Destroy();
        }
    }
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

void ABTBVehicle::GatherThrusterReadings(TArray<FBTBThrusterReading>& OutReadings) const
{
    OutReadings.Reset();
    const auto* Sim = GetWorld() ? GetWorld()->GetSubsystem<UBTBSimulationSubsystem>() : nullptr;
    const auto States = Sim ? Sim->GetPowerStates(Unit) : TConstArrayView<BTB::Power::FPowerNodeState>();
    const auto* Output = Sim ? Sim->FindOutput(Unit) : nullptr;
    const bool bInFlight = Hull && Hull->IsSimulatingPhysics() && !IsCockpitDestroyed();
    const auto Add = [this, &OutReadings, States, bInFlight](int32 Part, int32 Node, BTB::Flight::EThrusterKind Kind,
        float Force, float MaxForce, const FVector& LocalMountCm, const FVector& LocalForceAxis)
    {
        const FString Name = FPaths::GetBaseFilename(Design.Parts[Part].ResourcePath);
        const float Power = States.IsValidIndex(Node) && PowerNodes.IsValidIndex(Node) && PowerNodes[Node].bEnabled
            ? States[Node].SupplyEfficiency : 0.0f;
        OutReadings.Add({Name.IsEmpty() ? Design.Parts[Part].TypeId : Name, Kind,
            bInFlight ? Force / ForceUnitsPerNewton : 0.0f, MaxForce / ForceUnitsPerNewton, Power, LocalMountCm, Part,
            LocalForceAxis});
    };
    for (int32 Index = 0; Index < HoverThrusters.Num(); ++Index)
    {
        const auto& Mount = HoverThrusters[Index];
        const float Force = Output && Output->HoverForces.IsValidIndex(Index) ? Output->HoverForces[Index] : 0.0f;
        Add(HoverThrusterPartIndices[Index], Mount.PowerNodeIndex, BTB::Flight::EThrusterKind::Hover, Force,
            Mount.MaxForce, Mount.LocalPositionCm, FVector::UpVector);
    }
    for (const auto& Mount : PropulsionMounts)
    {
        Add(Mount.PartIndex, Mount.PowerNodeIndex, Mount.Kind, Mount.CurrentForceKgCmPerSec2,
            Mount.MaxForceKgCmPerSec2, Mount.LocalPositionCm, Mount.LocalForceAxis);
    }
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

    const int32 PartIndex = ResolvePartAtWorldLocation(WorldHit);
    const bool bApplied = Damage.ApplyDamage(PartIndex, DamageAmount, TimeSeconds);
    // A mode may remove the actor immediately after a weapon hit, before its next tick.
    EmitCockpitBurstIfDestroyed();
    return bApplied;
}

void ABTBVehicle::EmitCockpitBurstIfDestroyed()
{
    if (bCockpitBurstEmitted || !IsCockpitDestroyed())
    {
        return;
    }

    bCockpitBurstEmitted = true;
    UWorld* World = GetWorld();
    const FVector Center = GetCockpitLocation();
    if (auto* Vfx = World->GetSubsystem<UBTBWorldVfx>())
    {
        Vfx->PlayExplosion(Center, true);
    }
    if (UGameInstance* Instance = World->GetGameInstance())
    {
        if (auto* Audio = Instance->GetSubsystem<UBTBAudioSubsystem>())
        {
            Audio->PlaySfx(BTB::Audio::EBTBSfx::Explosion, Center);
        }
    }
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

void ABTBVehicle::ApplyInputFrame(const BTB::Input::FInputFrame& Frame, float InViewYawDegrees,
    BTB::Flight::EPropulsionSteering Steering)
{
    InputFrame = Frame;
    ViewYawDegrees = InViewYawDegrees;
    PropulsionSteering = Steering;
    bHasInputFrame = true;

    // Hover is an edge-triggered toggle carried inside the same frame as movement.
    const bool bHoverButton = Frame.HasButton(BTB::Input::EInputButton::Hover);
    if (bHoverButton && !bPreviousHoverButton)
    {
        bHoverRequested = !bHoverRequested;
    }
    bPreviousHoverButton = bHoverButton;

    const bool bFireButton = Frame.HasButton(BTB::Input::EInputButton::Fire);
    if (bFireButton && !bPreviousFireButton)
    {
        bFirePressed = true;
    }
    bPreviousFireButton = bFireButton;

    FVector Move(Frame.GetMoveAxis().X, Frame.GetMoveAxis().Y, 0.0);
    if (Move.SizeSquared() > 1.0)
    {
        Move.Normalize();
    }
    const float ThrottleScale = Frame.Throttle > 0 ? 0.25f + 0.75f * Frame.GetThrottle01() : 1.0f;
    const float Speed = MaxMoveSpeedCmPerSec * ThrottleScale *
        (Frame.HasButton(BTB::Input::EInputButton::Boost) ? BoostMultiplier : 1.0f);
    SetReferenceVelocityCmPerSec(FRotator(0.0f, ViewYawDegrees, 0.0f).RotateVector(Move * Speed));
    SetLiftHeld(Frame.HasButton(BTB::Input::EInputButton::LiftUp),
        Frame.HasButton(BTB::Input::EInputButton::LiftDown));
    bBrakeRequested = Frame.HasButton(BTB::Input::EInputButton::Brake);
}

bool ABTBVehicle::ConsumeFirePressed()
{
    const bool bPressed = bFirePressed;
    bFirePressed = false;
    return bPressed;
}

FTransform ABTBVehicle::GetPartWorldTransform(int32 PartIndex) const
{
    if (!Design.Parts.IsValidIndex(PartIndex))
    {
        return GetActorTransform();
    }
    return Design.Parts[PartIndex].LocalTransform * GetActorTransform();
}

bool ABTBVehicle::IsPartAlive(int32 PartIndex) const
{
    return bPartAlive.IsValidIndex(PartIndex) && bPartAlive[PartIndex];
}

bool ABTBVehicle::IsBotBayAlive(int32 PartIndex) const
{
    // A severed bay may retain durability on its fragment. Neither loss of power nor
    // a docked ship, however, invalidates a home still attached to its live carrier.
    return IsPartAlive(PartIndex) && !Damage.IsDestroyed(PartIndex) && !IsCockpitDestroyed();
}

int32 ABTBVehicle::GetRetainedPartCount() const
{
    int32 Count = 0;
    for (const bool bAlive : bPartAlive)
    {
        Count += bAlive ? 1 : 0;
    }
    return Count;
}

TArray<FVector> ABTBVehicle::GetAliveTurretWorldLocations() const
{
    TArray<FVector> Locations;
    for (int32 Index = 0; Index < TurretMountsLocal.Num(); ++Index)
    {
        FVector Location;
        if (TryGetTurretWorldLocation(Index, Location))
        {
            Locations.Add(Location);
        }
    }
    return Locations;
}

void ABTBVehicle::GetHullSamplePointsWorld(TArray<FVector>& OutPoints) const
{
    OutPoints.Reset(6);
    FVector Local[6];
    bool bFound[6] = {false, false, false, false, false, false};
    for (const BTB::Assembly::FPartPhysics& Part : Body.Parts)
    {
        if (!IsPartAlive(Part.PartIndex))
        {
            continue;
        }
        const FVector Center = Part.Box.CenterCm;
        for (int32 Side = 0; Side < 6; ++Side)
        {
            const int32 Axis = Side / 2;
            const bool bFarther = (Side & 1) == 0
                ? (!bFound[Side] || Center[Axis] > Local[Side][Axis])
                : (!bFound[Side] || Center[Axis] < Local[Side][Axis]);
            if (bFarther)
            {
                Local[Side] = Center;
                bFound[Side] = true;
            }
        }
    }
    const FTransform Pose = GetActorTransform();
    const FVector FallbackCenter = Body.BoundsCm.IsValid ? Body.BoundsCm.GetCenter() : FVector::ZeroVector;
    const FVector FallbackExtent = Body.BoundsCm.IsValid ? Body.BoundsCm.GetExtent() : FVector::ZeroVector;
    for (int32 Side = 0; Side < 6; ++Side)
    {
        FVector LocalPoint = Local[Side];
        if (!bFound[Side])
        {
            LocalPoint = FallbackCenter;
            LocalPoint[Side / 2] += (Side & 1) == 0 ? FallbackExtent[Side / 2] : -FallbackExtent[Side / 2];
        }
        OutPoints.Add(Pose.TransformPosition(LocalPoint));
    }
}

bool ABTBVehicle::TryGetTurretWorldLocation(int32 MountIndex, FVector& OutLocation) const
{
    if (!TurretPartIndices.IsValidIndex(MountIndex) || !IsPartAlive(TurretPartIndices[MountIndex]) ||
        Damage.IsDestroyed(TurretPartIndices[MountIndex]))
    {
        return false;
    }
    OutLocation = GetActorTransform().TransformPosition(TurretMountsLocal[MountIndex]);
    return true;
}

bool ABTBVehicle::SetTurretTargetAvailable(int32 MountIndex, bool bAvailable)
{
    if (!TurretPowerNodes.IsValidIndex(MountIndex))
    {
        return false;
    }
    const int32 Node = TurretPowerNodes[MountIndex];
    UBTBSimulationSubsystem* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    if (Node == INDEX_NONE || !Sim || !Sim->SetLoadRequested(Unit, Node, bAvailable) || !bAvailable)
    {
        return false;
    }
    // A new request becomes eligible only after the fixed step has validated minimum supply.
    const auto States = Sim->GetPowerStates(Unit);
    return States.IsValidIndex(Node) && States[Node].bWorking;
}

bool ABTBVehicle::TryGetTurretMuzzle(int32 MountIndex, FTransform& OutMuzzle) const
{
    FVector Mount;
    if (!TryGetTurretWorldLocation(MountIndex, Mount) || !TurretRigs.IsValidIndex(MountIndex))
    {
        return false;
    }
    OutMuzzle = TurretRigs[MountIndex].GetMuzzlePose(VisualParts->GetComponentTransform());
    return true;
}

bool ABTBVehicle::TryGetTurretMuzzles(int32 MountIndex, BTB::Presentation::FTurretMuzzlePoses& OutMuzzles) const
{
    FVector Mount;
    if (!TryGetTurretWorldLocation(MountIndex, Mount) || !TurretRigs.IsValidIndex(MountIndex))
    {
        OutMuzzles.Reset();
        return false;
    }
    TurretRigs[MountIndex].GetMuzzlePoses(VisualParts->GetComponentTransform(), OutMuzzles);
    return !OutMuzzles.IsEmpty();
}

const FBTBTurretShellWeapon* ABTBVehicle::GetTurretShellWeapon(int32 MountIndex) const
{
    return ShellTurretMounts.IsValidIndex(MountIndex) && ShellTurretMounts[MountIndex] ? &ShellWeapon : nullptr;
}

const FBTBTurretWeapon& ABTBVehicle::GetTurretWeapon(int32 MountIndex) const
{
    if (const auto* Shell = GetTurretShellWeapon(MountIndex))
    {
        return *Shell;
    }
    return LaserWeapon;
}

bool ABTBVehicle::IsTurretVolleyReady(int32 MountIndex, double Now) const
{
    return NextTurretVolley.IsValidIndex(MountIndex) && Now >= NextTurretVolley[MountIndex];
}

float ABTBVehicle::BeginTurretVolley(int32 MountIndex, double Now)
{
    if (!IsTurretVolleyReady(MountIndex, Now) || !TurretPowerNodes.IsValidIndex(MountIndex))
    {
        return 0;
    }
    const int32 Node = TurretPowerNodes[MountIndex];
    const auto* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    const auto States = Sim ? Sim->GetPowerStates(Unit) : TConstArrayView<BTB::Power::FPowerNodeState>();
    if (!States.IsValidIndex(Node) || !States[Node].bWorking || States[Node].SupplyEfficiency <= 0)
    {
        return 0;
    }
    const float Efficiency = States[Node].SupplyEfficiency;
    NextTurretVolley[MountIndex] = Now + FMath::Max(0.01f, GetTurretWeapon(MountIndex).Interval) /
        FMath::Max(0.0001f, Efficiency);
    return Efficiency;
}

bool ABTBVehicle::ApplyTurretImpact(const FVector& HitPoint, float HitDamage, double Now, const FVector& Impulse)
{
    if (IsCockpitDestroyed())
    {
        return false;
    }
    // Apply momentum to the current body before damage can split or remove it.
    if (!Impulse.IsNearlyZero() && Hull->IsSimulatingPhysics())
    {
        Hull->AddImpulseAtLocation(Impulse, HitPoint);
    }
    return ApplyWeaponHit(HitPoint, HitDamage, Now);
}

bool ABTBVehicle::AimTurretAt(int32 MountIndex, const FHitResult& Target, FTransform& OutMuzzle)
{
    if (!TryGetTurretMuzzle(MountIndex, OutMuzzle))
    {
        return false;
    }
    const FBTBTurretShellWeapon* Shell = GetTurretShellWeapon(MountIndex);
    const UPrimitiveComponent* TargetBody = Target.GetComponent();
    const FVector SurfacePoint = Target.ImpactPoint;
    const FVector TargetVelocity = Shell && TargetBody
        ? TargetBody->GetPhysicsLinearVelocityAtPoint(SurfacePoint, Target.BoneName) : FVector::ZeroVector;
    const auto ResolveAim = [&](const FVector& Muzzle)
    {
        return Shell ? BTB::Combat::ResolveProjectileAim(Muzzle, SurfacePoint,
            Hull->GetPhysicsLinearVelocityAtPoint(Muzzle), TargetVelocity,
            Shell->SpeedCmPerSecond, Shell->Lifetime, Shell->RangeCm) : SurfacePoint;
    };

    auto& Rig = TurretRigs[MountIndex];
    const FTransform VehiclePose = VisualParts->GetComponentTransform();
    Rig.AimAt(VehiclePose, ResolveAim(OutMuzzle.GetLocation()), GetWorld()->GetDeltaSeconds(),
        TurretYawSpeed, TurretPitchSpeed, TurretMinElevation, TurretMaxElevation);
    OutMuzzle = Rig.GetMuzzlePose(VehiclePose);
    // Moving the rig also moves the muzzle. Check alignment from the new firing pose.
    const FVector ToTarget = (ResolveAim(OutMuzzle.GetLocation()) - OutMuzzle.GetLocation()).GetSafeNormal();
    return (OutMuzzle.GetUnitAxis(EAxis::X) | ToTarget) >= FMath::Cos(FMath::DegreesToRadians(TurretFireAngle));
}

int32 ABTBVehicle::ResolvePartAtWorldLocation(const FVector& WorldLocation) const
{
    int32 ClosestPart = INDEX_NONE;
    double ClosestDistanceSquared = TNumericLimits<double>::Max();
    double ClosestCenterSquared = TNumericLimits<double>::Max();
    const FVector LocalHit = Hull->GetComponentTransform().InverseTransformPosition(WorldLocation);
    for (const BTB::Assembly::FPartPhysics& Part : Body.Parts)
    {
        if (!IsPartAlive(Part.PartIndex) || Damage.IsDestroyed(Part.PartIndex))
        {
            continue;
        }
        // The hit is on a compound hull. A large box surface can be closer to a neighboring
        // part's center than to its own center, so only use centers to break overlapping ties.
        const FVector Offset = Part.Box.Rotation.UnrotateVector(LocalHit - Part.Box.CenterCm);
        const FVector HalfSize = Part.Box.SizeCm * 0.5;
        const double DistanceSquared = FBox(-HalfSize, HalfSize).ComputeSquaredDistanceToPoint(Offset);
        const double CenterSquared = Offset.SizeSquared();
        if (DistanceSquared < ClosestDistanceSquared ||
            (DistanceSquared == ClosestDistanceSquared && CenterSquared < ClosestCenterSquared))
        {
            ClosestDistanceSquared = DistanceSquared;
            ClosestCenterSquared = CenterSquared;
            ClosestPart = Part.PartIndex;
        }
    }
    return ClosestPart;
}

void ABTBVehicle::HandleHullHit(UPrimitiveComponent* HitComponent, AActor* OtherActor,
    UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit)
{
    ++HitEventCount;
    if (!bInitialized || !Hull || !OtherComponent)
    {
        return;
    }
    FVector OtherVelocity = FVector::ZeroVector;
    float OtherMassKg = 0.0f;
    const bool bOtherStatic = !OtherComponent->IsSimulatingPhysics();
    if (!bOtherStatic)
    {
        OtherVelocity = OtherComponent->GetPhysicsLinearVelocity();
        OtherMassKg = OtherComponent->GetMass();
    }
    RecordContact(Hit.ImpactPoint, OtherVelocity, OtherMassKg, bOtherStatic, NormalImpulse);
}

bool ABTBVehicle::RecordContact(const FVector& WorldPoint, const FVector& OtherVelocityCmPerSec, float OtherMassKg,
    bool bOtherStatic, const FVector& NormalImpulseKgCmPerSec)
{
    if (!bInitialized || !Hull)
    {
        return false;
    }
    const int32 PartIndex = ResolvePartAtWorldLocation(WorldPoint);
    if (PartIndex == INDEX_NONE)
    {
        return false;
    }

    BTB::Combat::FContactPoint Contact;
    Contact.Normal = FVector::UpVector;
    Contact.ImpulseKgCmPerSec = NormalImpulseKgCmPerSec;
    Contact.PartIndex = PartIndex;
    const TArray<BTB::Combat::FContactPoint> Contacts = {Contact};

    BTB::Combat::FContactEvent Event;
    Event.bBodySimulating = Hull->IsSimulatingPhysics();
    Event.bOtherStatic = bOtherStatic;
    Event.TimeSeconds = GetWorld()->GetTimeSeconds();
    Event.BodyMassKg = GetHullMassKg();
    Event.OtherMassKg = OtherMassKg;
    Event.RelativeVelocityCmPerSec = Hull->GetPhysicsLinearVelocity() - OtherVelocityCmPerSec;
    Event.bIsPlayerUnit = bIsPlayerVehicle;
    Event.Contacts = Contacts;

    TOptional<BTB::Combat::FPlayerImpact> PlayerImpact;
    ContactResolver.Record(Event, PlayerImpact);
    if (PlayerImpact.IsSet())
    {
        LastImpactEnergyJ = PlayerImpact->EnergyJ;
    }
    return true;
}

bool ABTBVehicle::ApplyContactForTest(const FVector& WorldPoint, const FVector& OtherVelocityCmPerSec,
    float OtherMassKg, bool bOtherStatic, const FVector& NormalImpulseKgCmPerSec)
{
    return RecordContact(WorldPoint, OtherVelocityCmPerSec, OtherMassKg, bOtherStatic, NormalImpulseKgCmPerSec);
}

BTB::Nav::FNavigationHit ABTBVehicle::QueryNavigationHit(const FVector& WorldDirection, float RangeCm) const
{
    BTB::Nav::FNavigationHit Result;
    if (!bInitialized || !Hull || RangeCm <= 0.0f || WorldDirection.IsNearlyZero())
    {
        return Result;
    }
    const FVector Origin = Hull->GetComponentLocation();
    const FBox HullBounds = Body.BoundsCm.TransformBy(Hull->GetComponentTransform());
    const FVector Extent = HullBounds.GetExtent();
    const FVector Midpoint = Origin + WorldDirection.GetSafeNormal() * RangeCm * 0.5f;

    TArray<FOverlapResult> Overlaps;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BTBNavHit), false, this);
    GetWorld()->OverlapMultiByChannel(Overlaps, Midpoint, FQuat::Identity, ECC_WorldStatic,
        FCollisionShape::MakeBox(Extent + FVector(RangeCm * 0.5f)), Params);

    TArray<BTB::Nav::FNavigationObstacle> Obstacles;
    TSet<const UPrimitiveComponent*> Seen;
    for (const FOverlapResult& Overlap : Overlaps)
    {
        const UPrimitiveComponent* Component = Overlap.GetComponent();
        if (!Component || Component == Hull || Seen.Contains(Component))
        {
            continue;
        }
        Seen.Add(Component);
        BTB::Nav::FNavigationObstacle& Obstacle = Obstacles.AddDefaulted_GetRef();
        Obstacle.Id = static_cast<int32>(Component->GetUniqueID());
        Obstacle.BoundsCm = Component->Bounds.GetBox();
    }
    return BTB::Nav::FNavigationQuery::SweepHull(HullBounds, WorldDirection, RangeCm, Obstacles, 64);
}

BTB::Nav::FNavigationEscape ABTBVehicle::QueryNavigationEscape(float ClearanceCm) const
{
    BTB::Nav::FNavigationEscape Result;
    if (!bInitialized || !Hull)
    {
        return Result;
    }
    const FBox HullBounds = Body.BoundsCm.TransformBy(Hull->GetComponentTransform());
    TArray<FOverlapResult> Overlaps;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BTBNavEscape), false, this);
    GetWorld()->OverlapMultiByChannel(Overlaps, HullBounds.GetCenter(), FQuat::Identity, ECC_WorldStatic,
        FCollisionShape::MakeBox(HullBounds.GetExtent() + FVector(ClearanceCm)), Params);

    TArray<BTB::Nav::FNavigationObstacle> Obstacles;
    TSet<const UPrimitiveComponent*> Seen;
    for (const FOverlapResult& Overlap : Overlaps)
    {
        const UPrimitiveComponent* Component = Overlap.GetComponent();
        if (!Component || Component == Hull || Seen.Contains(Component))
        {
            continue;
        }
        Seen.Add(Component);
        BTB::Nav::FNavigationObstacle& Obstacle = Obstacles.AddDefaulted_GetRef();
        Obstacle.Id = static_cast<int32>(Component->GetUniqueID());
        Obstacle.BoundsCm = Component->Bounds.GetBox();
    }
    return BTB::Nav::FNavigationQuery::ComputeEscape(HullBounds, Obstacles, ClearanceCm, 64);
}

void ABTBVehicle::FlushPendingContactDamage()
{
    if (ContactResolver.HasPendingDamage())
    {
        ContactResolver.Flush(Damage, GetWorld()->GetTimeSeconds());
    }
}

void ABTBVehicle::RefreshPartWear(int32 Index)
{
    if (Index == INDEX_NONE)
    {
        BlockWear.Reset();
        return;
    }
    // Moving weapon rigs and gimbals have no static surface to carry an overlay.
    if (!IsPartAlive(Index) || ArticulatedTurretParts[Index] || UniversalThrusterVisuals.Contains(Index) ||
        WingSurfaceVisuals.Contains(Index))
    {
        BlockWear.Remove(Index);
        return;
    }
    const auto& Part = Design.Parts[Index];
    const auto& Box = Body.Parts[Index].Box;
    UStaticMesh* Art = Part.MaterialId.IsEmpty() ? PartMeshes[Index].Get() : nullptr;
    const FTransform Pose = Art ? BTB::PartArt::FitMesh(*Art, Part.LocalTransform) :
        (Part.MaterialId.IsEmpty() && !BTB::Presentation::IsBasicBrick(Part) ?
            FTransform(Box.Rotation, Box.CenterCm, Box.SizeCm / 100.) : Part.LocalTransform);
    BlockWear.Update(*this, Index, Art ? Art : VisualParts->GetStaticMesh().Get(), Pose,
        Damage.GetDurability(Index), Damage.GetMaxDurability(Index));
}

void ABTBVehicle::RebuildVisuals(TConstArrayView<int32> PartIndices)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_FractureRetainedVisuals);
    BTB::Presentation::FVehicleVisualBatch VisualBatch(PartIndices.Num());
    for (const int32 PartIndex : PartIndices)
    {
        if (!Body.Parts.IsValidIndex(PartIndex))
        {
            continue;
        }
        if (Design.Parts[PartIndex].TypeId == TEXT("btb.flight-wing"))
        {
            const auto* Wing = WingMounts.FindByPredicate([PartIndex](const FWingMount& Entry)
            {
                return Entry.PartIndex == PartIndex;
            });
            UpdateWingSurfaceVisual(PartIndex, Wing ? Wing->DeflectionRadians : 0.f);
        }
        else if (!ArticulatedTurretParts[PartIndex] && !EnsureUniversalThrusterVisual(PartIndex))
        {
            VisualBatch.Add(Body.Parts[PartIndex], PartColors[PartIndex], Design.Parts[PartIndex], PartMeshes[PartIndex]);
        }
    }
    VisualBatch.Submit(*VisualParts, ArtBatches);
    for (auto It = WingSurfaceVisuals.CreateIterator(); It; ++It)
    {
        if (!PartIndices.Contains(It.Key()))
        {
            if (It.Value().IsValid())
            {
                It.Value()->DestroyComponent();
            }
            It.RemoveCurrent();
        }
    }
}

void ABTBVehicle::UpdateWingSurfaceVisual(int32 PartIndex, float DeflectionRadians)
{
    if (!Hull || !PartMeshes.IsValidIndex(PartIndex) || !PartMeshes[PartIndex])
    {
        return;
    }
    UStaticMeshComponent* Component = WingSurfaceVisuals.FindRef(PartIndex).Get();
    if (!Component)
    {
        Component = NewObject<UStaticMeshComponent>(this);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetGenerateOverlapEvents(false);
        Component->SetCanEverAffectNavigation(false);
        Component->SetCastShadow(true);
        Component->SetupAttachment(Hull);
        Component->SetStaticMesh(PartMeshes[PartIndex]);
        Component->RegisterComponent();
        WingSurfaceVisuals.Add(PartIndex, Component);
    }
    const FTransform MeshPose = BTB::PartArt::FitMesh(*PartMeshes[PartIndex], Design.Parts[PartIndex].LocalTransform);
    FTransform VisualPose = MeshPose;
    const FQuat SurfaceHinge(FVector::RightVector, -DeflectionRadians);
    VisualPose.SetRotation((Design.Parts[PartIndex].LocalTransform.GetRotation() * SurfaceHinge).GetNormalized());
    Component->SetRelativeTransform(VisualPose);
}

void ABTBVehicle::RebuildAliveMask(TConstArrayView<int32> PartIndices)
{
    const TBitArray<> PreviouslyAlive = bPartAlive;
    bPartAlive.Init(false, Body.Parts.Num());
    for (const int32 PartIndex : PartIndices)
    {
        if (bPartAlive.IsValidIndex(PartIndex))
        {
            bPartAlive[PartIndex] = true;
        }
    }
    for (TConstSetBitIterator<> Part(PreviouslyAlive); Part; ++Part)
    {
        if (!IsPartAlive(Part.GetIndex()))
        {
            BlockWear.Remove(Part.GetIndex());
        }
    }
    for (auto It = UniversalThrusterVisuals.CreateIterator(); It; ++It)
    {
        if (!IsPartAlive(It.Key()))
        {
            if (auto* Visual = It.Value().Get())
            {
                Visual->DestroyComponent();
            }
            It.RemoveCurrent();
        }
    }
    for (int32 Index = 0; Index < TurretRigs.Num(); ++Index)
    {
        if (!IsPartAlive(TurretPartIndices[Index]))
        {
            TurretRigs[Index].RemoveVisual();
        }
        else if (PreviouslyAlive.IsValidIndex(TurretPartIndices[Index]) && !PreviouslyAlive[TurretPartIndices[Index]])
        {
            const auto& Part = Design.Parts[TurretPartIndices[Index]];
            const auto* Definition = Catalog.FindByPredicate([&Part](const auto& Entry) { return Entry.Id == Part.TypeId; });
            TurretRigs[Index].Initialize(*VisualParts, Part.LocalTransform, Part.ResourcePath,
                Definition ? BTB::PartArt::LoadArticulatedMesh(*Definition) : nullptr);
        }
    }
}

bool ABTBVehicle::ApplyRetainedParts(TConstArrayView<int32> PartIndices)
{
    if (!Hull)
    {
        return false;
    }
    if (PartIndices.IsEmpty())
    {
        RebuildAliveMask({});
        VisualParts->ClearInstances();
        BTB::PartArt::ClearBatches(ArtBatches);
        BTB::PartArt::ClearStructuralInstances(*VisualParts);
        Hull->SetSimulatePhysics(false);
        Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (Unit.Slot != INDEX_NONE)
        {
            if (UBTBSimulationSubsystem* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>())
            {
                Sim->ReleaseUnit(Unit);
            }
            Unit = {};
        }
        bInitialized = true;
        return true;
    }

    const bool bWasSimulating = Hull->IsSimulatingPhysics();
    const FVector LinearVelocity = Hull->GetPhysicsLinearVelocity();
    const FVector AngularVelocity = Hull->GetPhysicsAngularVelocityInRadians();
    const FVector OldCenterOfMass = Hull->GetCenterOfMass();
    FString Error;
    if (!Hull->InitializeSubset(Body, PartIndices, Error))
    {
        UE_LOG(LogTemp, Error, TEXT("BTBVehicle could not rebuild the retained hull: %s"), *Error);
        return false;
    }
    // Siege defenders can still be docked when damage removes a part.
    if (bWasSimulating)
    {
        Hull->SetPhysicsLinearVelocity(BTB::Assembly::VelocityAtPoint(
            LinearVelocity, AngularVelocity, Hull->GetCenterOfMass(), OldCenterOfMass));
        Hull->SetPhysicsAngularVelocityInRadians(AngularVelocity, false);
    }
    RebuildVisuals(PartIndices);
    RebuildAliveMask(PartIndices);

    if (UBTBSimulationSubsystem* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>())
    {
        if (Unit.Slot != INDEX_NONE)
        {
            if (const auto* Output = Sim->FindOutput(Unit))
            {
                for (int32 Index = 0; Index < HoverThrusterPartIndices.Num(); ++Index)
                {
                    if (Output->HoverForces.IsValidIndex(Index))
                    {
                        RetainedHoverForces.Add(HoverThrusterPartIndices[Index], Output->HoverForces[Index]);
                    }
                }
            }
            Sim->ReleaseUnit(Unit);
            Unit = {};
        }
    }
    if (!RegisterSimulationUnit(Error, true))
    {
        UE_LOG(LogTemp, Error, TEXT("BTBVehicle could not re-register the retained unit: %s"), *Error);
        return false;
    }
    bInitialized = true;
    return true;
}

int32 ABTBVehicle::GetFragmentCount() const
{
    return Algo::CountIf(SpawnedFragments, [](const auto& Fragment) { return Fragment.IsValid(); });
}

int64 ABTBVehicle::GetDockRefitQuote(float CoinsPerHealth, int64 ReplacementValue) const
{
    if (!bInitialized || IsCockpitDestroyed() || Body.Parts.IsEmpty())
    {
        return 0;
    }
    TBitArray<> Detached(false, Body.Parts.Num());
    for (const auto& Fragment : SpawnedFragments)
    {
        if (ABTBFragment* LiveFragment = Fragment.Get())
        {
            for (const int32 Index : LiveFragment->GetSourcePartIndices())
            {
                Detached[Index] = true;
            }
        }
    }
    double LostHealth = 0;
    int32 Missing = 0;
    bool bDetached = false;
    for (const auto& Part : Body.Parts)
    {
        const int32 Index = Part.PartIndex;
        if ((!IsPartAlive(Index) && !Detached[Index]) || Damage.IsDestroyed(Index))
        {
            ++Missing;
            continue;
        }
        bDetached |= Detached[Index];
        LostHealth += FMath::Max(0.0f, Damage.GetMaxDurability(Index) - Damage.GetDurability(Index));
    }
    const int64 Price = FMath::CeilToInt64(LostHealth * CoinsPerHealth +
        static_cast<double>(ReplacementValue) * Missing / Body.Parts.Num());
    return bDetached ? FMath::Max<int64>(1, Price) : Price;
}

bool ABTBVehicle::RefitAtDock(const FTransform& Dock, FString& OutError)
{
    if (!bInitialized || !Hull || IsCockpitDestroyed() || Hull->IsSimulatingPhysics())
    {
        OutError = TEXT("Refit requires a living docked unit.");
        return false;
    }

    FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBSiegeFleetRefitSpace), false, this);
    for (const auto& Fragment : SpawnedFragments)
    {
        if (ABTBFragment* LiveFragment = Fragment.Get())
        {
            // The refit recovers these same parts. They may still be near the dock.
            Query.AddIgnoredActor(LiveFragment);
        }
    }
    for (const auto& Part : Body.Parts)
    {
        const auto& Box = Part.Box;
        const FVector Half = (Box.SizeCm * 0.5 - FVector(6)).ComponentMax(FVector(1));
        if (GetWorld()->OverlapBlockingTestByProfile(Dock.TransformPosition(Box.CenterCm),
            Dock.GetRotation() * Box.Rotation, Hull->GetCollisionProfileName(), FCollisionShape::MakeBox(Half), Query))
        {
            OutError = TEXT("Clear the dock of obstructions before repair.");
            return false;
        }
    }

    if (GetRetainedPartCount() != Body.Parts.Num())
    {
        const TBitArray<> PreviouslyAlive = bPartAlive;
        BTB::Design::FBlockGraph RestoredGraph;
        if (!BTB::Design::FBlockGraph::Build(Design, Catalog, RestoredGraph, OutError))
        {
            return false;
        }
        TArray<int32> AllParts;
        AllParts.Reserve(Body.Parts.Num());
        for (const auto& Part : Body.Parts)
        {
            AllParts.Add(Part.PartIndex);
        }
        if (!ApplyRetainedParts(AllParts))
        {
            TArray<int32> Retained;
            for (TConstSetBitIterator<> Part(PreviouslyAlive); Part; ++Part)
            {
                Retained.Add(Part.GetIndex());
            }
            ApplyRetainedParts(Retained);
            OutError = TEXT("Could not rebuild the docked ship.");
            return false;
        }
        Graph = MoveTemp(RestoredGraph);
        Connectivity.DirtyAll();
        bOwnedPartsConnected = true;
        SetActorTransform(Dock, false, nullptr, ETeleportType::TeleportPhysics);
        SpawnRepairBots(&PreviouslyAlive);
        for (auto& Fragment : SpawnedFragments)
        {
            if (ABTBFragment* LiveFragment = Fragment.Get())
            {
                UBTBDebrisDissolve::Retire(*LiveFragment);
            }
        }
        SpawnedFragments.Reset();
    }
    SetActorTransform(Dock, false, nullptr, ETeleportType::TeleportPhysics);
    Damage.Reset();
    ContactResolver.Reset();
    OutError.Reset();
    return true;
}

bool ABTBVehicle::FractureDestroyedParts()
{
    if (!bEnableFracture || !bInitialized || !Hull)
    {
        return false;
    }
    if (Damage.GetNewlyDestroyed().IsEmpty())
    {
        return false;
    }
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_FractureCommit);
    TArray<int32, TInlineAllocator<8>> Destroyed;
    for (const int32 PartIndex : Damage.GetNewlyDestroyed())
    {
        if (IsPartAlive(PartIndex))
        {
            Destroyed.Add(PartIndex);
        }
    }
    if (Destroyed.IsEmpty())
    {
        Damage.ClearNewlyDestroyed();
        return false;
    }

    // Roll against the still-owned parts before rebuilding hulls. Separation does not change durability.
    TBitArray<> Disconnected(false, Body.Parts.Num());
    bool bDisconnected = false;
    for (const int32 SourceIndex : Destroyed)
    {
        const auto& Explosion = Body.Parts[SourceIndex].Explosion;
        const FVector Origin = Design.Parts[SourceIndex].LocalTransform.GetLocation();
        if (!Explosion.bEnabled || Explosion.RadiusCm <= 0.0f || Explosion.DisconnectProbability <= 0.0f)
        {
            continue;
        }
        for (TConstSetBitIterator<> Part(bPartAlive); Part; ++Part)
        {
            const int32 Index = Part.GetIndex();
            if (!Disconnected[Index] && !Damage.IsDestroyed(Index) && !Graph.GetNeighbors(Index).IsEmpty() &&
                BTB::Combat::ShouldSeparatePart(Explosion,
                    FVector::DistSquared(Origin, Design.Parts[Index].LocalTransform.GetLocation()),
                    [] { return FMath::FRand(); }))
            {
                Disconnected[Index] = true;
                bDisconnected = true;
            }
        }
    }
    BTB::Design::FBlockGraph CutGraph;
    if (bDisconnected)
    {
        CutGraph = Graph;
        CutGraph.DisconnectParts(Disconnected);
        // Explosions can remove cross-cell edges at either endpoint.
        Connectivity.DirtyAll();
    }

    for (int32 Index : Destroyed)
    {
        Connectivity.Dirty(Index);
    }
    BTB::Assembly::FFracturePlan Plan;
    FString Error;
    {
        TRACE_CPUPROFILER_EVENT_SCOPE(BTB_FracturePlan);
        const double StartPlan = FPlatformTime::Seconds();
        if (!BTB::Assembly::FFracturePlan::Plan(Body, bDisconnected ? CutGraph : Graph, Destroyed, Plan, Error,
            &bPartAlive, bOwnedPartsConnected && !bDisconnected, &Connectivity))
        {
            UE_LOG(LogTemp, Error, TEXT("BTBVehicle fracture plan failed: %s"), *Error);
            return false;
        }
        LastFractureMs = (FPlatformTime::Seconds() - StartPlan) * 1000;
    }

    const FTransform SourcePose = GetActorTransform();
    const bool bWasSimulating = Hull->IsSimulatingPhysics();
    const FVector LinearVelocity = bWasSimulating ? Hull->GetPhysicsLinearVelocity() : FVector::ZeroVector;
    const FVector AngularVelocity = bWasSimulating ? Hull->GetPhysicsAngularVelocityInRadians() : FVector::ZeroVector;
    const FVector WorldCenterOfMass = Hull->GetCenterOfMass();

    for (const auto& Fragment : Plan.Fragments)
    {
        for (int32 I : Fragment.PartIndices)
        {
            Connectivity.Dirty(I);
        }
    }
    if (!ApplyRetainedParts(Plan.RetainedPartIndices))
    {
        Connectivity.DirtyAll();
        return false;
    }
    if (bDisconnected)
    {
        Graph = MoveTemp(CutGraph);
    }
    Damage.ClearNewlyDestroyed();
    bOwnedPartsConnected = true;

    for (const auto& Bot : RepairBots)
    {
        if (Bot.IsValid() && !IsBotBayAlive(Bot->GetBayIndex()))
        {
            Bot->Destroy();
        }
    }

    for (const int32 PartIndex : Destroyed)
    {
        const auto& Part = Design.Parts[PartIndex];
        if (auto* Vfx = GetWorld()->GetSubsystem<UBTBWorldVfx>())
        {
            const FTransform Pose = Part.LocalTransform * SourcePose;
            const auto& Explosion = Body.Parts[PartIndex].Explosion;
            Vfx->BreakBlock(*this, Pose, BTB::Assembly::VelocityAtPoint(LinearVelocity, AngularVelocity,
                Pose.GetLocation(), WorldCenterOfMass), PartColors[PartIndex], Part.MaterialId,
                PartIndex != Body.CockpitPartIndex && !(Explosion.bEnabled && Explosion.RadiusCm > 0));
        }
        OnPartDestroyed.Broadcast(PartIndex, Part.ResourcePath,
            SourcePose.TransformPosition(Part.LocalTransform.GetLocation()));
    }

    {
        TRACE_CPUPROFILER_EVENT_SCOPE(BTB_FractureSpawnFragments);
        LastSplitBoxes.Reset();
        for (const BTB::Assembly::FFragmentPlan& Fragment : Plan.Fragments)
        {
#if ENABLE_DRAW_DEBUG
            for (int32 I : Fragment.PartIndices)
            {
                if (LastSplitBoxes.Num() >= 512) break;
                const auto& Box = Body.Parts[I].Box;
                LastSplitBoxes.Add(FBox(-Box.SizeCm * 0.5, Box.SizeCm * 0.5).TransformBy(
                    FTransform(Box.Rotation, Box.CenterCm) * SourcePose));
            }
#endif
            SpawnDetachedFragment(Fragment.PartIndices, SourcePose, LinearVelocity, AngularVelocity, WorldCenterOfMass);
        }
    }

    for (const int32 SourceIndex : Destroyed)
    {
        const auto& Explosion = Body.Parts[SourceIndex].Explosion;
        if (Explosion.bEnabled && Explosion.RadiusCm > 0.0f)
        {
            LastBurstCenter = SourcePose.TransformPosition(Design.Parts[SourceIndex].LocalTransform.GetLocation());
            LastBurstRadius = Explosion.RadiusCm;
            BTB::Gameplay::ApplyEnvironmentBlast(*this,
                SourcePose.TransformPosition(Design.Parts[SourceIndex].LocalTransform.GetLocation()),
                Explosion.RadiusCm, Explosion.TerrainEnergy, SourceIndex != Body.CockpitPartIndex, &Explosion);
        }
    }

    // Resolve every terrain edit and register all split hulls before the impulse queries.
    for (const int32 SourceIndex : Destroyed)
    {
        const auto& Explosion = Body.Parts[SourceIndex].Explosion;
        if (Explosion.bEnabled)
        {
            ApplyPartExplosionImpulse(SourcePose.TransformPosition(
                Design.Parts[SourceIndex].LocalTransform.GetLocation()), Explosion);
        }
    }

    return true;
}

void ABTBVehicle::ApplyPartExplosionImpulse(const FVector& Origin, const BTB::Design::FDesignExplosionDefinition& Explosion)
{
    if (Explosion.ImpulseNs <= 0.0f || Explosion.RadiusCm <= 0.0f)
    {
        return;
    }

    // Build.unity overrides the shared defaults. Convert N·s and m/s to Chaos units.
    constexpr double ImpulseScale = 0.75 * ForceUnitsPerNewton;
    constexpr double MaxSpeedChangeCmPerSec = 5000.0;
    constexpr double CollisionProtectionSeconds = 1.0;
    constexpr double UpwardBias = 1.2;
    TArray<FOverlapResult> Overlaps;
    GetWorld()->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity,
        FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects),
        FCollisionShape::MakeSphere(Explosion.RadiusCm));

    TSet<UPrimitiveComponent*> Processed;
    for (const FOverlapResult& Overlap : Overlaps)
    {
        UPrimitiveComponent* Component = Overlap.GetComponent();
        if (!Component || !Component->IsSimulatingPhysics() || Processed.Contains(Component))
        {
            continue;
        }
        Processed.Add(Component);

        const FVector CenterOfMass = Component->GetCenterOfMass();
        FVector ForcePoint = CenterOfMass;
        double DistanceSquared = FVector::DistSquared(Origin, ForcePoint);
        if (const UBTBHullBody* TargetHull = Cast<UBTBHullBody>(Component))
        {
            // The compound hull can overlap even when its centre lies outside the sphere.
            const FTransform& HullPose = TargetHull->GetComponentTransform();
            const FVector LocalOrigin = HullPose.InverseTransformPosition(Origin);
            for (const int32 Index : TargetHull->GetActivePartIndices())
            {
                const auto& Box = TargetHull->GetAssembly().Parts[Index].Box;
                const FVector HalfExtent = Box.SizeCm * 0.5;
                const FVector LocalPoint = Box.Rotation.UnrotateVector(LocalOrigin - Box.CenterCm);
                const FVector Clamped = LocalPoint.BoundToBox(-HalfExtent, HalfExtent);
                const FVector Candidate = HullPose.TransformPosition(Box.CenterCm + Box.Rotation.RotateVector(Clamped));
                const double CandidateDistanceSquared = FVector::DistSquared(Origin, Candidate);
                if (CandidateDistanceSquared < DistanceSquared)
                {
                    DistanceSquared = CandidateDistanceSquared;
                    ForcePoint = Candidate;
                }
            }
        }
        else
        {
            FVector Candidate = Origin;
            const float Distance = Component->GetClosestPointOnCollision(Origin, Candidate);
            if (Distance >= 0.0f && FMath::Square(Distance) < DistanceSquared)
            {
                DistanceSquared = FMath::Square(Distance);
                ForcePoint = Candidate;
            }
        }
        const double Falloff = 1.0 - FMath::Sqrt(DistanceSquared) / Explosion.RadiusCm;
        if (Falloff <= 0.0)
        {
            continue;
        }

        FVector Radial = (ForcePoint - Origin).GetSafeNormal();
        if (Radial.IsNearlyZero())
        {
            Radial = (CenterOfMass - Origin).GetSafeNormal();
        }
        if (Radial.IsNearlyZero())
        {
            Radial = FVector::UpVector;
        }
        const double Magnitude = FMath::Min(Explosion.ImpulseNs * ImpulseScale * Falloff,
            Component->GetMass() * MaxSpeedChangeCmPerSec);
        if (ABTBVehicle* TargetVehicle = Cast<ABTBVehicle>(Component->GetOwner()))
        {
            TargetVehicle->Damage.ProtectFromExplosion(GetWorld()->GetTimeSeconds() + CollisionProtectionSeconds);
        }
        Component->AddImpulseAtLocation((Radial + FVector::UpVector * UpwardBias).GetSafeNormal() * Magnitude, ForcePoint);
    }
}

void ABTBVehicle::SpawnDetachedFragment(TConstArrayView<int32> PartIndices, const FTransform& SourcePose,
    const FVector& LinearVelocity, const FVector& AngularVelocity, const FVector& WorldCenterOfMass)
{
    FString Error;
    BTB::Assembly::FShipBody FragmentBody;
    if (!BTB::Assembly::FShipBody::Subset(Body, PartIndices, FragmentBody, Error))
    {
        UE_LOG(LogTemp, Error, TEXT("BTBVehicle fragment body failed: %s"), *Error);
        return;
    }
    FActorSpawnParameters Params;
    Params.OverrideLevel = GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ABTBFragment* Spawned = GetWorld()->SpawnActor<ABTBFragment>(ABTBFragment::StaticClass(), SourcePose, Params);
    if (!Spawned)
    {
        return;
    }
    if (!Spawned->InitializeFragment(FragmentBody, SourcePose, LinearVelocity, AngularVelocity,
        WorldCenterOfMass, *VisualParts, PartIndices, PartColors, Design.Parts, PartMeshes, Error))
    {
        UE_LOG(LogTemp, Error, TEXT("BTBVehicle fragment initialization failed: %s"), *Error);
        Spawned->Destroy();
        return;
    }
    Spawned->SetLifeSpan(FragmentLifeSeconds);
    SpawnedFragments.RemoveAll([](const auto& Entry) { return !Entry.IsValid(); });
    SpawnedFragments.Add(Spawned);
    OnFragmentSpawned.Broadcast(*Spawned, PartIndices, Design);
}

void ABTBVehicle::ReleaseDestroyedHull()
{
    EmitCockpitBurstIfDestroyed();
    if (bDestroyedHullReleased || !bEnableFracture || !bInitialized || !Hull || !IsCockpitDestroyed())
    {
        return;
    }

    bDestroyedHullReleased = true;
    // Match resolution may precede this vehicle's pre-physics tick. Commit lethal damage before removing it.
    FractureDestroyedParts();
    TArray<int32, TInlineAllocator<128>> WreckParts;
    for (TConstSetBitIterator<> Part(bPartAlive); Part; ++Part)
    {
        WreckParts.Add(Part.GetIndex());
    }
    if (!WreckParts.IsEmpty())
    {
        const bool bSimulating = Hull->IsSimulatingPhysics();
        SpawnDetachedFragment(WreckParts, GetActorTransform(),
            bSimulating ? Hull->GetPhysicsLinearVelocity() : FVector::ZeroVector,
            bSimulating ? Hull->GetPhysicsAngularVelocityInRadians() : FVector::ZeroVector, Hull->GetCenterOfMass());
    }
}

void ABTBVehicle::SetCameraYaw(float Degrees, float PitchDegrees)
{
    CameraBoom->SetWorldRotation(FRotator(PitchDegrees, Degrees, 0.0f));
}

FRotator ABTBVehicle::GetCameraOrbitRotation() const
{
    return CameraBoom->GetComponentRotation();
}

void ABTBVehicle::SetCameraOrbit(float YawDegrees, float PitchDegrees, float DistanceCm)
{
    CameraBoom->bDoCollisionTest = true;
    CameraBoom->TargetArmLength = DistanceCm;
    CameraBoom->SetWorldRotation(FRotator(PitchDegrees, YawDegrees, 0.0f));
}

float ABTBVehicle::GetHullMassKg() const
{
    // An inactive hull keeps its assembled mass but cannot answer a Chaos mass query.
    return Hull->IsSimulatingPhysics() ? Hull->GetMass() : Body.MassKg;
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
    Input.bHoverRequested = bHoverRequested && !HoverThrusters.IsEmpty() &&
        !bHangarGuidance && Hull->IsSimulatingPhysics();
    Input.bGuidedLiftRequested = bHangarGuidance && Hull->IsGravityEnabled();
    Input.GuidedLiftFraction = HangarLiftFraction;
    Input.ManualLift = bLiftUp ? 1 : (bLiftDown ? -1 : 0);
    if (bLiftWasHeld && Input.ManualLift == 0 && Input.bHoverRequested)
    {
        TargetHeightCm = static_cast<float>(Location.Z);
    }
    bLiftWasHeld = Input.bHoverRequested && Input.ManualLift != 0;
    Input.HeightErrorCm = TargetHeightCm - static_cast<float>(Location.Z);
    Input.MassKg = GetHullMassKg();
    Input.GravityMagnitudeCmPerSecSquared = FMath::Abs(GetWorld()->GetGravityZ());
    Input.LocalCenterOfMassCm = Hull->GetComponentTransform().InverseTransformPosition(Hull->GetCenterOfMass());
    Input.WorldRotation = Hull->GetComponentQuat();
    Input.WorldAngularVelocityRadPerSec = Hull->GetPhysicsAngularVelocityInRadians();
    const auto States = Sim->GetPowerStates(Unit);
    const bool bWingControlPowered = WingControllerNode != INDEX_NONE &&
        States.IsValidIndex(WingControllerNode) && States[WingControllerNode].bWorking;
    const FVector LocalVelocity = Hull->GetComponentTransform().InverseTransformVectorNoScale(
        Hull->GetPhysicsLinearVelocity());
    const bool bHasRollAuthority = LocalVelocity.X >= 500.0f;
    Input.RollInput = bWingControlPowered && bHasRollAuthority && !WingMounts.IsEmpty()
        ? InputFrame.GetRollAxis() : 0.0f;
    Input.Activation.SpeedCmPerSec = Hull->GetPhysicsLinearVelocity().Size();
    Input.Activation.bHasPendingOrders = bHangarGuidance || Input.bHoverRequested ||
        ReferenceVelocityCmPerSec.SizeSquared() > 1.0f;
    Sim->SubmitInput(Unit, Input);
}

void ABTBVehicle::StepPropulsion(UBTBSimulationSubsystem& Sim, float ElapsedSimSeconds)
{
    using BTB::Flight::EThrusterKind;
    const bool bCanApplyThrust = Hull->IsSimulatingPhysics() && !IsCockpitDestroyed();
    if (!bCanApplyThrust)
    {
        Propulsion.Reset();
        PropulsionCommand = {};
        for (FPropulsionMount& Mount : PropulsionMounts)
        {
            Mount.CurrentForceKgCmPerSec2 = 0.0f;
            Sim.SetLoadRequested(Unit, Mount.PowerNodeIndex, false);
        }
        return;
    }

    const auto States = Sim.GetPowerStates(Unit);
    const FQuat HullRotation = Hull->GetComponentQuat();
    // Capacity is evaluated for the heading the controller asks about, so build the sources from the live nodes.
    TArray<BTB::Flight::FThrustSource> Sources;
    Sources.Reserve(PropulsionMounts.Num());
    for (FPropulsionMount& Mount : PropulsionMounts)
    {
        BTB::Flight::FThrustSource& Source = Sources.AddDefaulted_GetRef();
        Source.Kind = Mount.Kind;
        Source.ThrustAxis = HullRotation.RotateVector(Mount.LocalForward);
        Source.NozzleAxis = Source.ThrustAxis;
        Source.MaxThrust = Mount.MaxForceKgCmPerSec2;
        Source.PowerSupplyEfficiency = States.IsValidIndex(Mount.PowerNodeIndex) &&
            PowerNodes.IsValidIndex(Mount.PowerNodeIndex) && PowerNodes[Mount.PowerNodeIndex].bEnabled
            ? States[Mount.PowerNodeIndex].SupplyEfficiency
            : 0.0f;
        Source.bAlignsToDirection = Mount.Kind == EThrusterKind::Universal;
    }
    PropulsionCommand = Propulsion.Evaluate(Hull->GetPhysicsLinearVelocity(), ReferenceVelocityCmPerSec,
        Hull->GetForwardVector(), bBrakeRequested, BrakingAccelerationCmPerSecSquared, ThrottleResponsePerSecond,
        ElapsedSimSeconds, Hull->GetLinearDamping(),
        [&Sources, this](const FVector& Direction)
        {
            return BTB::Flight::FThrustModel::AvailableAcceleration(Sources, Direction, GetHullMassKg());
        }, PropulsionSteering);

    const FVector LocalTarget = HullRotation.UnrotateVector(PropulsionCommand.Direction);
    for (int32 Index = 0; Index < PropulsionMounts.Num(); ++Index)
    {
        auto& Mount = PropulsionMounts[Index];
        const auto& Source = Sources[Index];
        const bool bMain = Source.Kind == EThrusterKind::Main;
        const bool bAligned = bMain || StepUniversalNozzle(Mount, LocalTarget,
            HullRotation.UnrotateVector(FVector::UpVector), ElapsedSimSeconds);
        // The fixed main thruster projects input once here; the budget projects its resulting force again.
        const double Alignment = bMain ? FMath::Max(0.0, FVector::DotProduct(Source.ThrustAxis,
            PropulsionCommand.Direction)) : 1.0;
        const float RequestedForce = !LocalTarget.IsNearlyZero() ?
            PropulsionCommand.Throttle * Alignment * Source.MaxThrust : 0.0f;
        const bool bRequested = RequestedForce > 0.0f;
        // Supply/alignment gate only the target. Residual force keeps acting along the turning nozzle,
        // including after release or power loss; never reset the committed force during ordinary control.
        const bool bPowered = Sim.SetLoadRequested(Unit, Mount.PowerNodeIndex, bRequested) &&
            States.IsValidIndex(Mount.PowerNodeIndex) && States[Mount.PowerNodeIndex].bWorking;
        const float TargetForce = bPowered && bAligned ? BTB::Flight::ScaleThrustByPower(RequestedForce,
            Source.PowerSupplyEfficiency, Source.MaxThrust) : 0.0f;
        Mount.CurrentForceKgCmPerSec2 = BTB::Flight::StepThrustRateLimit(Mount.CurrentForceKgCmPerSec2,
            TargetForce, Mount.MaxForceChangePerSecond, ElapsedSimSeconds);
        ApplyThrusterForce(HullRotation.RotateVector(Mount.LocalForceAxis) * Mount.CurrentForceKgCmPerSec2,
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
    FlushPendingContactDamage();
    EmitCockpitBurstIfDestroyed();
    // Publish one batch before Chaos advances. Weapon lethals share the collision damage queue.
    if (bEnableFracture)
    {
        FractureDestroyedParts();
    }
    else
    {
        Damage.ClearNewlyDestroyed();
    }
    UpdateStatusLamps(DeltaSeconds);
    if (Unit.Slot == INDEX_NONE)
    {
        UpdateThrusterPresentation(DeltaSeconds);
        return;
    }
    UBTBSimulationSubsystem* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    if (!Sim)
    {
        return;
    }
    const uint64 Steps = Sim->GetStepCount();
    if (Steps > LastSimulationStep)
    {
        const uint64 ElapsedSteps = Steps - LastSimulationStep;
        LastSimulationStep = Steps;

        // Chaos consumes a force over the frame, so evaluate propulsion once even after catch-up.
        const float ElapsedSimSeconds = ElapsedSteps * UBTBSimulationSubsystem::FixedStepSeconds;
        if (bHangarGuidance && Hull->IsSimulatingPhysics() && !IsCockpitDestroyed())
        {
            StepHangarGuidance(*Sim, ElapsedSimSeconds);
        }
        else
        {
            StepPropulsion(*Sim, ElapsedSimSeconds);
        }
        StepWingAerodynamics(*Sim, ElapsedSimSeconds);
    }
    UpdateThrusterPresentation(DeltaSeconds);
    SubmitSimulationInput();
}

void ABTBVehicle::StepWingAerodynamics(UBTBSimulationSubsystem& Sim, float ElapsedSimSeconds)
{
    if (WingMounts.IsEmpty() || !Hull->IsSimulatingPhysics() || IsCockpitDestroyed())
    {
        return;
    }
    const bool bCanControl = WingControllerNode != INDEX_NONE;
    const auto States = Sim.GetPowerStates(Unit);
    const bool bControllerPowered = bCanControl && States.IsValidIndex(WingControllerNode) &&
        States[WingControllerNode].bWorking;
    const FVector LocalHullVelocity = Hull->GetComponentTransform().InverseTransformVectorNoScale(
        Hull->GetPhysicsLinearVelocity());
    const float RequestedRoll = LocalHullVelocity.X >= 500.0f ? InputFrame.GetRollAxis() : 0.0f;
    const float Roll = bControllerPowered ? RequestedRoll : 0.0f;
    if (bCanControl)
    {
        // Request power from the command itself; checking bWorking first would prevent a cold controller ever starting.
        const bool bNeedsActuation = RequestedRoll != 0.0f || WingMounts.ContainsByPredicate(
            [](const FWingMount& Wing) { return !FMath::IsNearlyZero(Wing.DeflectionRadians); });
        Sim.SetLoadRequested(Unit, WingControllerNode, bNeedsActuation);
    }

    const FTransform HullTransform = Hull->GetComponentTransform();
    const FVector HullVelocity = Hull->GetPhysicsLinearVelocity();
    const FVector WorldAngularVelocity = Hull->GetPhysicsAngularVelocityInRadians();
    const FVector LocalCenterOfMass = HullTransform.InverseTransformPosition(Hull->GetCenterOfMass());
    const float ResponseRadiansPerSecond = FMath::DegreesToRadians(WingControllerResponseDegreesPerSecond);
    for (FWingMount& Wing : WingMounts)
    {
        // Unpowered servos lock at the last angle.
        if (bControllerPowered)
        {
            const float MaxDeflection = FMath::DegreesToRadians(Wing.Definition.MaximumDeflectionDegrees);
            const FVector LocalArm = Wing.LocalPositionCm - LocalCenterOfMass;
            const float Target = BTB::Flight::FWingSurfaceControl::TargetDeflectionRadians(
                Roll, LocalArm.Y, MaxDeflection, bControllerPowered);
            Wing.DeflectionRadians = FMath::FInterpConstantTo(Wing.DeflectionRadians, Target,
                ElapsedSimSeconds, ResponseRadiansPerSecond * States[WingControllerNode].SupplyEfficiency);
        }
        UpdateWingSurfaceVisual(Wing.PartIndex, Wing.DeflectionRadians);

        const FVector LocalArm = Wing.LocalPositionCm - LocalCenterOfMass;
        const FVector LocalPointVelocity = HullTransform.InverseTransformVectorNoScale(HullVelocity) +
            FVector::CrossProduct(HullTransform.InverseTransformVectorNoScale(WorldAngularVelocity), LocalArm);
        BTB::Flight::FWingAerodynamicsInput Aero;
        Aero.LocalVelocityCmPerSec = Wing.LocalRotation.UnrotateVector(LocalPointVelocity);
        Aero.AreaM2 = Wing.Definition.AreaM2;
        Aero.LiftSlopePerRadian = Wing.Definition.LiftSlopePerRadian;
        Aero.IncidenceRadians = FMath::DegreesToRadians(Wing.Definition.IncidenceDegrees);
        Aero.MaximumLiftCoefficient = Wing.Definition.MaximumLiftCoefficient;
        Aero.DragCoefficient = Wing.Definition.DragCoefficient;
        Aero.StallAngleRadians = FMath::DegreesToRadians(Wing.Definition.StallAngleDegrees);
        Aero.DeflectionRadians = Wing.DeflectionRadians;
        const FVector LocalForce = BTB::Flight::FWingAerodynamics::Evaluate(Aero).LocalForceKgCmPerSecSquared;
        const FVector WorldForce = HullTransform.TransformVectorNoScale(Wing.LocalRotation.RotateVector(LocalForce));
        if (!WorldForce.IsNearlyZero())
        {
            Hull->AddForceAtLocation(WorldForce, HullTransform.TransformPositionNoScale(Wing.LocalPositionCm));
        }
    }
}
