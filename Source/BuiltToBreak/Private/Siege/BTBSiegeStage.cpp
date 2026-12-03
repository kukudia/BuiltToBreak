// Implements the siege stage: gray-box Meridian base, hangar deployment, wave spawning, attacker pursuit,
// timed return and defeat latching. The match/wave/hangar rules stay in BTBRuntime; this file is the world adapter.
#include "Siege/BTBSiegeStage.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Design/DesignStore.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/Paths.h"
#include "Sim/BTBVehicle.h"
#include "Sim/FleetPilot.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr int32 BaseCoreRadiusCm = 800;

FString ResolveProjectPath(const FString& Path)
{
    return FPaths::IsRelative(Path) ? FPaths::ProjectDir() / Path : Path;
}

// The four hangars of MeridianAirworks, expressed in Unity blueprint meters (x=width axis, z=depth axis).
// Slot order follows the source blueprint so deployment scans the heavy bays first.
struct FBayDefinition
{
    const TCHAR* Id;
    int32 WidthM;
    int32 HeightM;
    int32 DepthM;
    BTB::Siege::EHangarEntrance Entrance;
    float UnityXM;
    float UnityYM;
    float UnityZM;
};

const FBayDefinition BayDefinitions[] = {
    {TEXT("heavy-bay--1"), 22, 12, 32, BTB::Siege::EHangarEntrance::Front, -22.0f, 6.0f, 18.0f},
    {TEXT("lift-bay--1"), 14, 10, 18, BTB::Siege::EHangarEntrance::Roof, -22.0f, 5.0f, -19.0f},
    {TEXT("heavy-bay-1"), 22, 12, 32, BTB::Siege::EHangarEntrance::Front, 22.0f, 6.0f, 18.0f},
    {TEXT("lift-bay-1"), 14, 10, 18, BTB::Siege::EHangarEntrance::Roof, 22.0f, 5.0f, -19.0f},
};
}

ABTBSiegeStage::ABTBSiegeStage()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;

    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);

    CoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Core"));
    CoreMesh->SetupAttachment(Root);

    DefenderDesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    AttackerDesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    CatalogFile.FilePath = TEXT("Config/DesignParts.json");
}

void ABTBSiegeStage::BeginPlay()
{
    Super::BeginPlay();
}

double ABTBSiegeStage::NowSeconds() const
{
    return GetWorld() ? static_cast<double>(GetWorld()->GetTimeSeconds()) : 0.0;
}

void ABTBSiegeStage::MarkMilestone(const FString& Text)
{
    Milestones.Add(FString::Printf(TEXT("%.2f %s"), NowSeconds(), *Text));
    UE_LOG(LogTemp, Display, TEXT("BTBSiegeStage: %s"), *Text);
}

bool ABTBSiegeStage::InitializeStage(FString& OutError)
{
    if (bInitialized)
    {
        OutError = Status;
        return bInitializedOk;
    }
    bInitialized = true;

    BTB::Design::FDesignCatalog Catalog;
    if (!BTB::Design::FDesignStore::LoadCatalog(ResolveProjectPath(CatalogFile.FilePath), Catalog, OutError))
    {
        Status = OutError;
        return false;
    }

    BTB::Design::FDesignDocument DefenderDesign;
    if (!BTB::Design::FDesignStore::Load(ResolveProjectPath(DefenderDesignFile.FilePath), Catalog, DefenderDesign,
        OutError))
    {
        Status = OutError;
        return false;
    }

    if (!BTB::Assembly::FShipBody::Build(DefenderDesign, Catalog, DefenderBody, OutError))
    {
        Status = OutError;
        return false;
    }
    DefenderBounds = DefenderBody.BoundsCm;

    BTB::Siege::FSiegeMatchSettings MatchSettings;
    MatchSettings.InitialCoins = 3000;
    MatchSettings.FirstWaveSize = 2;
    MatchSettings.WaveGrowth = 1;
    MatchSettings.MaximumWaveSize = 48;
    MatchSettings.KillReward = 120;
    MatchSettings.CompletionReward = 350;
    MatchSettings.EliteEveryNWaves = 5;
    MatchSettings.EliteRewardMultiplier = 2;
    MatchSettings.SwarmEveryNWaves = 3;
    MatchSettings.SwarmSizeMultiplier = 2;
    Match = BTB::Siege::FSiegeMatch(MatchSettings);
    Match.EnableReturnSettlement();

    BTB::Siege::FWaveDirectorSettings WaveSettings;
    WaveSettings.WaveSpawnDelaySeconds = FMath::Max(0.1f, WaveSpawnDelaySeconds);
    WaveSettings.SpawnIntervalSeconds = FMath::Max(0.1f, SpawnIntervalSeconds);
    WaveSettings.MaximumActiveEnemies = 6;
    WaveSettings.AttackRadiusM = 130.0f;
    WaveSettings.SpawnSeed = 14741;
    WaveSettings.StrandedCockpitSeconds = 12.0f;
    WaveSettings.StalemateGraceSeconds = 5.0f;
    Waves = BTB::Siege::FWaveDirector(WaveSettings);

    BTB::Siege::FPhaseClockSettings ClockSettings;
    ClockSettings.BattleSeconds = 180.0f;
    ClockSettings.ReturnSeconds = 60.0f;
    ClockSettings.StalledSeconds = 15.0f;
    ClockSettings.SignificantMovementCm = 200.0f;
    Clock = BTB::Siege::FPhaseClock(ClockSettings);

    AttackerOptions.Reset();
    BTB::Siege::FSiegeShipOption Raider;
    Raider.DisplayName = TEXT("Raider");
    Raider.BlockCount = DefenderBody.Parts.Num();
    Raider.Price = 500;
    AttackerOptions.Add(Raider);

    CoreHealth = BaseMaxHealth;
    BuildBase();
    if (Bays.Num() == 0)
    {
        OutError = Status;
        return false;
    }
    StartedAt = NowSeconds();
    bInitializedOk = true;
    Status = TEXT("Siege stage ready.");
    MarkMilestone(TEXT("Stage initialized with four hangars"));
    return true;
}

void ABTBSiegeStage::BuildBase()
{
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Cube || !CoreMesh)
    {
        Status = TEXT("Missing the engine cube mesh for the gray-box base.");
        return;
    }

    CoreMesh->SetStaticMesh(Cube);
    CoreMesh->SetMobility(EComponentMobility::Movable);
    CoreMesh->SetRelativeLocation(FVector(0.0, 0.0, 400.0));
    CoreMesh->SetRelativeScale3D(FVector(8.0, 8.0, 8.0));
    CoreMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    CoreMesh->SetCollisionProfileName(TEXT("BlockAll"));

    Bays.Reset();
    for (const FBayDefinition& Definition : BayDefinitions)
    {
        BTB::Siege::FHangarPlacement Placement;
        Placement.Id = Definition.Id;
        Placement.Size.WidthM = Definition.WidthM;
        Placement.Size.HeightM = Definition.HeightM;
        Placement.Size.DepthM = Definition.DepthM;
        Placement.Entrance = Definition.Entrance;

        // Unity meters (x=width, y=height, z=depth) become UE design centimeters (X=depth, Y=width, Z=height).
        const FVector RelativeLocation(Definition.UnityZM * 100.0, Definition.UnityXM * 100.0,
            Definition.UnityYM * 100.0);

        FHangarBay& Bay = Bays.AddDefaulted_GetRef();
        Bay.Placement = Placement;
        Bay.WorldTransform = FTransform(GetActorTransform().GetRotation(),
            GetActorTransform().TransformPosition(RelativeLocation));

        // A thin pad marks the bay without hiding the hull or blocking the hover body.
        UStaticMeshComponent* Pad = NewObject<UStaticMeshComponent>(this);
        Pad->SetupAttachment(RootComponent);
        Pad->RegisterComponent();
        Pad->SetStaticMesh(Cube);
        Pad->SetMobility(EComponentMobility::Movable);
        Pad->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Pad->SetRelativeLocation(RelativeLocation + FVector(0.0, 0.0, -Definition.HeightM * 50.0 + 10.0));
        Pad->SetRelativeScale3D(FVector(Definition.DepthM, Definition.WidthM, 0.2));
        HangarMeshes.Add(Pad);
    }
}

int32 ABTBSiegeStage::GetDefenderPrice() const
{
    return DefenderBody.Parts.Num() * FMath::Max(1, DeploymentCoinsPerBlock);
}

bool ABTBSiegeStage::DeployDefender(int32 RequestedSlot, FString& OutError)
{
    if (!bInitializedOk)
    {
        OutError = TEXT("Siege stage is not initialized.");
        return false;
    }

    if (!Match.CanRefit())
    {
        OutError = TEXT("Deployment is only available between waves.");
        return false;
    }

    TArray<BTB::Siege::FDeploymentSlotState> Slots;
    for (const FHangarBay& Bay : Bays)
    {
        BTB::Siege::FDeploymentSlotState& Slot = Slots.AddDefaulted_GetRef();
        Slot.bOccupied = Bay.Defender != nullptr;
        Slot.bHasHangar = true;
        Slot.bOperational = Bay.bOperational;
        Slot.HangarSizeM = Bay.Placement.Size;
    }

    const int32 Slot = BTB::Siege::FindDeploymentSlot(Slots, DefenderBounds.GetSize(), RequestedSlot, OutError);
    if (Slot == INDEX_NONE)
    {
        return false;
    }

    const int64 Price = GetDefenderPrice();
    if (!Match.CanAfford(Price))
    {
        OutError = TEXT("Insufficient coins.");
        return false;
    }

    const FTransform Dock = BTB::Siege::GetHangarDockTransform(Bays[Slot].WorldTransform,
        Bays[Slot].Placement.Size, DefenderBounds);
    ABTBVehicle* Vehicle = SpawnShip(DefenderDesignFile.FilePath, Dock.GetLocation(), Dock.Rotator(), OutError);
    if (!Vehicle)
    {
        return false;
    }

    if (!Match.TrySpend(Price))
    {
        Vehicle->Destroy();
        OutError = TEXT("Insufficient coins.");
        return false;
    }

    Bays[Slot].Defender = Vehicle;
    MarkMilestone(FString::Printf(TEXT("Deployed defender in %s for %lld coins"), *Bays[Slot].Placement.Id, Price));
    OutError.Reset();
    return true;
}

bool ABTBSiegeStage::BeginWave(FString& OutError)
{
    if (!bInitializedOk)
    {
        OutError = TEXT("Siege stage is not initialized.");
        return false;
    }

    if (!IsBaseAlive())
    {
        OutError = TEXT("A surviving base is required to start a wave.");
        return false;
    }

    if (GetDeployedCount() == 0)
    {
        OutError = TEXT("Deploy at least one defender before starting a wave.");
        return false;
    }

    if (!Match.BeginNextWave())
    {
        OutError = TEXT("A wave can only start between waves.");
        return false;
    }

    Waves.BeginWave(NowSeconds(), Match.GetWave());
    Clock.BeginBattle(WaveSpawnDelaySeconds);
    bReturning = false;
    ReturnStartedAt = -1.0;
    AutoWaveAt = -1.0;
    Status = FString::Printf(TEXT("Wave %d in progress."), Match.GetWave());
    MarkMilestone(FString::Printf(TEXT("Wave %d begun"), Match.GetWave()));
    OutError.Reset();
    return true;
}

ABTBVehicle* ABTBSiegeStage::SpawnShip(const FString& DesignPath, const FVector& Location,
    const FRotator& Rotation, FString& OutError)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ABTBVehicle* Vehicle = GetWorld()->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), Location, Rotation, Params);
    if (!Vehicle)
    {
        OutError = TEXT("Could not spawn a siege vehicle.");
        return nullptr;
    }

    Vehicle->DesignFile.FilePath = DesignPath;
    Vehicle->PartCatalogFile.FilePath = CatalogFile.FilePath;
    Vehicle->bEnableFracture = false;
    Vehicle->SetHoverRequested(true);
    if (!Vehicle->InitializeVehicle(OutError))
    {
        Vehicle->Destroy();
        return nullptr;
    }

    return Vehicle;
}

bool ABTBSiegeStage::SpawnAttacker(const BTB::Siege::FAttackerSpawnRequest& Request)
{
    const double Angle = Request.AngleRad;
    const FVector Offset(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
    const FVector Location = GetActorLocation() + Offset * (Request.RadiusM * 100.0f) + FVector(0.0, 0.0, 1200.0);
    const FRotator Rotation = (-Offset).Rotation();

    FString Error;
    ABTBVehicle* Vehicle = SpawnShip(AttackerDesignFile.FilePath, Location, Rotation, Error);
    if (!Vehicle)
    {
        Status = Error;
        return false;
    }

    const FString Id = FString::Printf(TEXT("Raider-%d-%d"), Match.GetWave(), ++SpawnSerial);
    if (!Waves.RegisterSpawned(Id, TEXT("Raider"), true, Match))
    {
        // The match refused the quota or the active budget after the actor existed; keep the source order and
        // destroy the unit instead of leaving an unregistered attacker.
        Vehicle->Destroy();
        Status = TEXT("Attacker registration was refused by the match.");
        return false;
    }

    FSiegeAttacker& Attacker = Attackers.AddDefaulted_GetRef();
    Attacker.Id = Id;
    Attacker.Vehicle = Vehicle;
    Attacker.NextShotAt = NowSeconds();
    MarkMilestone(FString::Printf(TEXT("Spawned %s"), *Id));
    return true;
}

void ABTBSiegeStage::DestroyAttackerAt(int32 Index)
{
    if (!Attackers.IsValidIndex(Index))
    {
        return;
    }

    if (IsValid(Attackers[Index].Vehicle))
    {
        Attackers[Index].Vehicle->Destroy();
    }
    Attackers.RemoveAt(Index);
}

int32 ABTBSiegeStage::GetDeployedCount() const
{
    int32 Count = 0;
    for (const FHangarBay& Bay : Bays)
    {
        if (IsValid(Bay.Defender))
        {
            ++Count;
        }
    }
    return Count;
}

int32 ABTBSiegeStage::GetUsableHangarCount() const
{
    const FVector Size = DefenderBounds.GetSize();
    int32 Count = 0;
    for (const FHangarBay& Bay : Bays)
    {
        if (Bay.Defender == nullptr && Bay.bOperational && BTB::Siege::HangarFitsBlueprint(Bay.Placement.Size, Size))
        {
            ++Count;
        }
    }
    return Count;
}

int32 ABTBSiegeStage::GetAliveAttackerCount() const
{
    int32 Count = 0;
    for (const FSiegeAttacker& Attacker : Attackers)
    {
        if (IsValid(Attacker.Vehicle) && !Attacker.Vehicle->IsCockpitDestroyed())
        {
            ++Count;
        }
    }
    return Count;
}

void ABTBSiegeStage::BuildSnapshots(TArray<BTB::Siege::FAttackerSnapshot>& Out) const
{
    Out.Reset();
    for (const FSiegeAttacker& Attacker : Attackers)
    {
        BTB::Siege::FAttackerSnapshot& Snapshot = Out.AddDefaulted_GetRef();
        Snapshot.Id = Attacker.Id;
        Snapshot.UnitId = Attacker.Id;
        if (!IsValid(Attacker.Vehicle))
        {
            continue;
        }

        Snapshot.bDefeated = Attacker.Vehicle->IsCockpitDestroyed();
        Snapshot.bAlive = !Snapshot.bDefeated;
        Snapshot.bBareHull = Attacker.Vehicle->GetRetainedPartCount() <= 1;
        Snapshot.bCanAct = Snapshot.bAlive;
        Snapshot.PositionCm = Attacker.Vehicle->GetActorLocation();
    }
}

void ABTBSiegeStage::UpdateDefenderAI(float DeltaSeconds)
{
    // Defenders hold station in their bays; hover and power come from the simulation unit registered by the vehicle.
    for (const FHangarBay& Bay : Bays)
    {
        if (IsValid(Bay.Defender))
        {
            Bay.Defender->SetBrakeRequested(true);
        }
    }
}

void ABTBSiegeStage::UpdateAttackerAI(float DeltaSeconds)
{
    const double Now = NowSeconds();
    for (FSiegeAttacker& Attacker : Attackers)
    {
        ABTBVehicle* Vehicle = Attacker.Vehicle;
        if (!IsValid(Vehicle) || Vehicle->IsCockpitDestroyed())
        {
            continue;
        }

        const FVector Target = GetActorLocation() + FVector(0.0, 0.0, 400.0);
        const double DistanceCm = FVector::Dist2D(Vehicle->GetActorLocation(), Target);
        BTB::AI::FFleetUnitView View;
        View.LocationCm = Vehicle->GetActorLocation();
        View.TargetLocationCm = Target;
        View.PreferredRangeCm = 7000.0f;
        View.FireRangeCm = AttackerFireRangeCm;
        View.bTargetVisible = DistanceCm < AttackerFireRangeCm;
        View.TimeSeconds = static_cast<float>(Now);
        View.Slot = 0;
        const BTB::AI::FFleetCommand Command = BTB::AI::FFleetPilot::Evaluate(View);
        Vehicle->ApplyInputFrame(Command.Frame, Command.ViewYawDegrees);

        if (Now >= Attacker.NextShotAt && DistanceCm < AttackerFireRangeCm)
        {
            ApplyBaseDamage(BaseWeaponDamage);
            Attacker.NextShotAt = Now + FMath::Max(0.2f, BaseWeaponIntervalSeconds);
        }
    }
}

void ABTBSiegeStage::ResolveDefeat()
{
    if (Match.GetPhase() == BTB::Siege::EPhase::Defeat)
    {
        return;
    }

    Match.LoseBase();
    Waves.Stop();
    for (int32 Index = Attackers.Num() - 1; Index >= 0; --Index)
    {
        DestroyAttackerAt(Index);
    }
    bReturning = false;
    Status = TEXT("Base core destroyed.");
    MarkMilestone(TEXT("Defeat: base core destroyed"));
}

void ABTBSiegeStage::ApplyBaseDamage(float Amount)
{
    if (Amount <= 0.0f || CoreHealth <= 0.0f)
    {
        return;
    }

    CoreHealth = FMath::Max(0.0f, CoreHealth - Amount);
}

void ABTBSiegeStage::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bInitializedOk)
    {
        return;
    }

    if (CoreHealth <= 0.0f && Match.GetPhase() != BTB::Siege::EPhase::Defeat)
    {
        ResolveDefeat();
        return;
    }

    const double Now = NowSeconds();
    switch (Match.GetPhase())
    {
    case BTB::Siege::EPhase::Battle:
    {
        UpdateDefenderAI(DeltaSeconds);
        UpdateAttackerAI(DeltaSeconds);

        TArray<BTB::Siege::FAttackerSnapshot> Snapshots;
        BuildSnapshots(Snapshots);
        const BTB::Siege::FWaveFrame Frame = Waves.Tick(Now, Match, AttackerOptions, INDEX_NONE, true, Snapshots);
        for (const BTB::Siege::FAttackerSpawnRequest& Request : Frame.Spawns)
        {
            SpawnAttacker(Request);
        }

        for (const BTB::Siege::FAttackerResolution& Resolution : Frame.Resolutions)
        {
            const int32 Index = Attackers.IndexOfByPredicate([&Resolution](const FSiegeAttacker& Candidate)
            {
                return Candidate.Id == Resolution.Id;
            });
            if (Index != INDEX_NONE)
            {
                DestroyAttackerAt(Index);
            }
        }

        bool bAnyAllyCanAct = false;
        for (const FHangarBay& Bay : Bays)
        {
            if (IsValid(Bay.Defender) && !Bay.Defender->IsCockpitDestroyed())
            {
                bAnyAllyCanAct = true;
                break;
            }
        }
        Waves.CheckStalemate(Now, Match, Snapshots, bAnyAllyCanAct, 5.0f);

        if (Match.GetPhase() == BTB::Siege::EPhase::Battle)
        {
            TArray<BTB::Siege::FPhaseShip> Ships;
            for (const FHangarBay& Bay : Bays)
            {
                if (!IsValid(Bay.Defender))
                {
                    continue;
                }
                BTB::Siege::FPhaseShip& Ship = Ships.AddDefaulted_GetRef();
                Ship.Id = Ships.Num();
                Ship.bAlive = !Bay.Defender->IsCockpitDestroyed();
                Ship.bGuided = true;
                Ship.PositionCm = Bay.Defender->GetActorLocation();
            }

            TArray<BTB::Siege::FPhaseFailure> Failures;
            if (Clock.Tick(Match.GetPhase(), DeltaSeconds, Ships, Failures))
            {
                Status = TEXT("The battle deadline expired.");
                MarkMilestone(TEXT("Battle deadline expired"));
                ResolveDefeat();
            }
        }
        break;
    }
    case BTB::Siege::EPhase::Returning:
    {
        if (!bReturning)
        {
            bReturning = true;
            ReturnStartedAt = Now;
            Status = TEXT("Wave cleared; ships returning to their bays.");
            MarkMilestone(TEXT("Wave cleared: returning"));
        }
        if (Now - ReturnStartedAt >= ReturnSettleSeconds && Match.CompleteReturn())
        {
            ++ReturnSettlements;
            bReturning = false;
            AutoWaveAt = bAutoAdvanceWaves ? Now + AutoAdvanceSeconds : -1.0;
            Status = TEXT("Return settled; refit is available.");
            MarkMilestone(FString::Printf(TEXT("Return settled: %lld coins"), Match.GetCoins()));
        }
        break;
    }
    case BTB::Siege::EPhase::Intermission:
    {
        if (bAutoAdvanceWaves && AutoWaveAt >= 0.0 && Now >= AutoWaveAt)
        {
            AutoWaveAt = -1.0;
            FString Error;
            BeginWave(Error);
        }
        break;
    }
    default:
        break;
    }
}

int32 ABTBSiegeStage::DestroyAttackers()
{
    const double Now = NowSeconds();
    int32 Hits = 0;
    for (FSiegeAttacker& Attacker : Attackers)
    {
        if (IsValid(Attacker.Vehicle) && !Attacker.Vehicle->IsCockpitDestroyed())
        {
            if (Attacker.Vehicle->ApplyWeaponHit(Attacker.Vehicle->GetCockpitLocation(), 1.0e6f, Now))
            {
                ++Hits;
            }
        }
    }
    return Hits;
}

double ABTBSiegeStage::GetElapsedSeconds() const
{
    return NowSeconds() - StartedAt;
}
