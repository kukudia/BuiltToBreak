// Runs the match against the selected level’s authored base and hangars.
#include "Siege/BTBSiegeStage.h"
#include "VFX/BTBDebrisDissolve.h"
#include "Siege/BTBSiegeWaveProfile.h"

#include "Design/Parts/PartCatalog.h"
#include "Build/PartArt.h"
#include "Design/StructuralMaterials.h"
#include "Input/InputFrame.h"
#include "Design/BTBDesignPreview.h"

#include "BTBAudioSubsystem.h"
#include "Bots/BTBRepairBot.h"
#include "Build/BuildLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "VFX/BTBWorldVfx.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "EngineUtils.h"
#include "Salvage/BTBSalvageSession.h"
#include "Design/DesignStore.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/CargoPersistence.h"
#include "Sim/BTBVehicle.h"
#include "Sim/BTBSimulationSubsystem.h"
#include "Sim/FleetPilot.h"
#include "Siege/Hangars/BTBSiegeHangar.h"
#include "Siege/BTBSiegeIsland.h"
#include "Siege/DefenderTurretSearch.h"
#include "Siege/BaseDesign.h"
#include "Siege/BTBStructureActor.h"
#include "Siege/UI/BTBSiegeHUD.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBFragment.h"

namespace
{

UBTBAudioSubsystem* FindCombatAudio(const UWorld& World)
{
    UGameInstance* GameInstance = World.GetGameInstance();
    return GameInstance ? GameInstance->GetSubsystem<UBTBAudioSubsystem>() : nullptr;
}

FString ResolveSiegeProjectPath(const FString& Path)
{
    FString Relative = Path;
    FPaths::NormalizeFilename(Relative);
    if (!FPaths::IsRelative(Path) && FPaths::FileExists(Path))
    {
        return Path;
    }
    const int32 DocsIndex = Relative.Find(TEXT("Docs/"), ESearchCase::IgnoreCase);
    if (DocsIndex > 0)
    {
        Relative = Relative.Mid(DocsIndex);
    }
    else if (DocsIndex < 0 && !FPaths::IsRelative(Path))
    {
        return Path;
    }
    // Packaged monolithic builds can expose ProjectDir as a path relative to the launcher rather
    // than the staged project root. Probe the executable-relative roots before falling back.
    const TArray<FString> Candidates = {
        FPaths::ConvertRelativePathToFull(FString(FPlatformProcess::BaseDir()) / TEXT("../../") / Relative),
        FPaths::ConvertRelativePathToFull(FString(FPlatformProcess::BaseDir()) / TEXT("../../../") / Relative),
        FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Relative),
        FPaths::ConvertRelativePathToFull(Relative)
    };
    for (const FString& Candidate : Candidates)
    {
        if (FPaths::FileExists(Candidate))
        {
            return Candidate;
        }
    }
    // Packaged launchers can set ProjectDir relative to a working directory outside the staged
    // project. Walk up from the real executable directory until the fixture root appears.
    FString Probe = FPaths::ConvertRelativePathToFull(FPlatformProcess::BaseDir());
    for (int32 Depth = 0; Depth < 8; ++Depth)
    {
        const FString Candidate = Probe / Relative;
        if (FPaths::FileExists(Candidate))
        {
            return Candidate;
        }
        const FString Parent = FPaths::GetPath(Probe);
        if (Parent == Probe || Parent.IsEmpty())
        {
            break;
        }
        Probe = Parent;
    }
    return FPaths::ConvertRelativePathToFull(FString(FPlatformProcess::BaseDir()) / TEXT("../../") / Relative);
}

FString ResolveSiegeProjectDirectory(const FString& Path)
{
    FString Relative = Path;
    FPaths::NormalizeFilename(Relative);
    if (!FPaths::IsRelative(Path) && FPaths::DirectoryExists(Path))
    {
        return Path;
    }
    const int32 DocsIndex = Relative.Find(TEXT("Docs/"), ESearchCase::IgnoreCase);
    if (DocsIndex > 0)
    {
        Relative = Relative.Mid(DocsIndex);
    }
    else if (DocsIndex < 0 && !FPaths::IsRelative(Path))
    {
        return Path;
    }
    const TArray<FString> Candidates = {
        FPaths::ConvertRelativePathToFull(FString(FPlatformProcess::BaseDir()) / TEXT("../../") / Relative),
        FPaths::ConvertRelativePathToFull(FString(FPlatformProcess::BaseDir()) / TEXT("../../../") / Relative),
        FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Relative),
        FPaths::ConvertRelativePathToFull(Relative)
    };
    for (const FString& Candidate : Candidates)
    {
        if (FPaths::DirectoryExists(Candidate))
        {
            return Candidate;
        }
    }
    FString Probe = FPaths::ConvertRelativePathToFull(FPlatformProcess::BaseDir());
    for (int32 Depth = 0; Depth < 8; ++Depth)
    {
        const FString Candidate = Probe / Relative;
        if (FPaths::DirectoryExists(Candidate))
        {
            return Candidate;
        }
        const FString Parent = FPaths::GetPath(Probe);
        if (Parent == Probe || Parent.IsEmpty())
        {
            break;
        }
        Probe = Parent;
    }
    return FPaths::ConvertRelativePathToFull(FString(FPlatformProcess::BaseDir()) / TEXT("../../") / Relative);
}

// Structural material prices from the Unity BlockMaterials asset. Legacy modules
// without a material use the construction setting's 5 coins per cubic metre.
int32 BaseCoinsPerCell(const BTB::Design::FDesignPart& Part)
{
    FString Material;
    if (Part.SourceFields)
    {
        Part.SourceFields->TryGetStringField(TEXT("materialId"), Material);
    }
    if (Material == TEXT("metal")) return 8;
    if (Material == TEXT("wood")) return 3;
    if (Material == TEXT("glass")) return 6;
    return 5;
}

}

ABTBSiegeStage::ABTBSiegeStage()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;

    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);
    Salvage = CreateDefaultSubobject<UBTBSalvageSession>(TEXT("Salvage"));

    DefenderDesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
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

void ABTBSiegeStage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    DefenderFire.Reset();
    CancelHangarPreview();
    ClearWeather();
    if (auto* Ground = Island.Get())
    {
        Ground->Destroy();
    }
    if (auto* Camera = FreeSpectatorCamera.Get())
    {
        Camera->Destroy();
    }
    if (DeployedBase.IsValid())
    {
        DeployedBase->Destroy();
        for (const FHangarBay& Bay : Bays)
        {
            if (Bay.Hangar.IsValid())
            {
                Bay.Hangar->Destroy();
            }
        }
    }
    // Held debris belongs to this match; release it with the stage instead of leaving it in the level.
    for (const auto& Entry : SweepWrecks)
    {
        if (ABTBFragment* Fragment = Entry.Value.Fragment.Get())
        {
            Fragment->Destroy();
        }
    }
    SweepWrecks.Reset();
    Super::EndPlay(EndPlayReason);
}

void ABTBSiegeStage::ClearWeather()
{
    Weather.Clear();
    WeatherView.Clear();
}

void ABTBSiegeStage::CycleSpectatorTarget(APlayerController& Controller)
{
    CancelHangarPreview();
    if (PilotedShip.IsValid())
    {
        ReleasePilot(false);
        return;
    }
    HoldViewIfFocusLost();
    if (IsFreeSpectator())
    {
        ToggleFreeSpectator(Controller);
    }
    if (!SpectatorShip.IsValid() && Controller.GetViewTarget() && !Controller.GetViewTarget()->IsA<ABTBVehicle>())
    {
        SpectatorOverview = Controller.GetViewTarget();
    }
    TArray<ABTBVehicle*, TInlineAllocator<16>> Ships;
    for (const FHangarBay& Bay : Bays)
    {
        if (auto* Ship = Bay.Defender.Get(); Ship && !Ship->IsCockpitDestroyed())
        {
            Ships.Add(Ship);
        }
    }
    for (const FSiegeAttacker& Attacker : Attackers)
    {
        if (IsValid(Attacker.Vehicle) && !Attacker.Vehicle->IsCockpitDestroyed())
        {
            Ships.Add(Attacker.Vehicle);
        }
    }
    const int32 Next = Ships.IndexOfByKey(SpectatorShip.Get()) + 1;
    SpectatorShip = Ships.IsValidIndex(Next) ? Ships[Next] : nullptr;
    AActor* Target = SpectatorShip.IsValid() ? static_cast<AActor*>(SpectatorShip.Get()) : SpectatorOverview.Get();
    Controller.SetViewTarget(Target ? Target : this);
}

void ABTBSiegeStage::HoldViewIfFocusLost()
{
    if (SpectatorShip.IsExplicitlyNull() || (SpectatorShip.IsValid() && !SpectatorShip->IsCockpitDestroyed()))
    {
        return;
    }
    if (!IsFreeSpectator() && !HangarPreviewCamera.IsValid())
    {
        if (auto* Controller = GetWorld()->GetFirstPlayerController())
        {
            StartFreeCameraAtCurrentView(*Controller);
        }
    }
    SpectatorShip.Reset();
}

void ABTBSiegeStage::ToggleFreeSpectator(APlayerController& Controller)
{
    CancelHangarPreview();
    ReleasePilot(true);
    HoldViewIfFocusLost();
    if (auto* Camera = FreeSpectatorCamera.Get())
    {
        AActor* Target = SpectatorShip.IsValid() ? static_cast<AActor*>(SpectatorShip.Get()) : SpectatorOverview.Get();
        Controller.SetViewTarget(Target ? Target : this);
        Camera->Destroy();
        FreeSpectatorCamera.Reset();
        return;
    }

    AActor* PreviousTarget = Controller.GetViewTarget();
    if (!SpectatorShip.IsValid() && IsValid(PreviousTarget) && !PreviousTarget->IsA<ABTBVehicle>())
    {
        SpectatorOverview = PreviousTarget;
    }
    StartFreeCameraAtCurrentView(Controller);
}

bool ABTBSiegeStage::StartFreeCameraAtCurrentView(APlayerController& Controller)
{
    FVector Position;
    FRotator Rotation;
    // GetPlayerViewPoint uses the rendered camera cache, which survives destruction of the target.
    Controller.GetPlayerViewPoint(Position, Rotation);
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.OverrideLevel = GetLevel();
    if (auto* Camera = GetWorld()->SpawnActor<ACameraActor>(Position, Rotation, Params))
    {
        if (Controller.PlayerCameraManager)
        {
            Camera->GetCameraComponent()->SetFieldOfView(Controller.PlayerCameraManager->GetFOVAngle());
        }
        FreeSpectatorCamera = Camera;
        Controller.SetViewTarget(Camera);
        return true;
    }
    return false;
}

ABTBVehicle* ABTBSiegeStage::GetPilotedShip() const
{
    auto* Ship = PilotedShip.Get();
    return Ship && !Ship->IsCockpitDestroyed() && Match.GetPhase() == BTB::Siege::EPhase::Battle ? Ship : nullptr;
}

void ABTBSiegeStage::RegisterHullClick(APlayerController& Controller, ABTBVehicle* Ship, double RealTimeSeconds)
{
    (void)RealTimeSeconds;
    // Single-click control, matching the HUD buttons. Unity's 0.35 s double-click gesture is gone.
    if (!IsDefenderPilotable(Ship) || Ship == GetPilotedShip())
    {
        return;
    }
    CancelHangarPreview();
    ReleasePilot(true);
    if (IsFreeSpectator())
    {
        ToggleFreeSpectator(Controller);
    }
    if (AActor* Current = Controller.GetViewTarget(); Current && !Current->IsA<ABTBVehicle>())
    {
        SpectatorOverview = Current;
    }
    PilotedShip = Ship;
    SpectatorShip = Ship;
    Controller.SetViewTarget(Ship);
}

void ABTBSiegeStage::ReleasePilot(bool bKeepFocus)
{
    const bool bHadPilot = !PilotedShip.IsExplicitlyNull();
    if (auto* Ship = PilotedShip.Get(); Ship && !Ship->IsCockpitDestroyed())
    {
        // Clear held flight axes before AI or a hangar route resumes ownership.
        BTB::Input::FInputFrame Neutral;
        Neutral.SetButton(BTB::Input::EInputButton::Brake, true);
        Ship->ApplyInputFrame(Neutral, Ship->GetActorRotation().Yaw);
        Ship->SetHoverRequested(true);
        Ship->SetTargetHeightCm(Ship->GetActorLocation().Z);
    }
    if (bHadPilot && !bKeepFocus)
    {
        if (auto* Controller = GetWorld()->GetFirstPlayerController(); Controller && !IsFreeSpectator())
        {
            StartFreeCameraAtCurrentView(*Controller);
        }
        SpectatorShip.Reset();
    }
    PilotedShip.Reset();
    if (bHadPilot)
    {
        if (auto* Controller = GetWorld()->GetFirstPlayerController())
        {
            Controller->FlushPressedKeys();
        }
    }
}

const TCHAR* ABTBSiegeStage::GetSpectatorControlLabel() const
{
    const auto* Ship = SpectatorShip.Get();
    if (Ship && Ship == GetPilotedShip())
    {
        return TEXT("PILOT");
    }
    if (Ship && Bays.ContainsByPredicate([this, Ship](const FHangarBay& Bay)
        {
            return Bay.Defender.Get() == Ship &&
                ((Match.GetPhase() == BTB::Siege::EPhase::Battle && Bay.RouteLeg < 2) ||
                 (Match.GetPhase() == BTB::Siege::EPhase::Returning && !IsDefenderDocked(Bay)));
        }))
    {
        return TEXT("GUIDANCE");
    }
    return TEXT("AI");
}

void ABTBSiegeStage::MoveFreeSpectator(const FVector& LocalMove, const FVector2D& LookDelta, float DeltaSeconds)
{
    if (auto* Camera = FreeSpectatorCamera.Get())
    {
        FRotator Rotation = Camera->GetActorRotation();
        if (!LookDelta.IsNearlyZero())
        {
            // Preserve the inherited orientation until the player deliberately looks around.
            Rotation.Yaw = FMath::UnwindDegrees(Rotation.Yaw + LookDelta.X);
            Rotation.Pitch = FMath::Clamp(Rotation.Pitch + LookDelta.Y, -85.0, 85.0);
            Rotation.Roll = 0.0;
        }
        const FVector Move = FRotator(0.0, Rotation.Yaw, 0.0).RotateVector(LocalMove.GetClampedToMaxSize(1.0));
        Camera->SetActorLocationAndRotation(Camera->GetActorLocation() + Move * 4800.0 * DeltaSeconds, Rotation);
    }
}

FString ABTBSiegeStage::GetSpectatorShipName() const
{
    if (IsFreeSpectator())
    {
        return TEXT("FREE CAMERA");
    }
    const auto* Ship = GetSpectatorShip();
    if (!Ship)
    {
        return TEXT("OVERVIEW");
    }
    for (const FHangarBay& Bay : Bays)
    {
        if (Bay.Defender.Get() == Ship)
        {
            return FString::Printf(TEXT("ALLY  %s"), *DefenderOptions[Bay.DeployedDesignIndex].Name);
        }
    }
    for (const FSiegeAttacker& Attacker : Attackers)
    {
        if (Attacker.Vehicle == Ship)
        {
            return FString::Printf(TEXT("ENEMY  %s"), *Attacker.Id);
        }
    }
    return TEXT("OVERVIEW");
}

void ABTBSiegeStage::GatherNameplateTargets(TArray<FBTBNameplateTarget>& OutTargets) const
{
    OutTargets.Reset();
    const auto Phase = Match.GetPhase();
    if (Phase != BTB::Siege::EPhase::Battle && Phase != BTB::Siege::EPhase::Returning)
    {
        return;
    }
    for (const auto& Bay : Bays)
    {
        if (const auto* Ship = Bay.Defender.Get(); Ship && !Ship->IsCockpitDestroyed())
        {
            OutTargets.Add({Ship, DefenderOptions[Bay.DeployedDesignIndex].Name, true, false});
        }
    }
    for (const auto& Attacker : Attackers)
    {
        if (IsValid(Attacker.Vehicle) && !Attacker.Vehicle->IsCockpitDestroyed())
        {
            OutTargets.Add({Attacker.Vehicle, Attacker.Id, false, Match.IsEliteWave()});
        }
    }
}

void ABTBSiegeStage::GatherStructureNameplateTargets(TArray<FBTBStructureNameplateTarget>& OutTargets) const
{
    if (const auto* Base = DeployedBase.Get(); Base && Base->GetCoreHealth() > 0.0f)
    {
        OutTargets.Add({Base, BaseDisplayName, EBTBStructureMarker::Base});
    }
}

bool ABTBSiegeStage::TryGetServiceWaypoint(const ABTBVehicle& Ship, FVector& OutLocation) const
{
    const auto Phase = Match.GetPhase();
    if (Phase != BTB::Siege::EPhase::Battle && Phase != BTB::Siege::EPhase::Returning)
    {
        return false;
    }
    const bool bReturningToDock = Phase == BTB::Siege::EPhase::Returning;
    for (const auto& Bay : Bays)
    {
        if (Bay.Defender.Get() != &Ship)
        {
            continue;
        }
        if ((!bReturningToDock && Bay.RouteLeg == 2) || (bReturningToDock && IsDefenderDocked(Bay)))
        {
            return false;
        }
        OutLocation = GetServiceWaypoint(Bay, bReturningToDock);
        return true;
    }
    return false;
}

void ABTBSiegeStage::TickWeather(double Now)
{
    BTB::Weather::FWeatherFrame Frame = Weather.Tick(Now, GetBaseFocus());
    if (Frame.Tornado.IsSet() && Island.IsValid())
    {
        const BTB::Siege::FIslandBounds& Bounds = Island->GetPlayableBounds();
        Frame.Tornado->PathCenterCm = Bounds.CenterCm;
        Frame.Tornado->PathRadiusCm = FVector2D(
            FMath::Max(100.0f, Bounds.HalfCm.X - 4500.0f),
            FMath::Max(100.0f, Bounds.HalfCm.Y - 4500.0f));
    }
    WeatherView.Apply(*this, Weather, Frame);
    Match.SetWaveObjectivePending(Weather.HasEvent());
}

#if WITH_DEV_AUTOMATION_TESTS
void ABTBSiegeStage::ConfigureWeatherForTest(BTB::Weather::EWeatherEvent Event, float WarningSeconds,
    float DurationSeconds)
{
    ForcedNextWeather = Event;
    auto& Settings = Weather.GetMutableSettings();
    Settings.WarningSeconds = WarningSeconds;
    Settings.TornadoDurationSeconds = DurationSeconds;
    Settings.MeteorDurationSeconds = DurationSeconds;
}
#endif

bool ABTBSiegeStage::InitializeStage(FString& OutError)
{
    if (bInitialized)
    {
        OutError = Status;
        return bInitializedOk;
    }
    bInitialized = true;

    BTB::Design::FDesignCatalog Catalog;
    if (!BTB::Design::LoadPartCatalog(Catalog, OutError))
    {
        Status = OutError;
        return false;
    }

    BTB::Design::FDesignDocument DefenderDesign;
    if (!BTB::Design::FDesignStore::Load(ResolveSiegeProjectPath(DefenderDesignFile.FilePath), Catalog, DefenderDesign,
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

    const auto* WaveProfile = LoadObject<UBTBSiegeWaveProfile>(nullptr, UBTBSiegeWaveProfile::ObjectPath);
    if (!WaveProfile)
    {
        OutError = Status = TEXT("Missing Siege wave profile.");
        return false;
    }
    BTB::Siege::FSiegeMatchSettings MatchSettings;
    MatchSettings.InitialCoins = StartingCoins;
    MatchSettings.FirstWaveSize = WaveProfile->FirstWaveSize;
    MatchSettings.WaveGrowth = WaveProfile->WaveGrowth;
    MatchSettings.MaximumWaveSize = WaveProfile->MaximumWaveSize;
    MatchSettings.KillReward = WaveProfile->KillReward;
    MatchSettings.CompletionReward = WaveProfile->CompletionReward;
    MatchSettings.EliteEveryNWaves = WaveProfile->EliteEveryNWaves;
    MatchSettings.EliteRewardMultiplier = WaveProfile->EliteRewardMultiplier;
    MatchSettings.SwarmEveryNWaves = WaveProfile->SwarmEveryNWaves;
    MatchSettings.SwarmSizeMultiplier = WaveProfile->SwarmSizeMultiplier;
    Match = BTB::Siege::FSiegeMatch(MatchSettings);
    Match.EnableReturnSettlement();

    BTB::Siege::FWaveDirectorSettings WaveSettings;
    ActiveWaveSpawnDelay = FMath::Max(0.1f, WaveSpawnDelayOverride.Get(WaveProfile->FirstSpawnDelay));
    WaveSettings.WaveSpawnDelaySeconds = ActiveWaveSpawnDelay;
    WaveSettings.SpawnIntervalSeconds = FMath::Max(0.1f, SpawnIntervalOverride.Get(WaveProfile->SpawnInterval));
    WaveSettings.MaximumActiveEnemies = FMath::Clamp(WaveProfile->MaximumActiveEnemies, 1, 48);
    WaveSettings.AttackRadiusM = 130.0f;
    WaveSettings.SpawnSeed = WaveProfile->SpawnSeed;
    WaveSettings.StrandedCockpitSeconds = 12.0f;
    WaveSettings.StalemateGraceSeconds = 5.0f;
    Waves = BTB::Siege::FWaveDirector(WaveSettings);

    BTB::Siege::FPhaseClockSettings ClockSettings;
    ClockSettings.BattleSeconds = 180.0f;
    ClockSettings.ReturnSeconds = RecoveryTimeoutSeconds;
    ClockSettings.StalledSeconds = 15.0f;
    ClockSettings.SignificantMovementCm = 200.0f;
    Clock = BTB::Siege::FPhaseClock(ClockSettings);

    if (!LoadAttackerOptions(*WaveProfile, Catalog, OutError))
    {
        Status = OutError;
        return false;
    }

    CoreHealth = BaseMaxHealth;
    const bool bBaseReady = BaseDesignFile.FilePath.IsEmpty()
        ? ReadBaseLayout(Catalog, OutError) : DeployBaseDesign(Catalog, OutError);
    if (!bBaseReady)
    {
        Status = OutError;
        return false;
    }
    if (const ABTBStructureActor* Base = DeployedBase.Get())
    {
        const FBox BaseBounds = Base->GetComponentsBoundingBox(true);
        if (BaseBounds.IsValid)
        {
            AttackerCruiseHeightCm = FMath::Max(1400.0f, static_cast<float>(BaseBounds.Max.Z) + 1800.0f);
        }
    }
    StartedAt = NowSeconds();
    bInitializedOk = true;
    if (DefenderDisplayName.IsEmpty())
    {
        DefenderDisplayName = FPaths::GetCleanFilename(DefenderDesignFile.FilePath);
        DefenderDisplayName.RemoveFromEnd(TEXT(".design.json"));
    }
    LoadDefenderOptions(Catalog);
    Status = TEXT("Siege stage ready.");
    MarkMilestone(FString::Printf(TEXT("Loaded authored base and %d hangars"), Bays.Num()));
    return true;
}

FVector ABTBSiegeStage::GetBaseFocus() const
{
    if (const ABTBStructureActor* Base = DeployedBase.Get())
    {
        return Base->GetCoreComponent()->GetComponentLocation();
    }
    return CoreActor.IsValid() ? CoreActor->GetActorLocation() : GetActorLocation();
}

float ABTBSiegeStage::GetBaseHealth() const
{
    return DeployedBase.IsValid() ? DeployedBase->GetCoreHealth() : CoreHealth;
}

float ABTBSiegeStage::GetBaseMaxHealth() const
{
    return DeployedBase.IsValid() ? DeployedBase->GetCoreMaxHealth() : BaseMaxHealth;
}

int64 ABTBSiegeStage::GetBaseRepairQuote() const
{
    const ABTBStructureActor* Base = DeployedBase.Get();
    const int64 BaseQuote = Base && IsBaseAlive()
        ? Base->GetRepairQuote(BaseRepairCoinsPerHealth, BaseReplacementValue, BaseReferenceModuleCount) : 0;
    return BaseQuote;
}

bool ABTBSiegeStage::ApplySiegeImpact(const FHitResult& Hit, float Damage, const FVector& Impulse)
{
    if (AActor* HitActor = Hit.GetActor())
    {
        if (auto* Ship = Cast<ABTBVehicle>(HitActor))
        {
            Ship->ApplyTurretImpact(Hit.ImpactPoint, Damage, NowSeconds(), Impulse);
            return true;
        }
        if (auto* Base = Cast<ABTBStructureActor>(HitActor))
        {
            if (auto* Module = Base->ResolveModuleHit(Hit))
            {
                Base->ApplyModuleDamage(*Module, Damage);
            }
            return true;
        }
    }
    if (const ABTBSiegeIsland* Ground = Island.Get();
        Ground && Hit.GetActor() && Hit.GetActor()->GetOwner() == Ground)
    {
        const double Cell = Ground->GetCellSizeCm();
        DamageTerrainSphere(Hit.ImpactPoint - Hit.ImpactNormal * Cell * 0.1, Cell * 0.85, Damage);
        return true;
    }
    return false;
}

bool ABTBSiegeStage::NeedsGroundRepair() const
{
    return Island.IsValid() && Island->NeedsGroundRepair();
}

int32 ABTBSiegeStage::DamageTerrainSphere(const FVector& OriginCm, double RadiusCm, double Energy)
{
    if (auto* Ground = Island.Get())
    {
        TArray<FIntVector> Cells;
        const int32 Removed = Ground->DamageSphere(OriginCm, RadiusCm, Energy, &Cells);
        if (Removed > 0)
        {
            if (auto* Base = DeployedBase.Get())
            {
                Base->GroundRemoved(Cells);
            }
        }
        return Removed;
    }
    return 0;
}

void ABTBSiegeStage::DamageBaseSphere(const FVector& OriginCm, double RadiusCm, double Damage,
    const FDesignExplosionDefinition* Explosion)
{
    if (auto* Base = DeployedBase.Get())
    {
        Base->ApplyModuleBlast(OriginCm, RadiusCm, Damage, Explosion);
        if (Island.IsValid())
        {
            // Complete topology changes before the source applies its post-blast impulse.
            Base->RefreshSupport(*Island);
        }
        else
        {
            Base->RefreshSupport([](const FVector&) { return true; });
        }
    }
}

bool ABTBSiegeStage::RepairBase(FString& OutStatus)
{
    ABTBStructureActor* Base = DeployedBase.Get();
    if (!Base || !IsBaseAlive() || !Match.CanRefit())
    {
        OutStatus = TEXT("Base repair requires a surviving core and a break between waves.");
        return false;
    }
    const int64 Price = GetBaseRepairQuote();
    if (Price == 0 && !NeedsGroundRepair())
    {
        OutStatus = TEXT("The base does not need repairs.");
        return false;
    }
    if (!Match.CanAfford(Price))
    {
        OutStatus = FString::Printf(TEXT("Base repair needs %lld coins."), Price);
        return false;
    }
    if (Price > 0 && !Base->HasSpaceToRepair())
    {
        OutStatus = TEXT("Clear ships or wreckage from the damaged modules before repair.");
        return false;
    }
    if (Price > 0 && !Match.TrySpend(Price))
    {
        return false;
    }
    if (Price > 0)
    {
        Base->RestoreModules();
    }
    if (auto* Ground = Island.Get(); Ground && Ground->NeedsGroundRepair())
    {
        Ground->RepairGround();
    }
    UBTBAudioSubsystem::Notify(this, BTB::Audio::EBTBSfx::Repair);
    OutStatus = Price > 0 ? FString::Printf(TEXT("Base repaired for %lld coins."), Price)
        : TEXT("Foundation ground restored.");
    MarkMilestone(OutStatus);
    return true;
}

bool ABTBSiegeStage::DeployBaseDesign(const BTB::Design::FDesignCatalog& Catalog, FString& OutError)
{
    BTB::Design::FDesignDocument Design;
    TArray<BTB::Siege::FHangarPlacement> Hangars;
    if (!BTB::Design::FDesignStore::Load(ResolveSiegeProjectPath(BaseDesignFile.FilePath), Catalog, Design, OutError) ||
        !BTB::Siege::ValidateBaseDesign(Design, Catalog, Hangars, OutError))
    {
        return false;
    }

    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Mesh)
    {
        OutError = TEXT("The base module mesh is missing.");
        return false;
    }
    auto* ModuleMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/BTB/Maps/Materials/M_MeridianStructure.M_MeridianStructure"));
    auto* CoreMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/BTB/Maps/Materials/M_MeridianCore.M_MeridianCore"));
    auto* ShellMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/BTB/Maps/Materials/M_MeridianHangarShell.M_MeridianHangarShell"));
    auto* DoorMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/BTB/Maps/Materials/M_MeridianServiceDoors.M_MeridianServiceDoors"));

    // Spawn in the streamed arena's level so unloading the arena also owns cleanup.
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.OverrideLevel = GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ABTBStructureActor* Base = GetWorld()->SpawnActor<ABTBStructureActor>(ABTBStructureActor::StaticClass(),
        GetActorLocation(), GetActorRotation(), Params);
    if (!Base)
    {
        OutError = TEXT("The base could not be created.");
        return false;
    }
    Base->BeginBaseCollision();
    TArray<FHangarBay> NewBays;
    BTB::Design::FDesignDocument StructureDesign;
    // Preserve the arena's authored finishes at unchanged module placements. A new design
    // or relocated module uses its normal finish instead of inheriting a stale preview.
    TMultiMap<FIntVector, AStaticMeshActor*> PreviewModules;
    for (AActor* Actor : GetLevel()->Actors)
    {
        auto* Preview = Cast<AStaticMeshActor>(Actor);
        if (IsValid(Preview) &&
            Preview->Tags.ContainsByPredicate([](FName Tag) { return Tag.ToString().StartsWith(TEXT("Blocks/")); }))
        {
            PreviewModules.Add(FIntVector(FMath::RoundToInt(Preview->GetActorLocation().X),
                FMath::RoundToInt(Preview->GetActorLocation().Y), FMath::RoundToInt(Preview->GetActorLocation().Z)), Preview);
        }
    }
    const FTransform BasePose(GetActorQuat(), GetActorLocation());
    const auto& Foundation = Design.Foundation.GetValue();
    // The legacy JSON stores the lower corner relative to the Unity grid's (-2, -2) origin.
    const FBox Footprint = Foundation.GetLocalBoundsCm().TransformBy(BasePose);
    int64 ReplacementValue = 0;
    for (const BTB::Design::FDesignPart& Part : Design.Parts)
    {
        const auto* Placement = Hangars.FindByPredicate([&Part](const auto& Hangar)
        {
            return Hangar.Id.Equals(Part.Id, ESearchCase::CaseSensitive);
        });
        if (!Placement)
        {
            const auto* Definition = Catalog.FindByPredicate([&Part](const auto& Entry) { return Entry.Id == Part.TypeId; });
            const auto Properties = BTB::Design::ResolveStructuralProperties(*Definition, Part.MaterialId,
                Part.LocalTransform.GetScale3D(), BaseCoinsPerCell(Part));
            ReplacementValue += Properties.Coins;
            const bool bCore = Part.Id.Equals(Design.CorePartId, ESearchCase::CaseSensitive);
            UMaterialInterface* Finish = bCore ? CoreMaterial : ModuleMaterial;
            const FTransform WorldPose = Part.LocalTransform * BasePose;
            const FVector Point = WorldPose.GetLocation();
            const FIntVector Key(FMath::RoundToInt(Point.X), FMath::RoundToInt(Point.Y), FMath::RoundToInt(Point.Z));
            if (!bCore)
            {
                for (auto It = PreviewModules.CreateConstKeyIterator(Key); It; ++It)
                {
                    if (It.Value()->GetActorTransform().Equals(WorldPose, 0.01))
                    {
                        Finish = It.Value()->GetStaticMeshComponent()->GetMaterial(0);
                        break;
                    }
                }
            }
            if (auto* Surface = BTB::PartArt::LoadStructuralSurface(Part.MaterialId))
            {
                Finish = Surface;
            }
            Base->AddDesignModule(Part, *Definition, Properties.Durability, bCore, *Mesh, Finish);
            StructureDesign.Parts.Add(Part);
            continue;
        }
        ReplacementValue += BTB::Siege::HangarShellCost(*Placement);
        const FTransform Pose = FTransform(Part.LocalTransform.GetRotation(), Part.LocalTransform.GetLocation()) * BasePose;
        Params.bDeferConstruction = true;
        auto* Hangar = GetWorld()->SpawnActor<ABTBSiegeHangar>(ABTBSiegeHangar::StaticClass(), Pose, Params);
        if (!Hangar)
        {
            for (const FHangarBay& Bay : NewBays)
            {
                Bay.Hangar->Destroy();
            }
            Base->Destroy();
            OutError = TEXT("A base hangar could not be created.");
            return false;
        }
        Hangar->BayId = Placement->Id;
        Hangar->Slot = NewBays.Num();
        Hangar->SizeMetres = Placement->Size.ToDesignGrid();
        Hangar->bRoofEntrance = Placement->Entrance == BTB::Siege::EHangarEntrance::Roof;
        Hangar->FinishSpawning(Pose);
        TInlineComponentArray<UStaticMeshComponent*> Panels(Hangar);
        for (UStaticMeshComponent* Panel : Panels)
        {
            Panel->SetMaterial(0, Panel->GetName().EndsWith(TEXT("Door")) ? DoorMaterial : ShellMaterial);
        }
        Hangar->ApplyRoofFinish();
        if (!Hangar->AppendShellModules(*Base, StructureDesign, Catalog, OutError))
        {
            Hangar->Destroy();
            for (const auto& Previous : NewBays)
            {
                Previous.Hangar->Destroy();
            }
            Base->Destroy();
            return false;
        }
        FHangarBay& Bay = NewBays.AddDefaulted_GetRef();
        Bay.Placement = Hangar->GetPlacement();
        Bay.Hangar = Hangar;
    }

    Params.bDeferConstruction = false;
    auto* Ground = GetWorld()->SpawnActor<ABTBSiegeIsland>(Footprint.GetCenter(), FRotator::ZeroRotator, Params);
    auto* TerrainMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/BTB/World/Outpost/Materials/M_OutpostTerrain.M_OutpostTerrain"));
    const bool bGroundBuilt = Ground && Ground->Initialize(Footprint, IslandSeed, IslandMinimumWidthCm,
        IslandEdgeMarginCm, IslandCellSizeCm, IslandDepthCm, TerrainMaterial, IslandVoidDistanceCm);
    if (!bGroundBuilt || !Base->ConfigureSupport(StructureDesign, Catalog, *Ground, OutError) ||
        !Base->ConfigureRepairBays(StructureDesign, Catalog, BaseRepairBotClass, OutError))
    {
        if (Ground)
        {
            Ground->Destroy();
        }
        for (const FHangarBay& Bay : NewBays)
        {
            Bay.Hangar->Destroy();
        }
        Base->Destroy();
        if (!bGroundBuilt)
        {
            OutError = TEXT("The siege island could not be built.");
        }
        return false;
    }
    Base->BuildModuleVisualBatches();
    Base->BuildBaseCollision(*Mesh);
    Island = Ground;

    // Retain the editable previews in the level and replace collision only after deployment succeeds.
    for (const auto& Entry : PreviewModules)
    {
        Entry.Value->SetActorHiddenInGame(true);
        Entry.Value->SetActorEnableCollision(false);
    }
    for (AActor* Actor : GetLevel()->Actors)
    {
        if (!IsValid(Actor) || Actor->GetOwner() == this)
        {
            continue;
        }
        const auto* Static = Cast<AStaticMeshActor>(Actor);
        const auto* Finish = Static ? Static->GetStaticMeshComponent()->GetMaterial(0) : nullptr;
        const bool bPreviewGround = Actor->ActorHasTag(TEXT("SiegeGroundPreview")) ||
            (Finish && Finish->GetFName() == TEXT("M_MeridianApron"));
        if (Actor->IsA<ABTBSiegeHangar>() || bPreviewGround ||
            (Finish && Finish->GetFName() == TEXT("M_MeridianHorizon")))
        {
            Actor->SetActorHiddenInGame(true);
            Actor->SetActorEnableCollision(false);
        }
    }

    DeployedBase = Base;
    // Deployed base emplacements defend the player's fleet with the defender laser colour.
    Base->SetEmplacementFriendly(true);
    FString DesignName;
    if (!Design.SourceFields || !Design.SourceFields->TryGetStringField(TEXT("displayName"), DesignName) ||
        DesignName.TrimStartAndEnd().IsEmpty())
    {
        DesignName = FPaths::GetCleanFilename(BaseDesignFile.FilePath);
        DesignName.RemoveFromEnd(TEXT(".design.json"));
        DesignName.RemoveFromEnd(TEXT(".layout.json"));
    }
    BaseDisplayName = MoveTemp(DesignName);
    BaseReplacementValue = ReplacementValue;
    BaseReferenceModuleCount = Base->GetModuleCount();
    Bays = MoveTemp(NewBays);
    MarkMilestone(FString::Printf(TEXT("Deployed base %s with %d modules"), *Design.Id, Base->GetModuleCount()));
    return true;
}

bool ABTBSiegeStage::ReadBaseLayout(const BTB::Design::FDesignCatalog& Catalog, FString& OutError)
{
    TArray<ABTBSiegeHangar*> Hangars;
    for (TActorIterator<ABTBSiegeHangar> It(GetWorld()); It; ++It)
    {
        Hangars.Add(*It);
    }
    Hangars.Sort([](const ABTBSiegeHangar& Left, const ABTBSiegeHangar& Right)
    {
        return Left.Slot < Right.Slot;
    });

    TArray<BTB::Siege::FHangarPlacement> Placements;
    TSet<FString> BayIds;
    for (ABTBSiegeHangar* Hangar : Hangars)
    {
        if (Hangar->Slot != Placements.Num() || Hangar->BayId.IsEmpty() || BayIds.Contains(Hangar->BayId) ||
            !Hangar->GetActorScale3D().Equals(FVector::OneVector))
        {
            OutError = TEXT("Use unique hangar IDs, consecutive slots starting at zero, and unit actor scale.");
            return false;
        }
        Placements.Add(Hangar->GetPlacement());
        BayIds.Add(Hangar->BayId);
    }
    if (Hangars.IsEmpty())
    {
        OutError = TEXT("Place at least one siege hangar in the level.");
        return false;
    }
    if (!BTB::Siege::ValidateHangars(Placements, {}, OutError))
    {
        return false;
    }

    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(TEXT("SiegeCore")))
        {
            if (CoreActor.IsValid())
            {
                OutError = TEXT("The siege map has multiple core actors.");
                return false;
            }
            CoreActor = *It;
        }
    }
    if (!CoreActor.IsValid())
    {
        OutError = TEXT("Place one core actor with the SiegeCore tag.");
        return false;
    }

    // Legacy authored arenas also expand into the same Base graph, rather than reviving shell damage state.
    const auto* CoreType = Catalog.FindByPredicate([](const auto& Entry) { return Entry.bBaseCore; });
    auto* CoreMesh = CoreActor->FindComponentByClass<UStaticMeshComponent>();
    if (!CoreType || !CoreMesh || !CoreMesh->GetStaticMesh())
    {
        OutError = TEXT("Legacy arena needs a mesh core or a BaseDesignFile.");
        return false;
    }
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.OverrideLevel = GetLevel();
    auto* Base = GetWorld()->SpawnActor<ABTBStructureActor>(GetActorLocation(), GetActorRotation(), Params);
    if (!Base)
    {
        OutError = TEXT("Could not create the authored arena's Base module owner.");
        return false;
    }
    BTB::Design::FDesignDocument Modules;
    auto& CorePart = Modules.Parts.AddDefaulted_GetRef();
    CorePart.Id = TEXT("authored-core");
    CorePart.TypeId = CoreType->Id;
    CorePart.ResourcePath = CoreType->UnityPath;
    CorePart.LocalTransform = CoreMesh->GetComponentTransform().GetRelativeTransform(Base->GetActorTransform());
    Base->AddModule(CorePart.LocalTransform, BaseMaxHealth, true, *CoreMesh->GetStaticMesh(), CoreMesh->GetMaterial(0));
    for (int32 Index = 0; Index < Hangars.Num(); ++Index)
    {
        if (!Hangars[Index]->AppendShellModules(*Base, Modules, Catalog, OutError))
        {
            Base->Destroy();
            return false;
        }
        FHangarBay& Bay = Bays.AddDefaulted_GetRef();
        Bay.Placement = MoveTemp(Placements[Index]);
        Bay.Hangar = Hangars[Index];
    }
    const FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(LegacyBaseFoundation), false, Base);
    if (!Base->ConfigureSupport(Modules, Catalog, [this, &GroundQuery](const FVector& Point)
        {
            FHitResult Hit;
            return GetWorld()->LineTraceSingleByChannel(Hit, Point + FVector(0, 0, 5),
                Point - FVector(0, 0, 25), ECC_Visibility, GroundQuery) && Hit.ImpactNormal.Z > 0.75;
        }, OutError))
    {
        Base->Destroy();
        return false;
    }
    Base->BuildModuleVisualBatches();
    CoreActor->SetActorHiddenInGame(true);
    CoreActor->SetActorEnableCollision(false);
    DeployedBase = Base;
    // Deployed base emplacements defend the player's fleet with the defender laser colour.
    Base->SetEmplacementFriendly(true);
    BaseReferenceModuleCount = Base->GetModuleCount();
    BaseReplacementValue = BaseReferenceModuleCount * DeploymentCoinsPerBlock;
    return true;
}

ABTBSiegeStage::FDefenderOption::FDefenderOption(FString InPath, FString InName,
    const BTB::Assembly::FShipBody& Body)
    : Path(MoveTemp(InPath)), Name(MoveTemp(InName)), Bounds(Body.BoundsCm)
{
    PartBoxes.Reserve(Body.Parts.Num());
    for (const auto& Part : Body.Parts)
    {
        PartBoxes.Add(Part.Box);
    }
}

void ABTBSiegeStage::LoadDefenderOptions(const BTB::Design::FDesignCatalog& Catalog)
{
    FString Primary = FPaths::ConvertRelativePathToFull(ResolveSiegeProjectPath(DefenderDesignFile.FilePath));
    FPaths::NormalizeFilename(Primary);
    DefenderOptions.Emplace(Primary, DefenderDisplayName, DefenderBody);

    const BTB::Build::FBuildLibrary Workshop;
    const FString Directories[] = {ResolveSiegeProjectDirectory(TEXT("Content/Demo/Vehicles")),
        Workshop.GetDirectory(BTB::Build::EBuildTargetKind::PlayerDesign)};
    for (const FString& Directory : Directories)
    {
        TArray<FString> Files;
        IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.design.json")), true, false);
        Files.Sort();
        for (const FString& File : Files)
        {
            FString Path = FPaths::ConvertRelativePathToFull(Directory / File);
            FPaths::NormalizeFilename(Path);
            if (Path.Equals(Primary, ESearchCase::IgnoreCase))
            {
                continue;
            }
            BTB::Design::FDesignDocument Design;
            BTB::Assembly::FShipBody Body;
            FString Error;
            if (!BTB::Design::FDesignStore::Load(Path, Catalog, Design, Error) ||
                !BTB::Assembly::FShipBody::Build(Design, Catalog, Body, Error) || Body.CockpitPartIndex == INDEX_NONE)
            {
                continue;
            }
            FString Name = File;
            Name.RemoveFromEnd(TEXT(".design.json"));
            DefenderOptions.Emplace(MoveTemp(Path), MoveTemp(Name), Body);
        }
    }
}

bool ABTBSiegeStage::LoadAttackerOptions(const UBTBSiegeWaveProfile& Profile,
    const BTB::Design::FDesignCatalog& Catalog, FString& OutError)
{
    AttackerOptions.Reset();
    const auto Add = [this, &Catalog](const FString& Path, const FString& Name)
    {
        BTB::Design::FDesignDocument Design;
        BTB::Assembly::FShipBody Body;
        FString Error;
        if (!BTB::Design::FDesignStore::Load(Path, Catalog, Design, Error) || Design.Foundation.IsSet() ||
            !BTB::Assembly::FShipBody::Build(Design, Catalog, Body, Error) || Body.CockpitPartIndex == INDEX_NONE)
        {
            UE_LOG(LogTemp, Warning, TEXT("Rejected siege attacker '%s': %s"), *Path, *Error);
            return;
        }
        AttackerOptions.Add({Name, Body.Parts.Num(), Body.Parts.Num() * DeploymentCoinsPerBlock, Path});
    };

    for (const FFilePath& Entry : Profile.EnemyDesigns)
    {
        const FString Path = ResolveSiegeProjectPath(Entry.FilePath);
        FString Name = FPaths::GetBaseFilename(Path);
        Name.RemoveFromEnd(TEXT(".design"));
        Add(Path, Name);
    }

    if (AttackerOptions.IsEmpty())
    {
        OutError = TEXT("No valid siege attacker designs are available.");
        return false;
    }
    OutError.Reset();
    return true;
}

bool ABTBSiegeStage::CanChangeHangarDesign(int32 Slot) const
{
    return bInitializedOk && Match.CanRefit() && Bays.IsValidIndex(Slot) &&
        Bays[Slot].Hangar.IsValid() && (!Bays[Slot].Defender.IsValid() || CanReplaceDefender(Bays[Slot])) &&
        (!bEnableSalvage || bSalvageInitialized || !Bays[Slot].Defender.IsValid());
}

bool ABTBSiegeStage::CanReplaceDefender(const FHangarBay& Bay) const
{
    const auto* Ship = Bay.Defender.Get();
    return Ship && !Ship->IsCockpitDestroyed() && Ship != Salvage->GetCarrier() && IsDefenderDocked(Bay);
}

int64 ABTBSiegeStage::GetDefenderTradeIn(const FHangarBay& Bay) const
{
    return FMath::Max<int64>(0, Bay.PurchasePrice -
        Bay.Defender->GetDockRefitQuote(BaseRepairCoinsPerHealth, Bay.PurchasePrice));
}

TOptional<int64> ABTBSiegeStage::GetUndeployRefund(int32 Slot) const
{
    if (!bInitializedOk || !Match.CanRefit() || !Bays.IsValidIndex(Slot))
    {
        return {};
    }
    const FHangarBay& Bay = Bays[Slot];
    if (!Bay.Hangar.IsValid() || !IsDefenderDocked(Bay) || Bay.Defender->IsCockpitDestroyed())
    {
        return {};
    }
    if (Bay.Defender.Get() == Salvage->GetCarrier() && (Salvage->HasStoredCargo() || !Salvage->AreBotsIdle()))
    {
        return {};
    }
    return GetDefenderTradeIn(Bay);
}

void ABTBSiegeStage::RemoveDockedDefender(FHangarBay& Bay)
{
    ABTBVehicle& Defender = *Bay.Defender.Get();
    if (&Defender == Salvage->GetCarrier())
    {
        Salvage->UnbindCarrier();
        bSalvageInitialized = false;
    }
    for (const auto& Entry : Defender.GetSpawnedFragments())
    {
        if (ABTBFragment* Fragment = Entry.Get())
        {
            UBTBDebrisDissolve::Retire(*Fragment);
        }
    }
    Defender.Destroy();
    Bay.Defender.Reset();
    Bay.PurchasePrice = 0;
    Bay.bLaunchedThisWave = false;
    Bay.PursuitTarget.Reset();
    Bay.TurretTargets.Reset();
    Bay.NextTurretSearchAt.Reset();
}

bool ABTBSiegeStage::UndeployDefender(int32 Slot, FString& OutStatus)
{
    const TOptional<int64> Refund = GetUndeployRefund(Slot);
    if (!Refund.IsSet() || !Match.TryExchange(0, Refund.GetValue()))
    {
        OutStatus = TEXT("Undeploy a docked ship between waves. The cargo carrier must be empty with its bots docked.");
        return false;
    }
    FHangarBay& Bay = Bays[Slot];
    if (PreviewHangar == Slot)
    {
        ClearHangarPreviewModel();
    }
    else if (PreviewHangar == INDEX_NONE)
    {
        // The overview also offers Undeploy. Open that bay so the player can see the vacant berth.
        FString CameraStatus;
        PreviewHangarDesign(Slot, CameraStatus);
    }
    RemoveDockedDefender(Bay);
    OutStatus = FString::Printf(TEXT("Undeployed %s. Refunded %lld coins."), *Bay.Placement.Id, Refund.GetValue());
    MarkMilestone(OutStatus);
    return true;
}

bool ABTBSiegeStage::IsReplacementPreview() const
{
    return Bays.IsValidIndex(PreviewHangar) && CanReplaceDefender(Bays[PreviewHangar]);
}

bool ABTBSiegeStage::HasSelectedHangarPreview() const
{
    return HangarPreview.IsValid();
}

FString ABTBSiegeStage::GetDefenderOptionName(int32 Index) const
{
    return DefenderOptions.IsValidIndex(Index) ? DefenderOptions[Index].Name : FString();
}

FString ABTBSiegeStage::GetDefenderOptionPath(int32 Index) const
{
    return DefenderOptions.IsValidIndex(Index) ? DefenderOptions[Index].Path : FString();
}

int32 ABTBSiegeStage::GetDefenderOptionBlockCount(int32 Index) const
{
    return DefenderOptions.IsValidIndex(Index) ? DefenderOptions[Index].PartBoxes.Num() : 0;
}

int32 ABTBSiegeStage::GetDefenderOptionPrice(int32 Index) const
{
    return DefenderOptions.IsValidIndex(Index)
        ? DefenderOptions[Index].PartBoxes.Num() * FMath::Max(1, DeploymentCoinsPerBlock) : 0;
}

bool ABTBSiegeStage::DefenderOptionFits(int32 Slot, int32 Index) const
{
    return Bays.IsValidIndex(Slot) && DefenderOptions.IsValidIndex(Index) &&
        BTB::Siege::HangarFitsBlueprint(Bays[Slot].Placement.Size, DefenderOptions[Index].Bounds.GetSize());
}

int32 ABTBSiegeStage::GetHangarDesignIndex(int32 Slot) const
{
    return Bays.IsValidIndex(Slot) ? Bays[Slot].DesignIndex : INDEX_NONE;
}

bool ABTBSiegeStage::ChooseHangarDesign(int32 Index, FString& OutStatus)
{
    const int32 Slot = PreviewHangar;
    if (!CanChangeHangarDesign(Slot) || !DefenderOptionFits(Slot, Index))
    {
        OutStatus = TEXT("This ship cannot be selected for the hangar.");
        return false;
    }
    FHangarBay& Bay = Bays[Slot];
    if (Bay.Defender.IsValid())
    {
        return SetHangarDesign(Slot, Index, OutStatus);
    }

    const int32 Previous = Bay.DesignIndex;
    Bay.DesignIndex = Index;
    if (!DeployDefender(Slot, OutStatus))
    {
        Bay.DesignIndex = Previous;
        return false;
    }
    OutStatus = Status;
    return true;
}

bool ABTBSiegeStage::SetHangarDesign(int32 Slot, int32 Index, FString& OutStatus)
{
    if (!CanChangeHangarDesign(Slot) || !DefenderOptions.IsValidIndex(Index))
    {
        OutStatus = bEnableSalvage && !bSalvageInitialized ? TEXT("Deploy the selected cargo carrier first.") :
            TEXT("Choose an empty hangar or a docked reserve ship between waves.");
        return false;
    }
    if (!DefenderOptionFits(Slot, Index))
    {
        OutStatus = FString::Printf(TEXT("%s does not fit %s."), *DefenderOptions[Index].Name,
            *Bays[Slot].Placement.Id);
        return false;
    }
    const int32 Previous = Bays[Slot].DesignIndex;
    Bays[Slot].DesignIndex = Index;
    if (PreviewHangar == Slot)
    {
        FActorSpawnParameters Params;
        Params.Owner = this;
        Params.OverrideLevel = GetLevel();
        auto* Model = GetWorld()->SpawnActor<ABTBDesignPreview>(ABTBDesignPreview::StaticClass(),
            GetDeploymentTransform(Slot), Params);
        if (Model)
        {
            Model->DesignFile.FilePath = DefenderOptions[Index].Path;
        }
        else
        {
            OutStatus = TEXT("Could not create the deployment preview.");
        }
        if (!Model || !Model->TryRebuildPreview(OutStatus))
        {
            if (Model)
            {
                Model->Destroy();
            }
            Bays[Slot].DesignIndex = Previous;
            return false;
        }
        if (auto* PreviousModel = HangarPreview.Get())
        {
            PreviousModel->Destroy();
        }
        HangarPreview = Model;
        if (auto* Defender = Bays[Slot].Defender.Get())
        {
            Defender->SetActorHiddenInGame(true);
        }
    }
    OutStatus = FString::Printf(TEXT("%s selected for %s."), *DefenderOptions[Index].Name,
        *Bays[Slot].Placement.Id);
    return true;
}

int32 ABTBSiegeStage::GetDefenderPrice() const
{
    return DefenderBody.Parts.Num() * FMath::Max(1, DeploymentCoinsPerBlock);
}

FTransform ABTBSiegeStage::GetDeploymentTransform(int32 Slot) const
{
    const FHangarBay& Bay = Bays[Slot];
    return BTB::Siege::GetHangarDockTransform(Bay.Hangar->GetActorTransform(), Bay.Placement.Size,
        DefenderOptions[Bay.DesignIndex].Bounds);
}

bool ABTBSiegeStage::IsDeploymentClear(int32 Slot, const AActor* OutgoingShip, FString& OutError) const
{
    const FHangarBay& Bay = Bays[Slot];
    const FTransform Dock = GetDeploymentTransform(Slot);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBSiegeDeploymentSpace), false, OutgoingShip);
    // A docked hull touches the floor. Use the source game's 6 cm inset for each part.
    for (const auto& Box : DefenderOptions[Bay.DesignIndex].PartBoxes)
    {
        const FVector Half = (Box.SizeCm * 0.5 - FVector(6)).ComponentMax(FVector(1));
        if (GetWorld()->OverlapBlockingTestByProfile(Dock.TransformPosition(Box.CenterCm),
            Dock.GetRotation() * Box.Rotation, TEXT("PhysicsActor"), FCollisionShape::MakeBox(Half), Query))
        {
            OutError = FString::Printf(TEXT("%s is blocked. Clear the hangar before deploying."), *Bay.Placement.Id);
            return false;
        }
    }
    return true;
}

bool ABTBSiegeStage::PreviewHangarDesign(int32 Slot, FString& OutStatus)
{
    if (!bInitializedOk || !Match.CanRefit() || !Bays.IsValidIndex(Slot))
    {
        OutStatus = TEXT("Choose a hangar during deployment or refit.");
        return false;
    }
    const FHangarBay& Bay = Bays[Slot];
    if (!Bay.Hangar.IsValid())
    {
        OutStatus = TEXT("This hangar is unavailable.");
        return false;
    }
    auto* Controller = GetWorld()->GetFirstPlayerController();
    if (!Controller)
    {
        OutStatus = TEXT("No player camera is available.");
        return false;
    }

    // Opening the bay is a camera action. Only a deliberate list selection creates a ship preview.
    const FVector Centre = Bay.Hangar->GetActorLocation();
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.OverrideLevel = GetLevel();
    const FVector CameraPosition = Bay.Hangar->GetApproachLocation(Centre);
    auto* Camera = GetWorld()->SpawnActor<ACameraActor>(CameraPosition, (Centre - CameraPosition).Rotation(), Params);
    if (!Camera)
    {
        OutStatus = TEXT("Could not create the hangar camera.");
        return false;
    }

    CancelHangarPreview();
    PrePreviewView = Controller->GetViewTarget();
    HangarPreviewCamera = Camera;
    PreviewHangar = Slot;
    Controller->SetViewTarget(Camera);
    OutStatus.Reset();
    return true;
}

void ABTBSiegeStage::ClearHangarPreviewModel()
{
    if (auto* Model = HangarPreview.Get())
    {
        Model->Destroy();
    }
    HangarPreview.Reset();
}

void ABTBSiegeStage::CancelHangarPreview()
{
    if (Bays.IsValidIndex(PreviewHangar) && Bays[PreviewHangar].Defender.IsValid())
    {
        Bays[PreviewHangar].Defender->SetActorHiddenInGame(false);
    }
    if (auto* Camera = HangarPreviewCamera.Get())
    {
        if (auto* Controller = GetWorld()->GetFirstPlayerController(); Controller && Controller->GetViewTarget() == Camera)
        {
            AActor* PreviousView = PrePreviewView.Get();
            if (!PreviousView)
            {
                PreviousView = SpectatorOverview.Get();
            }
            Controller->SetViewTarget(PreviousView ? PreviousView : this);
        }
        Camera->Destroy();
    }
    ClearHangarPreviewModel();
    PrePreviewView.Reset();
    HangarPreviewCamera.Reset();
    PreviewHangar = INDEX_NONE;
}

bool ABTBSiegeStage::ConfirmHangarPreview(FString& OutStatus)
{
    if (PreviewHangar == INDEX_NONE)
    {
        OutStatus = TEXT("Select a hangar to preview first.");
        return false;
    }
    if (!HasSelectedHangarPreview())
    {
        OutStatus = TEXT("Select a ship blueprint first.");
        return false;
    }
    if (!Bays[PreviewHangar].Defender.IsValid())
    {
        return DeployDefender(PreviewHangar, OutStatus);
    }
    if (!IsReplacementPreview())
    {
        OutStatus = TEXT("Only docked reserve ships can be exchanged.");
        return false;
    }

    FHangarBay& Bay = Bays[PreviewHangar];
    const auto& Option = DefenderOptions[Bay.DesignIndex];
    if (!Match.CanRefit() || !Bay.Hangar.IsValid() ||
        !BTB::Siege::HangarFitsBlueprint(Bay.Placement.Size, Option.Bounds.GetSize()))
    {
        OutStatus = TEXT("The replacement no longer fits the hangar.");
        return false;
    }
    if (!IsDeploymentClear(PreviewHangar, Bay.Defender.Get(), OutStatus))
    {
        return false;
    }
    const int64 Price = static_cast<int64>(Option.PartBoxes.Num()) * FMath::Max(1, DeploymentCoinsPerBlock);
    const int64 Credit = GetDefenderTradeIn(Bay);
    if (!Match.CanExchange(Price, Credit))
    {
        OutStatus = TEXT("Insufficient coins after trade-in.");
        return false;
    }
    const FTransform Dock = GetDeploymentTransform(PreviewHangar);
    // The outgoing ship and its balance remain intact until the new hull has been assembled.
    ABTBVehicle* Replacement = SpawnShip(Option.Path, Dock.GetLocation(), Dock.Rotator(), OutStatus);
    if (!Replacement)
    {
        return false;
    }
    if (!Match.TryExchange(Price, Credit))
    {
        Replacement->Destroy();
        OutStatus = TEXT("Insufficient coins after trade-in.");
        return false;
    }
    Replacement->GetHull()->SetSimulatePhysics(false);
    ClearHangarPreviewModel();
    RemoveDockedDefender(Bay);
    Bay.Defender = Replacement;
    Bay.DeployedDesignIndex = Bay.DesignIndex;
    Bay.PurchasePrice = Price;
    Bay.Dock = Dock;
    Bay.Approach = Bay.Hangar->GetApproachLocation(Dock.GetLocation());
    OutStatus = FString::Printf(TEXT("Replaced with %s  /  Price %lld  /  Trade-in %lld"), *Option.Name, Price, Credit);
    MarkMilestone(OutStatus);
    return true;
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

    if (RequestedSlot < INDEX_NONE || RequestedSlot >= Bays.Num())
    {
        OutError = TEXT("Unknown deployment position.");
        return false;
    }

    int32 Slot = INDEX_NONE;
    FString Rejection;
    FString Obstruction;
    for (int32 Index = 0; Index < Bays.Num(); ++Index)
    {
        if (RequestedSlot != INDEX_NONE && Index != RequestedSlot)
        {
            continue;
        }
        const auto& Candidate = Bays[Index];
        const BTB::Siege::FDeploymentSlotState State{Candidate.Defender.IsValid(), true,
            Candidate.Hangar.IsValid(), Candidate.Placement.Size};
        const auto& Selected = DefenderOptions[Candidate.DesignIndex];
        if (BTB::Siege::FindDeploymentSlot(MakeArrayView(&State, 1), Selected.Bounds.GetSize(), 0, Rejection) == 0)
        {
            if (IsDeploymentClear(Index, nullptr, Obstruction))
            {
                Slot = Index;
                break;
            }
        }
    }
    if (Slot == INDEX_NONE)
    {
        OutError = !Obstruction.IsEmpty() ? Obstruction :
            (Rejection.IsEmpty() ? TEXT("No hangar is available.") : Rejection);
        return false;
    }

    const auto& Selected = DefenderOptions[Bays[Slot].DesignIndex];
    const int64 Price = static_cast<int64>(Selected.PartBoxes.Num()) * FMath::Max(1, DeploymentCoinsPerBlock);
    if (!Match.CanAfford(Price))
    {
        OutError = TEXT("Insufficient coins.");
        return false;
    }

    const FTransform Dock = GetDeploymentTransform(Slot);
    ABTBVehicle* Vehicle = SpawnShip(Selected.Path, Dock.GetLocation(), Dock.Rotator(), OutError);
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

    FHangarBay& Bay = Bays[Slot];
    Bay.Defender = Vehicle;
    Bay.DeployedDesignIndex = Bay.DesignIndex;
    Bay.PurchasePrice = Price;
    Bay.Dock = Dock;
    Bay.Approach = Bay.Hangar->GetApproachLocation(Dock.GetLocation());
    Vehicle->GetHull()->SetSimulatePhysics(false);
    if (bEnableSalvage && !bSalvageInitialized)
    {
        InitializeSalvage(Vehicle);
    }
    Status = FString::Printf(TEXT("Deployed %s in %s for %lld coins"), *Selected.Name, *Bays[Slot].Placement.Id, Price);
    MarkMilestone(Status);
    if (PreviewHangar == Slot)
    {
        ClearHangarPreviewModel();
    }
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
    if (bEnableSalvage && !bSalvageInitialized)
    {
        OutError = TEXT("Deploy the selected cargo carrier before starting a wave.");
        return false;
    }

    if (!ReturnCargoFailure.IsEmpty())
    {
        OutError = ReturnCargoFailure;
        return false;
    }

    if (!Match.BeginNextWave())
    {
        OutError = TEXT("A wave can only start between waves.");
        return false;
    }
    if (auto* Base = DeployedBase.Get())
    {
        Base->SetRepairActive(true);
    }

    // A previous wave's snapshot cannot settle cargo picked up or lost in this wave.
    CancelHangarPreview();
    bReturnCargoSaved = false;
    Salvage->ResumeCollection();
    const double Now = NowSeconds();
    Waves.BeginWave(Now, Match.GetWave());
    Weather.GetMutableSettings().EventChance = WaveWeatherChance;
#if WITH_DEV_AUTOMATION_TESTS
    if (ForcedNextWeather != BTB::Weather::EWeatherEvent::None)
    {
        Weather.BeginEvent(ForcedNextWeather, Now);
        ForcedNextWeather = BTB::Weather::EWeatherEvent::None;
    }
    else
#endif
    {
        Weather.BeginWave(Now);
    }
    // Arm the gate before any attacker can resolve; the warning counts as part of the objective.
    TickWeather(Now);
    Clock.BeginBattle(ActiveWaveSpawnDelay);
    ReturningStartedAt = -1.0;
    bReturning = false;
    for (FHangarBay& Bay : Bays)
    {
        Bay.bLaunchedThisWave = false;
        Bay.RecoveryElapsedSeconds = 0.0;
        Bay.RecoveryDisabledSeconds = 0.0;
    }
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
    Params.Owner = this;
    Params.OverrideLevel = GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ABTBVehicle* Vehicle = GetWorld()->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), Location, Rotation, Params);
    if (!Vehicle)
    {
        OutError = TEXT("Could not spawn a siege vehicle.");
        return nullptr;
    }

    Vehicle->DesignFile.FilePath = DesignPath;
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
    if (!AttackerOptions.IsValidIndex(Request.OptionIndex))
    {
        return false;
    }
    const auto& Option = AttackerOptions[Request.OptionIndex];
    const double Angle = Request.AngleRad;
    const FVector Offset(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
    // The source rings spawns inside the finite island instead of a fixed radius around the core.
    const FVector Location = Island.IsValid()
        ? Island->GetPlayableBounds().SpawnPositionCm(Angle, Request.RadiusM * 100.0f)
        : GetActorLocation() + Offset * (Request.RadiusM * 100.0f) + FVector(0.0, 0.0, 1200.0);
    // Approach and hold above the base skyline: a 70 m ring around a large V4 base's core would sit on
    // the front apron at the old spawn height and block launch/return columns.
    const FVector CruiseLocation(Location.X, Location.Y, FMath::Max(Location.Z, AttackerCruiseHeightCm));
    const FRotator Rotation = (-Offset).Rotation();

    FString Error;
    ABTBVehicle* Vehicle = SpawnShip(Option.DesignPath, CruiseLocation, Rotation, Error);
    if (!Vehicle)
    {
        Status = Error;
        return false;
    }
    Vehicle->SetTargetHeightCm(CruiseLocation.Z);

    const FString Id = FString::Printf(TEXT("%s-%d-%d"), *Option.DisplayName, Match.GetWave(), ++SpawnSerial);
    if (!Waves.RegisterSpawned(Id, Option.DisplayName, true, Match))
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
        // Only a real defeat converts a wreck; a stalemate release must not spray salvage.
        if (bEnableSalvage && Attackers[Index].Vehicle->IsCockpitDestroyed())
        {
            SpawnWreckLoot(Attackers[Index].Vehicle);
        }
        if (Attackers[Index].Vehicle->IsCockpitDestroyed())
        {
            FinalizeDestroyedShip(*Attackers[Index].Vehicle);
            // Enemy debris stays on the field for the inter-wave salvage sweep to recycle.
            for (const auto& Entry : Attackers[Index].Vehicle->GetSpawnedFragments())
            {
                if (ABTBFragment* Fragment = Entry.Get())
                {
                    // The refit that owns the sweep can take a while, so hold the wreck past the shared
                    // fragment timer instead of letting it vanish before the scan sees it.
                    Fragment->SetLifeSpan(FMath::Max(Fragment->GetLifeSpan(), SweepWreckHoldSeconds));
                    FSweepWreck& Wreck = SweepWrecks.Add(FString::FromInt(SweepWreckSerial++));
                    Wreck.Fragment = Fragment;
                    Wreck.CapturedAt = NowSeconds();
                }
            }
        }
        Attackers[Index].Vehicle->Destroy();
    }
    Attackers.RemoveAt(Index);
}

void ABTBSiegeStage::PlayShotFeedback(const FVector& Start, const FVector& End, ABTBVehicle* Shooter,
    const FHitResult* Hit)
{
    if (auto* Vfx = GetWorld()->GetSubsystem<UBTBWorldVfx>())
    {
        // Track the attacker hull and the real impact point so muzzle/contact flashes follow them.
        Vfx->PlayLaser(Start, End, FLinearColor(1.0f, 0.32f, 0.10f), Hit, Shooter);
    }
    if (UBTBAudioSubsystem* Audio = FindCombatAudio(*GetWorld()))
    {
        Audio->PlaySfx(BTB::Audio::EBTBSfx::Fire, Start);
        Audio->PlaySfx(BTB::Audio::EBTBSfx::Hit, End);
    }
}

void ABTBSiegeStage::FinalizeDestroyedShip(ABTBVehicle& Vehicle)
{
    const int32 FragmentsBefore = Vehicle.GetFragmentCount();
    Vehicle.ReleaseDestroyedHull();
    ReleasedWreckCount += Vehicle.GetFragmentCount() - FragmentsBefore;
    CockpitBurstCount += Vehicle.HasEmittedCockpitBurst() ? 1 : 0;
}

void ABTBSiegeStage::InitializeSalvage(ABTBVehicle* Defender)
{
    bSalvageInitialized = true;
    SalvageSettings = BTB::Salvage::FSalvageSettings::FromUnityDefaults();
    if (SalvageSpecialPartChanceOverride >= 0.0f)
    {
        SalvageSettings.SpecialPartChance = FMath::Clamp(SalvageSpecialPartChanceOverride, 0.0f, 1.0f);
    }
    Salvage->BindCarrier(*Defender, SalvageAttractRangeCm);
    MarkMilestone(FString::Printf(TEXT("Salvage initialized: %d holds, %d bots"), GetSalvageHoldCount(),
        GetSalvageBotCount()));
}

void ABTBSiegeStage::SpawnWreckLoot(ABTBVehicle* Attacker)
{
    if (!Attacker || SalvageMaximumDrops <= 0)
    {
        return;
    }

    const BTB::Design::FDesignDocument& Design = Attacker->GetDesign();
    for (int32 PartIndex = 0; PartIndex < Design.Parts.Num() && Salvage->GetDropCount() < SalvageMaximumDrops; ++PartIndex)
    {
        if (!Attacker->IsPartAlive(PartIndex))
        {
            continue;
        }
        const BTB::Salvage::FWreckConversion Conversion = BTB::Salvage::ConvertWreckBlock(SalvageSettings,
            Design.Parts[PartIndex].ResourcePath, true, false, SalvageRandom);
        if (!Conversion.bHasDrop)
        {
            continue;
        }

        FVector Position = Attacker->GetPartWorldTransform(PartIndex).GetLocation();
        Position += FVector(SalvageRandom.FRandRange(-65.0f, 65.0f), SalvageRandom.FRandRange(-65.0f, 65.0f),
            SalvageRandom.FRandRange(-20.0f, 60.0f));
        Salvage->SpawnDrop(Conversion.Drop, Position);
    }
    MarkMilestone(FString::Printf(TEXT("Wreck salvaged: %d packets"), Salvage->GetDropCount()));
}

int32 ABTBSiegeStage::GetSalvageStoredSpecialCount() const
{
    return Salvage->CountRetainedCargo(BTB::Salvage::ECargoKind::SpecialPart);
}

int32 ABTBSiegeStage::GetSalvageStoredCoinCount() const
{
    return Salvage->CountRetainedCargo(BTB::Salvage::ECargoKind::Coins);
}

FVector ABTBSiegeStage::GetSalvageDefenderLocation() const
{
    const auto* Carrier = Salvage->GetCarrier();
    return Carrier ? Carrier->GetActorLocation() : GetActorLocation();
}

void ABTBSiegeStage::TeleportAttackersForSalvageTest(const FVector& Center, float RadiusCm, float HeightCm)
{
    const int32 Count = Attackers.Num();
    for (int32 Index = 0; Index < Count; ++Index)
    {
        if (!IsValid(Attackers[Index].Vehicle))
        {
            continue;
        }
        const float Angle = Count > 0 ? (2.0f * UE_PI * Index) / Count : 0.0f;
        const FVector Location = Center + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * RadiusCm +
            FVector(0.0f, 0.0f, HeightCm);
        Attackers[Index].Vehicle->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
    }
}

void ABTBSiegeStage::TeleportDefendersForTest(const FVector& Location)
{
    for (FHangarBay& Bay : Bays)
    {
        if (ABTBVehicle* Defender = Bay.Defender.Get())
        {
            Defender->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
        }
    }
}

void ABTBSiegeStage::SpawnSalvageDropForTest(const FVector& Position, bool bSpecialPart)
{
    BTB::Salvage::FCargoItem Item;
    Item.Kind = bSpecialPart ? BTB::Salvage::ECargoKind::SpecialPart : BTB::Salvage::ECargoKind::Coins;
    Item.ResourcePath = bSpecialPart ? TEXT("Blocks/Turret") : FString();
    Item.Amount = bSpecialPart ? 1 : 2;
    Salvage->SpawnDrop(Item, Position);
}

bool ABTBSiegeStage::SaveReturnCargoNow(bool bSurvived)
{
    ReturnCargoFailure.Reset();
    ReturnCargoDetail.Reset();
    if (ReturnDesignPath.FilePath.IsEmpty())
    {
        // No named save: contents stay in memory, matching the source's empty-save-name path.
        bReturnCargoSaved = true;
        return true;
    }
    if (!bSalvageInitialized)
    {
        ReturnCargoFailure = TEXT("Salvage was not initialized.");
        return false;
    }

    BTB::Design::FDesignCatalog Catalog;
    if (!BTB::Design::LoadPartCatalog(Catalog, ReturnCargoFailure))
    {
        return false;
    }
    const bool bSaved = BTB::Salvage::SaveReturnCargo(ResolveSiegeProjectPath(ReturnDesignPath.FilePath),
        Catalog, bSurvived && Salvage->IsOwnerOperational(), Salvage->CaptureReturnRecords(), ReturnCargoFailure,
        ReturnCargoDetail);
    bReturnCargoSaved = bSaved;
    if (bSaved)
    {
        MarkMilestone(TEXT("Cargo return saved"));
    }
    else
    {
        MarkMilestone(FString::Printf(TEXT("Cargo return failed: %s"), *ReturnCargoFailure));
    }
    return bSaved;
}

int32 ABTBSiegeStage::GetDeployedCount() const
{
    int32 Count = 0;
    for (const FHangarBay& Bay : Bays)
    {
        if (Bay.Defender.IsValid())
        {
            ++Count;
        }
    }
    return Count;
}

int32 ABTBSiegeStage::GetLaunchedCount() const
{
    int32 Count = 0;
    for (const FHangarBay& Bay : Bays)
    {
        Count += Bay.Defender.IsValid() && Bay.bLaunchedThisWave ? 1 : 0;
    }
    return Count;
}

int32 ABTBSiegeStage::GetDockedCount() const
{
    int32 Count = 0;
    for (const FHangarBay& Bay : Bays)
    {
        if (IsDefenderDocked(Bay))
        {
            ++Count;
        }
    }
    return Count;
}

bool ABTBSiegeStage::IsDefenderPilotable(const ABTBVehicle* Ship) const
{
    return Match.GetPhase() == BTB::Siege::EPhase::Battle && IsValid(Ship) && !Ship->IsCockpitDestroyed() &&
        Bays.ContainsByPredicate([Ship](const FHangarBay& Bay)
        {
            return Bay.Defender.Get() == Ship && Bay.RouteLeg == 2;
        });
}

bool ABTBSiegeStage::HasPilotableDefender() const
{
    return Bays.ContainsByPredicate([this](const FHangarBay& Bay)
    {
        return IsDefenderPilotable(Bay.Defender.Get());
    });
}

int32 ABTBSiegeStage::GetUsableHangarCount() const
{
    int32 Count = 0;
    for (const FHangarBay& Bay : Bays)
    {
        if (!Bay.Defender.IsValid() && Bay.Hangar.IsValid() &&
            BTB::Siege::HangarFitsBlueprint(Bay.Placement.Size, DefenderOptions[Bay.DesignIndex].Bounds.GetSize()))
        {
            ++Count;
        }
    }
    return Count;
}

int32 ABTBSiegeStage::FindSceneHangar(const AActor* HitActor) const
{
    if (!HitActor || !Match.CanRefit())
    {
        return INDEX_NONE;
    }
    return Bays.IndexOfByPredicate([HitActor](const FHangarBay& Bay)
    {
        return Bay.Hangar.Get() == HitActor || Bay.Defender.Get() == HitActor;
    });
}

bool ABTBSiegeStage::TryGetHangarMarker(int32 Slot, FVector& OutLocation, bool& bOccupied) const
{
    if (!Match.CanRefit() || !Bays.IsValidIndex(Slot))
    {
        return false;
    }
    const FHangarBay& Bay = Bays[Slot];
    const ABTBSiegeHangar* Hangar = Bay.Hangar.Get();
    if (!Hangar)
    {
        return false;
    }
    const FVector ShellHalfSize = FVector(Bay.Placement.Size.ToDesignGrid()) * 50.0;
    const FVector MarkerOffset(Hangar->bRoofEntrance ? 0.0 : ShellHalfSize.X + 80.0, 0.0, ShellHalfSize.Z + 120.0);
    OutLocation = Hangar->GetActorTransform().TransformPositionNoScale(MarkerOffset);
    bOccupied = Bay.Defender.IsValid();
    return true;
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
        Snapshot.Killer = Attacker.Killer;
        Snapshot.bPlayerCredit = Attacker.bPlayerCredit;
        Snapshot.bAlive = !Snapshot.bDefeated;
        Snapshot.bBareHull = Attacker.Vehicle->GetRetainedPartCount() <= 1;
        Snapshot.bCanAct = Snapshot.bAlive;
        Snapshot.bBeyondRecovery = Island.IsValid() && Island->BeyondRecovery(Attacker.Vehicle->GetCockpitLocation());
        Snapshot.PositionCm = Attacker.Vehicle->GetActorLocation();
    }
}

void ABTBSiegeStage::UpdateDefenderAI(float DeltaSeconds)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_SiegeDefenderTurrets);
    UpdateHangarRoutes(DeltaSeconds, false);
    const double Now = NowSeconds();
    if (!bShipCombatEnabled)
    {
        for (FHangarBay& Bay : Bays)
        {
            if (ABTBVehicle* Defender = Bay.Defender.Get())
            {
                for (int32 Mount = 0; Mount < Defender->GetTurretMountsLocal().Num(); ++Mount)
                {
                    Defender->SetTurretTargetAvailable(Mount, false);
                }
            }
            Bay.TurretTargets.Reset();
        }
        return;
    }

    // Candidate view of every live attacker. Unity's selector probes the cockpit plus three rotating
    // hull samples and only accepts the nearest visible surface.
    TArray<BTB::Combat::FTurretCandidate> Candidates;
    Candidates.Reserve(Attackers.Num());
    const FVector GuardCenter = GetBaseFocus();
    const double GuardRadiusSquared = FMath::Square(10000.0);
    for (int32 Index = 0; Index < Attackers.Num(); ++Index)
    {
        ABTBVehicle* Vehicle = Attackers[Index].Vehicle;
        if (!IsValid(Vehicle) || Vehicle->IsCockpitDestroyed() ||
            FVector::DistSquared(Vehicle->GetActorLocation(), GuardCenter) > GuardRadiusSquared)
        {
            continue;
        }
        BTB::Combat::FTurretCandidate Candidate;
        Candidate.UnitId = Index;
        Candidate.BoundsCm = Vehicle->GetAssembly().BoundsCm.TransformBy(Vehicle->GetActorTransform());
        Candidate.CockpitCm = Vehicle->GetCockpitLocation();
        Candidate.bHasCockpit = true;
        Candidate.bOperational = true;
        TArray<FVector> HullPoints;
        Vehicle->GetHullSamplePointsWorld(HullPoints);
        if (HullPoints.Num() == 6)
        {
            for (int32 Side = 0; Side < 6; ++Side)
            {
                Candidate.HullPointsCm[Side] = HullPoints[Side];
            }
            Candidate.bHasHullPoints = true;
        }
        Candidates.Add(Candidate);
    }

    // Reuse the roster storage even for large player designs. Entries are rebuilt after route updates.
    DefenderCombatMounts.Reset();
    for (FHangarBay& Bay : Bays)
    {
        ABTBVehicle* Defender = Bay.Defender.Get();
        if (!Defender)
        {
            Bay.TurretTargets.Reset();
            Bay.NextTurretSearchAt.Reset();
            Bay.TurretSelectors.Reset();
            continue;
        }
        const int32 MountCount = Defender->GetTurretMountsLocal().Num();
        Bay.TurretTargets.SetNum(MountCount, EAllowShrinking::No);
        Bay.TurretSelectors.SetNum(MountCount);
        if (Bay.NextTurretSearchAt.Num() != MountCount)
        {
            Bay.NextTurretSearchAt.Init(0.0, MountCount);
        }
        for (int32 Mount = 0; Mount < MountCount; ++Mount)
        {
            DefenderCombatMounts.Add({&Bay, Mount});
        }
    }
    if (!Candidates.IsEmpty() && !DefenderCombatMounts.IsEmpty())
    {
        BTB::Siege::GrantDefenderTurretSearches(DefenderCombatMounts.Num(), NextDefenderSearchMount, [&](int32 Index)
        {
            FDefenderCombatMount& Mount = DefenderCombatMounts[Index];
            Mount.bSearch = Now >= Mount.Bay->NextTurretSearchAt[Mount.MountIndex];
            return Mount.bSearch;
        });
    }
    UpdateDefenderShipAI();
    if (auto* Base = DeployedBase.Get())
    {
        TArray<ABTBVehicle*> Hostiles;
        // BaseWeaponDamage is the stage's base-fire switch: 0 disables the legacy core gun and, for
        // scripted smoke/test fixtures, the structure emplacements too so choreographed attackers stay
        // alive until the script kills them. Live play keeps the default 600 and every emplacement fires.
        if (BaseWeaponDamage > 0.0f)
        {
            for (const auto& Candidate : Candidates)
            {
                Hostiles.Add(Attackers[Candidate.UnitId].Vehicle);
            }
        }
        Base->ServiceModules(Now, Hostiles, *Salvage);
    }

    // Damage and line of sight can change after a laser hit. Keep the original resolution order.
    for (const FDefenderCombatMount& Mount : DefenderCombatMounts)
    {
        FHangarBay& Bay = *Mount.Bay;
        const int32 MountIndex = Mount.MountIndex;
        ABTBVehicle* Defender = Bay.Defender.Get();
        if (!Defender)
        {
            continue;
        }
        auto& Tracked = Bay.TurretTargets[MountIndex];
        auto& Selector = Bay.TurretSelectors[MountIndex];
        const bool bSearch = Mount.bSearch;
        if (!bSearch && !Tracked.IsValid())
        {
            Defender->SetTurretTargetAvailable(MountIndex, false);
            continue;
        }
        if (bSearch)
        {
            // Invalid or destroyed mounts should not claim a search slot on every frame.
            Bay.NextTurretSearchAt[MountIndex] = Now + BTB::Siege::DefenderTurretSearchInterval;
        }
        FTransform Muzzle;
        if (!Defender->TryGetTurretMuzzle(MountIndex, Muzzle))
        {
            Tracked.Reset();
            Defender->SetTurretTargetAvailable(MountIndex, false);
            continue;
        }
        const double RangeCm = Defender->GetTurretWeapon(MountIndex).RangeCm;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(SiegeDefenderSight), false, Defender);
        FVector SurfacePoint = FVector::ZeroVector;
        if (bSearch)
        {
            TRACE_CPUPROFILER_EVENT_SCOPE(BTB_SiegeTurretSearch);
            Tracked.Reset();
            const auto Visibility = [this, Defender, &Candidates](const FVector& From, const FVector& To,
                FVector& OutSurface)
            {
                FHitResult Hit;
                const FCollisionQueryParams Trace(SCENE_QUERY_STAT(SiegeDefenderSight), false, Defender);
                if (!GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Trace))
                {
                    return false;
                }
                for (const BTB::Combat::FTurretCandidate& Candidate : Candidates)
                {
                    if (Attackers.IsValidIndex(Candidate.UnitId) && Hit.GetActor() == Attackers[Candidate.UnitId].Vehicle)
                    {
                        OutSurface = Hit.ImpactPoint;
                        return true;
                    }
                }
                return false;
            };
            // Enemy shooters do not prioritize the cockpit; only Player-faction turrets do.
            const auto Result = Selector.FindNearest(Candidates, INDEX_NONE, Muzzle.GetLocation(),
                static_cast<float>(RangeCm), false, Visibility);
            if (Result.UnitId != INDEX_NONE && Attackers.IsValidIndex(Result.UnitId))
            {
                Tracked = Attackers[Result.UnitId].Vehicle;
                SurfacePoint = Result.SurfacePointCm;
            }
        }
        else
        {
            ABTBVehicle* Target = Tracked.Get();
            if (!Target || Target->IsCockpitDestroyed())
            {
                Tracked.Reset();
            }
            else
            {
                FHitResult Hit;
                if (!GetWorld()->LineTraceSingleByChannel(Hit, Muzzle.GetLocation(), Target->GetCockpitLocation(),
                    ECC_Visibility, Query) || Hit.GetActor() != Target)
                {
                    Tracked.Reset();
                }
                else
                {
                    SurfacePoint = Hit.ImpactPoint;
                }
            }
        }
        ABTBVehicle* NearestTarget = Tracked.Get();
        if (!NearestTarget)
        {
            Defender->SetTurretTargetAvailable(MountIndex, false);
            continue;
        }
        FHitResult Surface;
        Surface.ImpactPoint = SurfacePoint;
        Surface.Location = SurfacePoint;
        Surface.Component = NearestTarget->GetHull();
        if (!Defender->SetTurretTargetAvailable(MountIndex, true) ||
            !Defender->AimTurretAt(MountIndex, Surface, Muzzle) ||
            !Defender->IsTurretVolleyReady(MountIndex, Now))
        {
            continue;
        }
        // Unity re-checks occlusion from the rotated muzzle at the moment the cooldown expires.
        FHitResult Sight;
        const FVector ToTarget = (SurfacePoint - Muzzle.GetLocation()).GetSafeNormal();
        if (!GetWorld()->LineTraceSingleByChannel(Sight, Muzzle.GetLocation(), SurfacePoint + ToTarget * 5.0,
            ECC_Visibility, Query) || Sight.GetActor() != NearestTarget)
        {
            Tracked.Reset();
            Defender->SetTurretTargetAvailable(MountIndex, false);
            continue;
        }
        // Ownership belongs to whoever controlled the ship when the volley was fired.
        const int32 FiringDesign = Bay.DeployedDesignIndex;
        const bool bPlayerCredit = Defender == GetPilotedShip();
        if (DefenderFire.Fire(*Defender, MountIndex, Now, FLinearColor(0.29f, 0.87f, 1),
            [this, FiringDesign, bPlayerCredit](const FHitResult& Impact, float Damage, const FVector& Impulse)
            {
                auto* Target = Cast<ABTBVehicle>(Impact.GetActor());
                auto* Victim = Target ? Attackers.FindByPredicate([Target](const auto& Entry)
                    { return Entry.Vehicle == Target; }) : nullptr;
                if (!Victim)
                {
                    // Friendly ships still block the shot but take no damage. Buildings, hangar
                    // bricks and terrain only take damage when the shot actually lands on them.
                    if (!Target)
                    {
                        ApplySiegeImpact(Impact, Damage, Impulse);
                    }
                    return;
                }
                if (!Target->ApplyTurretImpact(Impact.ImpactPoint, Damage, NowSeconds(), Impulse))
                {
                    return;
                }
                ++DefenderHitCount;
                if (Target->IsCockpitDestroyed())
                {
                    Victim->Killer = DefenderOptions[FiringDesign].Name;
                    Victim->bPlayerCredit = bPlayerCredit;
                }
                if (auto* Audio = FindCombatAudio(*GetWorld()))
                {
                    Audio->PlaySfx(BTB::Audio::EBTBSfx::Hit, Impact.ImpactPoint);
                }
            }))
        {
            if (auto* Audio = FindCombatAudio(*GetWorld()))
            {
                Audio->PlaySfx(BTB::Audio::EBTBSfx::Fire, Muzzle.GetLocation());
            }
        }
    }
}

void ABTBSiegeStage::UpdateDefenderShipAI()
{
    if (!bDefenderShipAIEnabled)
    {
        return;
    }
    const double Now = NowSeconds();
    const FVector Guard = GetBaseFocus();
    constexpr double GuardRadiusCm = 15000.0;
    for (FHangarBay& Bay : Bays)
    {
        ABTBVehicle* Ship = Bay.Defender.Get();
        if (!IsValid(Ship) || Bay.RouteLeg != 2 || Ship->IsCockpitDestroyed() || Ship == GetPilotedShip())
        {
            continue;
        }
        // Retain a live pursuit through momentary occlusion and minor boundary excursions.
        ABTBVehicle* Target = Bay.PursuitTarget.Get();
        const double HomeDistance = FVector::DistSquared2D(Ship->GetActorLocation(), Guard);
        if (!IsValid(Target) || Target->IsCockpitDestroyed() ||
            HomeDistance > FMath::Square(GuardRadiusCm * 1.4) ||
            FVector::DistSquared2D(Target->GetActorLocation(), Guard) > FMath::Square(GuardRadiusCm * 1.25) ||
            !Attackers.ContainsByPredicate([Target](const auto& Candidate)
            {
                return Candidate.Vehicle == Target;
            }))
        {
            Target = nullptr;
        }
        double BestDistanceSquared = Target ? 0.49 * FVector::DistSquared2D(Ship->GetActorLocation(),
            Target->GetActorLocation()) : TNumericLimits<double>::Max();
        if (HomeDistance <= FMath::Square(GuardRadiusCm))
        {
            for (const auto& Candidate : Attackers)
            {
                ABTBVehicle* Attacker = Candidate.Vehicle;
                if (!IsValid(Attacker) || Attacker->IsCockpitDestroyed() ||
                    FVector::DistSquared2D(Attacker->GetActorLocation(), Guard) > FMath::Square(GuardRadiusCm))
                {
                    continue;
                }
                const double DistanceSquared = FVector::DistSquared2D(Ship->GetActorLocation(),
                    Attacker->GetActorLocation());
                if (DistanceSquared < BestDistanceSquared)
                {
                    BestDistanceSquared = DistanceSquared;
                    Target = Attacker;
                }
            }
        }

        Bay.PursuitTarget = Target;
        FHitResult Sight;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(SiegeFriendlySight), false, Ship);
        const bool bVisible = Target && GetWorld()->LineTraceSingleByChannel(Sight, Ship->GetCockpitLocation(),
            Target->GetCockpitLocation(), ECC_Visibility, Query) && Sight.GetActor() == Target;
        BTB::AI::FFleetUnitView View;
        View.LocationCm = Ship->GetActorLocation();
        View.VelocityCmPerSec = Ship->GetHull() ? Ship->GetHull()->GetPhysicsLinearVelocity() : FVector::ZeroVector;
        View.TargetLocationCm = Target ? Target->GetActorLocation() : GetBaseFocus();
        View.PreferredRangeCm = Target ? 3600.0f : 5000.0f;
        View.FireRangeCm = Target ? 9000.0f : 0.0f;
        View.bTargetVisible = bVisible;
        View.TimeSeconds = static_cast<float>(Now);
        View.Slot = Bay.Placement.Id.IsEmpty() ? 0 : GetTypeHash(Bay.Placement.Id) & 0x7fffffff;
        // Same simulated input frame as the player: no direct physics commands in the AI path.
        Ship->ApplyAutonomousFlight(View, Target);
    }
}

FVector ABTBSiegeStage::GetServiceWaypoint(const FHangarBay& Bay, bool bReturningToDock)
{
    const bool bRoof = Bay.Placement.Entrance == BTB::Siege::EHangarEntrance::Roof;
    const FVector Station = Bay.Approach + FVector(0.0, 0.0, bRoof ? 0.0 : 1400.0);
    if (bReturningToDock)
    {
        if (Bay.RouteLeg == 4)
        {
            // RouteLeg 4 follows the swept 3D return route; the final waypoint is Approach.
            return Bay.RecoveryRoute.IsValidIndex(Bay.RecoveryWaypoint)
                ? Bay.RecoveryRoute[Bay.RecoveryWaypoint] : Bay.Approach;
        }
        return Bay.RouteLeg == 2 ? Bay.Approach : Bay.Dock.GetLocation();
    }
    return Bay.RouteLeg == 0 ? Bay.Approach : Station;
}

bool ABTBSiegeStage::IsDefenderDocked(const FHangarBay& Bay) const
{
    return Bay.Defender.IsValid() && Bay.RouteLeg == 0 &&
        Bay.Defender->GetActorLocation().Equals(Bay.Dock.GetLocation(), 1.0);
}

void ABTBSiegeStage::TickRecoveryClock(float DeltaSeconds)
{
    TArray<BTB::Siege::FPhaseShip> Ships;
    for (int32 Slot = 0; Slot < Bays.Num(); ++Slot)
    {
        const FHangarBay& Bay = Bays[Slot];
        const auto* Ship = Bay.Defender.Get();
        if (Ship && !Ship->IsCockpitDestroyed() && !IsDefenderDocked(Bay))
        {
            // Bay indices stay stable when a different ship docks or is lost.
            Ships.Add({Slot, true, true, Ship->GetCockpitLocation()});
        }
    }
    TArray<BTB::Siege::FPhaseFailure> Failures;
    Clock.Tick(BTB::Siege::EPhase::Returning, DeltaSeconds, Ships, Failures);
    for (const auto& Failure : Failures)
    {
        for (const auto& Ship : Ships)
        {
            if (Failure.ShipId != INDEX_NONE && Failure.ShipId != Ship.Id)
            {
                continue;
            }
            FHangarBay& Bay = Bays[Ship.Id];
            if (ABTBVehicle* Defender = Bay.Defender.Get())
            {
                const FVector Position = Defender->GetActorLocation();
                UE_LOG(LogTemp, Display,
                    TEXT("BTBSiegeStage: %s stall sample at (%.0f,%.0f,%.0f) leg %d dock=(%.0f,%.0f,%.0f) "
                        "approach=(%.0f,%.0f,%.0f) elapsed=%.1f"),
                    *Bay.Placement.Id, Position.X, Position.Y, Position.Z, Bay.RouteLeg, Bay.Dock.GetLocation().X,
                    Bay.Dock.GetLocation().Y, Bay.Dock.GetLocation().Z, Bay.Approach.X, Bay.Approach.Y,
                    Bay.Approach.Z, Bay.RecoveryElapsedSeconds);
                MarkMilestone(FString::Printf(TEXT("Recovery %s in %s"), Failure.ShipId == INDEX_NONE
                    ? TEXT("time limit exceeded") : TEXT("stalled"), *Bay.Placement.Id));
                Defender->Destroy();
                Bay.Defender.Reset();
                Bay.RouteLeg = 0;
            }
        }
    }
}

bool ABTBSiegeStage::UpdateHangarRoutes(float DeltaSeconds, bool bReturningToBase)
{
    bool bAllDocked = true;
    for (FHangarBay& Bay : Bays)
    {
        ABTBVehicle* Vehicle = Bay.Defender.Get();
        ABTBSiegeHangar* Hangar = Bay.Hangar.Get();
        if (Vehicle && (!Hangar || Vehicle->IsCockpitDestroyed()))
        {
            if (Vehicle->IsCockpitDestroyed())
            {
                FinalizeDestroyedShip(*Vehicle);
            }
            Vehicle->Destroy();
            Bay.Defender.Reset();
            Bay.RouteLeg = 0;
            Vehicle = nullptr;
        }
        if (!Hangar)
        {
            continue;
        }
        const bool bAtDock = IsDefenderDocked(Bay);
        // Unity SiegeIsland retires any live defender whose cockpit leaves the finite island.
        if (Vehicle && !bAtDock && Island.IsValid() && Island->BeyondRecovery(Vehicle->GetCockpitLocation()))
        {
            MarkMilestone(FString::Printf(TEXT("%s fell beyond the island; scrapped"), *Bay.Placement.Id));
            Vehicle->Destroy();
            Bay.Defender.Reset();
            Bay.RouteLeg = 0;
            Vehicle = nullptr;
        }
        const bool bPreviewing = Bays.IsValidIndex(PreviewHangar) && &Bay == &Bays[PreviewHangar];
        const bool bNeedsDoor = bPreviewing || (Vehicle && (bReturningToBase ? !bAtDock : Bay.RouteLeg < 2));
        Hangar->AdvanceDoor(DeltaSeconds, bNeedsDoor);
        if (!Vehicle || (bReturningToBase && bAtDock) || (!bReturningToBase && Bay.RouteLeg == 2))
        {
            continue;
        }

        bAllDocked &= AdvanceHangarFlight(Bay, DeltaSeconds, bReturningToBase);
    }
    return bAllDocked;
}

void ABTBSiegeStage::UpdateAttackerAI(float DeltaSeconds)
{
    const double Now = NowSeconds();

    // Unity turrets acquire independently of the ship's mission target. Build the defender view once.
    TArray<BTB::Combat::FTurretCandidate> DefenderCandidates;
    DefenderCandidates.Reserve(Bays.Num());
    for (int32 Slot = 0; Slot < Bays.Num(); ++Slot)
    {
        ABTBVehicle* Defender = Bays[Slot].Defender.Get();
        if (!IsValid(Defender) || Defender->IsCockpitDestroyed())
        {
            continue;
        }
        BTB::Combat::FTurretCandidate Candidate;
        Candidate.UnitId = Slot;
        Candidate.BoundsCm = Defender->GetAssembly().BoundsCm.TransformBy(Defender->GetActorTransform());
        Candidate.CockpitCm = Defender->GetCockpitLocation();
        Candidate.bHasCockpit = true;
        Candidate.bOperational = true;
        TArray<FVector> HullPoints;
        Defender->GetHullSamplePointsWorld(HullPoints);
        if (HullPoints.Num() == 6)
        {
            for (int32 Side = 0; Side < 6; ++Side)
            {
                Candidate.HullPointsCm[Side] = HullPoints[Side];
            }
            Candidate.bHasHullPoints = true;
        }
        DefenderCandidates.Add(Candidate);
    }

    for (FSiegeAttacker& Attacker : Attackers)
    {
        ABTBVehicle* Vehicle = Attacker.Vehicle;
        if (!IsValid(Vehicle) || Vehicle->IsCockpitDestroyed())
        {
            continue;
        }

        const FVector Target = GetBaseFocus();
        const double DistanceCm = FVector::Dist2D(Vehicle->GetActorLocation(), Target);
        BTB::AI::FFleetUnitView View;
        View.LocationCm = Vehicle->GetActorLocation();
        View.TargetLocationCm = Target;
        View.PreferredRangeCm = 7000.0f;
        View.FireRangeCm = AttackerFireRangeCm;
        View.bTargetVisible = DistanceCm < AttackerFireRangeCm;
        View.TimeSeconds = static_cast<float>(Now);
        View.Slot = 0;
        Vehicle->ApplyAutonomousFlight(View);

        if (Now >= Attacker.NextShotAt && DistanceCm < AttackerFireRangeCm)
        {
            const FVector Start = Vehicle->GetCockpitLocation();
            if (DeployedBase.IsValid())
            {
                const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBSiegeBaseShot), false, Vehicle);
                FHitResult Hit;
                if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Target, ECC_Visibility, Query))
                {
                    ApplySiegeImpact(Hit, BaseWeaponDamage, FVector::ZeroVector);
                    PlayShotFeedback(Start, Hit.ImpactPoint, Vehicle, &Hit);
                }
            }
            else
            {
                ApplyBaseDamage(BaseWeaponDamage);
                PlayShotFeedback(Start, Target, Vehicle);
            }
            // Temporary tuning: attackers press the core less often; turret combat is unaffected.
            Attacker.NextShotAt = Now + FMath::Max(0.2f,
                BaseWeaponIntervalSeconds * FMath::Max(1.0f, AttackerBaseAttackIntervalScale));
        }

        // Independent per-turret acquisition against the deployed defenders.
        if (!bShipCombatEnabled)
        {
            const int32 DisabledMountCount = Vehicle->GetTurretMountsLocal().Num();
            for (int32 Mount = 0; Mount < DisabledMountCount; ++Mount)
            {
                Vehicle->SetTurretTargetAvailable(Mount, false);
            }
            continue;
        }
        const int32 MountCount = Vehicle->GetTurretMountsLocal().Num();
        Attacker.TurretTargets.SetNum(MountCount, EAllowShrinking::No);
        Attacker.TurretSelectors.SetNum(MountCount);
        if (Attacker.NextTurretSearchAt.Num() != MountCount)
        {
            Attacker.NextTurretSearchAt.Init(0.0, MountCount);
        }
        if (DefenderCandidates.IsEmpty())
        {
            for (int32 Mount = 0; Mount < MountCount; ++Mount)
            {
                Vehicle->SetTurretTargetAvailable(Mount, false);
            }
            continue;
        }
        for (int32 Mount = 0; Mount < MountCount; ++Mount)
        {
            FTransform Muzzle;
            if (!Vehicle->TryGetTurretMuzzle(Mount, Muzzle))
            {
                Vehicle->SetTurretTargetAvailable(Mount, false);
                continue;
            }
            const double RangeCm = Vehicle->GetTurretWeapon(Mount).RangeCm;
            FVector SurfacePoint = FVector::ZeroVector;
            ABTBVehicle* NearestTarget = nullptr;
            if (Now >= Attacker.NextTurretSearchAt[Mount])
            {
                Attacker.NextTurretSearchAt[Mount] = Now + BTB::Siege::DefenderTurretSearchInterval;
                const auto Visibility = [this, Vehicle, &DefenderCandidates](const FVector& From, const FVector& To,
                    FVector& OutSurface)
                {
                    FHitResult Hit;
                    const FCollisionQueryParams Trace(SCENE_QUERY_STAT(SiegeAttackerSight), false, Vehicle);
                    if (!GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Trace))
                    {
                        return false;
                    }
                    for (const BTB::Combat::FTurretCandidate& Candidate : DefenderCandidates)
                    {
                        if (Bays.IsValidIndex(Candidate.UnitId) &&
                            Hit.GetActor() == Bays[Candidate.UnitId].Defender.Get())
                        {
                            OutSurface = Hit.ImpactPoint;
                            return true;
                        }
                    }
                    return false;
                };
                // Enemy shooters sample the hull but never prioritize the cockpit.
                const auto Result = Attacker.TurretSelectors[Mount].FindNearest(DefenderCandidates, INDEX_NONE,
                    Muzzle.GetLocation(), static_cast<float>(RangeCm), false, Visibility);
                if (Result.UnitId != INDEX_NONE && Bays.IsValidIndex(Result.UnitId))
                {
                    Attacker.TurretTargets[Mount] = Bays[Result.UnitId].Defender;
                    SurfacePoint = Result.SurfacePointCm;
                }
                else
                {
                    Attacker.TurretTargets[Mount].Reset();
                }
            }
            else if (Attacker.TurretTargets[Mount].IsValid())
            {
                NearestTarget = Attacker.TurretTargets[Mount].Get();
                if (NearestTarget->IsCockpitDestroyed())
                {
                    Attacker.TurretTargets[Mount].Reset();
                    NearestTarget = nullptr;
                }
                else
                {
                    FHitResult Hit;
                    const FCollisionQueryParams Query(SCENE_QUERY_STAT(SiegeAttackerSight), false, Vehicle);
                    if (GetWorld()->LineTraceSingleByChannel(Hit, Muzzle.GetLocation(),
                        NearestTarget->GetCockpitLocation(), ECC_Visibility, Query) &&
                        Hit.GetActor() == NearestTarget)
                    {
                        SurfacePoint = Hit.ImpactPoint;
                    }
                    else
                    {
                        Attacker.TurretTargets[Mount].Reset();
                        NearestTarget = nullptr;
                    }
                }
            }
            if (!NearestTarget)
            {
                NearestTarget = Attacker.TurretTargets[Mount].Get();
            }
            if (!NearestTarget)
            {
                Vehicle->SetTurretTargetAvailable(Mount, false);
                continue;
            }
            FHitResult Surface;
            Surface.ImpactPoint = SurfacePoint;
            Surface.Location = SurfacePoint;
            Surface.Component = NearestTarget->GetHull();
            if (!Vehicle->SetTurretTargetAvailable(Mount, true) ||
                !Vehicle->AimTurretAt(Mount, Surface, Muzzle) ||
                !Vehicle->IsTurretVolleyReady(Mount, Now))
            {
                continue;
            }
            FHitResult Sight;
            const FVector ToTarget = (SurfacePoint - Muzzle.GetLocation()).GetSafeNormal();
            if (!GetWorld()->LineTraceSingleByChannel(Sight, Muzzle.GetLocation(), SurfacePoint + ToTarget * 5.0,
                ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(SiegeAttackerSight), false, Vehicle)) ||
                Sight.GetActor() != NearestTarget)
            {
                Attacker.TurretTargets[Mount].Reset();
                Vehicle->SetTurretTargetAvailable(Mount, false);
                continue;
            }
            if (DefenderFire.Fire(*Vehicle, Mount, Now, FLinearColor(1.0f, 0.45f, 0.2f),
                [this](const FHitResult& Impact, float Damage, const FVector& Impulse)
                {
                    auto* Defender = Cast<ABTBVehicle>(Impact.GetActor());
                    if (Defender)
                    {
                        if (Defender->GetOwner() == this &&
                            Defender->ApplyTurretImpact(Impact.ImpactPoint, Damage, NowSeconds(), Impulse))
                        {
                            if (auto* Audio = FindCombatAudio(*GetWorld()))
                            {
                                Audio->PlaySfx(BTB::Audio::EBTBSfx::Hit, Impact.ImpactPoint);
                            }
                        }
                        return;
                    }
                    ApplySiegeImpact(Impact, Damage, Impulse);
                }))
            {
                if (auto* Audio = FindCombatAudio(*GetWorld()))
                {
                    Audio->PlaySfx(BTB::Audio::EBTBSfx::Fire, Muzzle.GetLocation());
                }
            }
        }
    }
}

void ABTBSiegeStage::ResolveDefeat(const TCHAR* Reason)
{
    if (Match.GetPhase() == BTB::Siege::EPhase::Defeat)
    {
        return;
    }

    Match.LoseBase();
    if (auto* Base = DeployedBase.Get())
    {
        Base->SetRepairActive(false);
    }
    CancelHangarPreview();
    ReleasePilot(false);
    Waves.Stop();
    ClearWeather();
    for (int32 Index = Attackers.Num() - 1; Index >= 0; --Index)
    {
        DestroyAttackerAt(Index);
    }
    if (bEnableSalvage && !bReturnCargoSaved)
    {
        SaveReturnCargoNow(false);
    }
    bReturning = false;
    Status = Reason;
    MarkMilestone(FString::Printf(TEXT("Defeat: %s"), Reason));
}

void ABTBSiegeStage::PublishCombatNotice(const BTB::Siege::FAttackerResolution& Resolution)
{
    // Only accepted resolutions reach this path, so notice counts and pending rewards describe the same kills.
    CombatNotices.Insert({Resolution.DisplayName.IsEmpty() ? Resolution.Id : Resolution.DisplayName,
        Resolution.Killer, Resolution.Reward, GetWorld()->GetRealTimeSeconds()}, 0);
    if (CombatNotices.Num() > 5)
    {
        CombatNotices.Pop(EAllowShrinking::No);
    }
    if (!Resolution.bPlayerCredit)
    {
        return;
    }
    const FString& Name = Resolution.DisplayName.IsEmpty() ? Resolution.Id : Resolution.DisplayName;
    PlayerKillNotices.Publish(Name, FString::Printf(TEXT("DESTROYED  /  +%d PENDING"), Resolution.Reward));
}

double ABTBSiegeStage::GetWaveClearAge() const
{
    const auto Phase = Match.GetPhase();
    return ReturningStartedAt >= 0.0 && (Phase == BTB::Siege::EPhase::Returning ||
        Phase == BTB::Siege::EPhase::Intermission) ? NowSeconds() - ReturningStartedAt : -1.0;
}

void ABTBSiegeStage::ApplyBaseDamage(float Amount)
{
    if (ABTBStructureActor* Base = DeployedBase.Get())
    {
        Base->ApplyModuleDamage(*Base->GetCoreComponent(), Amount);
        return;
    }
    if (Amount <= 0.0f || CoreHealth <= 0.0f)
    {
        return;
    }

    CoreHealth = FMath::Max(0.0f, CoreHealth - Amount);
}

void ABTBSiegeStage::TickInterwaveSweep(double Now)
{
    const auto Phase = Match.GetPhase();
    // The source starts one sweep per cleared wave, when refit begins.
    if (Island.IsValid() && Match.GetWave() > SweepStartedWave &&
        (Phase == BTB::Siege::EPhase::Returning || Phase == BTB::Siege::EPhase::Intermission))
    {
        const auto& Bounds = Island->GetPlayableBounds();
        if (Bounds.IsValid())
        {
            SweepStartedWave = Match.GetWave();
            Sweep.GetSettings().MinimumFragmentLifetimeSeconds = FMath::Max(0.0, SweepMinimumFragmentLifetimeSeconds);
            const FVector Min(Bounds.CenterCm.X - Bounds.HalfCm.X, Bounds.CenterCm.Y - Bounds.HalfCm.Y,
                Bounds.CenterCm.Z - 1000.0);
            const FVector Max(Bounds.CenterCm.X + Bounds.HalfCm.X, Bounds.CenterCm.Y + Bounds.HalfCm.Y,
                Bounds.CenterCm.Z + 2000.0);
            Sweep.Begin(SweepStartedWave, Now, FBox(Min, Max));
        }
    }
    if (!Sweep.IsActive())
    {
        return;
    }

    TArray<BTB::Salvage::FInterwaveCandidate> Candidates;
    for (auto It = SweepWrecks.CreateIterator(); It; ++It)
    {
        ABTBFragment* Fragment = It.Value().Fragment.Get();
        if (!IsValid(Fragment))
        {
            It.RemoveCurrent();
            continue;
        }
        BTB::Salvage::FInterwaveCandidate& Candidate = Candidates.AddDefaulted_GetRef();
        Candidate.Id = It.Key();
        Candidate.LocationCm = Fragment->GetActorLocation();
        Candidate.bEnemyWreck = true;
        Candidate.ModuleCount = Fragment->GetPartCount();
        // The shared fragment display period starts when the hull broke apart.
        Candidate.RemainingLifetimeSeconds = FMath::Max(0.0,
            Sweep.GetSettings().MinimumFragmentLifetimeSeconds - (Now - It.Value().CapturedAt));
    }

    const BTB::Salvage::FInterwaveSweepFrame Frame = Sweep.Tick(Now, Candidates);
    for (const FString& Id : Frame.RetireIds)
    {
        if (FSweepWreck* Wreck = SweepWrecks.Find(Id))
        {
            if (ABTBFragment* Fragment = Wreck->Fragment.Get())
            {
                UBTBDebrisDissolve::Retire(*Fragment);
            }
            SweepWrecks.Remove(Id);
        }
    }
}

void ABTBSiegeStage::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bInitializedOk)
    {
        return;
    }
    if (auto* Audio = FindCombatAudio(*GetWorld()))
    {
        using BTB::Audio::EScene;
        using BTB::Siege::EPhase;
        const auto AudioPhase = Match.GetPhase();
        const auto* Pilot = GetPilotedShip();
        Audio->SetScene(AudioPhase == EPhase::Battle ? EScene::Battle :
            AudioPhase == EPhase::Returning ? EScene::Returning :
            AudioPhase == EPhase::Defeat ? EScene::Defeat : EScene::Deployment,
            Pilot && Pilot->GetHull() ? Pilot->GetHull()->GetPhysicsLinearVelocity().Size() : -1.0f);
    }
    if (auto* Base = DeployedBase.Get(); Base && Island.IsValid())
    {
        Base->RefreshSupport(*Island);
    }
    else if (Base)
    {
        Base->RefreshSupport([](const FVector&) { return true; });
    }

    if (!IsBaseAlive() && Match.GetPhase() != BTB::Siege::EPhase::Defeat)
    {
        ResolveDefeat(TEXT("Base core destroyed."));
        return;
    }

    // The source ends the battle when the deployed core follows its island into the void.
    if (Match.GetPhase() != BTB::Siege::EPhase::Defeat && Island.IsValid() && Island->IsGenerated())
    {
        const UStaticMeshComponent* Core = DeployedBase.IsValid() ? DeployedBase->GetCoreComponent() : nullptr;
        if (Core && Island->BeyondRecovery(Core->GetComponentLocation()))
        {
            ResolveDefeat(TEXT("The base core fell beyond the island."));
            return;
        }
    }

    const double Now = NowSeconds();
    TickInterwaveSweep(Now);
    if (bEnableSalvage)
    {
        Salvage->UpdateCollection(DeltaSeconds);
    }
    if (Match.GetPhase() != BTB::Siege::EPhase::Battle)
    {
        DefenderFire.Reset();
    }
    switch (Match.GetPhase())
    {
    case BTB::Siege::EPhase::Deployment:
        UpdateHangarRoutes(DeltaSeconds, true);
        break;
    case BTB::Siege::EPhase::Battle:
    {
        TickWeather(Now);
        if (Match.GetPhase() != BTB::Siege::EPhase::Battle)
        {
            break;
        }
        DefenderFire.Tick(*GetWorld(), Now);
        UpdateDefenderAI(DeltaSeconds);
        UpdateAttackerAI(DeltaSeconds);

        TArray<BTB::Siege::FAttackerSnapshot> Snapshots;
        BuildSnapshots(Snapshots);
        const BTB::Siege::FWaveFrame Frame = Waves.Tick(Now, Match, AttackerOptions, INDEX_NONE,
            true, Snapshots);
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
                if (!Resolution.bStranded)
                {
                    PublishCombatNotice(Resolution);
                }
                DestroyAttackerAt(Index);
            }
        }

        bool bAnyAllyCanAct = false;
        for (const FHangarBay& Bay : Bays)
        {
            if (Bay.Defender.IsValid() && !Bay.Defender->IsCockpitDestroyed())
            {
                bAnyAllyCanAct = true;
                break;
            }
        }
        if (Waves.CheckStalemate(Now, Match, Snapshots, bAnyAllyCanAct, 5.0f))
        {
            for (int32 Index = Attackers.Num() - 1; Index >= 0; --Index)
            {
                DestroyAttackerAt(Index);
            }
        }

        if (Match.GetPhase() == BTB::Siege::EPhase::Battle)
        {
            TArray<BTB::Siege::FPhaseFailure> Failures;
            if (Clock.Tick(Match.GetPhase(), DeltaSeconds, {}, Failures))
            {
                ResolveDefeat(TEXT("The battle deadline expired."));
            }
        }
        break;
    }
    case BTB::Siege::EPhase::Returning:
    {
        if (!bReturning)
        {
            bReturning = true;
            ReturningStartedAt = Now;
            int32 NextCruiseLayer = 0;
            for (FHangarBay& Bay : Bays)
            {
                Bay.RecoveryElapsedSeconds = 0.0;
                Bay.RecoveryDisabledSeconds = 0.0;
                Bay.RecoveryProgressAnchor = FVector::ZeroVector;
                Bay.RecoveryProgressSeconds = 0.0;
                Bay.RecoveryReplanAt = 0.0;
                Bay.RecoveryCruiseLayer = 0;
                if (ABTBVehicle* Defender = Bay.Defender.Get())
                {
                    const FVector Position = Defender->GetActorLocation();
                    // A ship still in launch (RouteLeg 0/1) returns through the existing corridor legs:
                    // leg 1 docks straight back down the approach column it was climbing, which is the
                    // same path the source used before swept return routes existed.
                    if (Bay.RouteLeg == 2)
                    {
                        // The column above the approach is the same airspace the launch just cleared.
                        if (FVector::DistSquared2D(Position, Bay.Approach) <= FMath::Square(100.0))
                        {
                            ClearRecoveryRoute(Bay);
                        }
                        else
                        {
                            Bay.RecoveryCruiseLayer = NextCruiseLayer++;
                            Bay.RecoveryProgressAnchor = Position;
                            if (!PlanReturnRoute(Bay, Now, false))
                            {
                                BuildFallbackReturnRoute(Bay, *Defender, Now);
                            }
                        }
                    }
                    else if (Bay.RouteLeg != 4)
                    {
                        ClearRecoveryRoute(Bay);
                    }
                    for (int32 Mount = 0; Mount < Defender->GetTurretMountsLocal().Num(); ++Mount)
                    {
                        Defender->SetTurretTargetAvailable(Mount, false);
                    }
                }
                else
                {
                    ClearRecoveryRoute(Bay);
                    Bay.RouteLeg = 0;
                }
            }
            Status = TEXT("Wave cleared; ships returning to their bays.");
            MarkMilestone(TEXT("Wave cleared: returning"));
        }
        const bool bSalvageGrace = !bEnableSalvage || Now - ReturningStartedAt >= SalvageReturnGraceSeconds;
        TickRecoveryClock(DeltaSeconds);
        // Always advance ship recovery during the salvage grace period. The global deadline also
        // bounds obstructed collectors; otherwise all ships can dock while settlement waits forever.
        const bool bAllDocked = UpdateHangarRoutes(DeltaSeconds, true);
        if (bEnableSalvage && Clock.GetRemainingSeconds() <= 0.0)
        {
            Salvage->FinishRecovery();
        }
        if (bSalvageGrace && bAllDocked && (!bEnableSalvage || AreSalvageBotsIdle()) &&
            Match.CompleteReturn())
        {
            if (bEnableSalvage)
            {
                Salvage->FinishRecovery();
            }
            if (auto* Base = DeployedBase.Get())
            {
                Base->SetRepairActive(false);
            }
            ++ReturnSettlements;
            bReturning = false;
            Clock.Reset();
            if (bEnableSalvage && !bReturnCargoSaved)
            {
                SaveReturnCargoNow(true);
            }
            AutoWaveAt = bAutoAdvanceWaves ? Now + AutoAdvanceSeconds : -1.0;
            Status = RepairFleetBetweenWaves();
            MarkMilestone(FString::Printf(TEXT("Return settled: %lld coins"), Match.GetCoins()));
        }
        break;
    }
    case BTB::Siege::EPhase::Intermission:
    {
        UpdateHangarRoutes(DeltaSeconds, true);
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
    PlayerKillNotices.Advance(GetWorld()->GetRealTimeSeconds());
    if (Match.GetPhase() == BTB::Siege::EPhase::Returning && !PilotedShip.IsExplicitlyNull())
    {
        // GetPilotedShip is Battle-only, so read the outgoing pilot from the stored handle.
        const ABTBVehicle* PreviousPilot = PilotedShip.Get();
        RefitPriorityBay = PreviousPilot ? Bays.IndexOfByPredicate([PreviousPilot](const FHangarBay& Bay)
        {
            return Bay.Defender.Get() == PreviousPilot;
        }) : INDEX_NONE;
        ReleasePilot(false);
        if (auto* Controller = GetWorld()->GetFirstPlayerController())
        {
            if (auto* HUD = Controller->GetHUD<ABTBSiegeHUD>())
            {
                HUD->CloseTools();
            }
        }
    }
    else if (!GetPilotedShip() && !PilotedShip.IsExplicitlyNull())
    {
        ReleasePilot(false);
    }
    HoldViewIfFocusLost();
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

int32 ABTBSiegeStage::GetSalvageHoldCount() const
{
    return Salvage->GetHoldCount();
}

int32 ABTBSiegeStage::GetSalvageBotCount() const
{
    return Salvage->GetBotCount();
}

int32 ABTBSiegeStage::GetSalvageDropCount() const
{
    return Salvage->GetDropCount();
}

int32 ABTBSiegeStage::GetSalvageDeliveries() const
{
    return Salvage->GetDeliveries();
}

TConstArrayView<TObjectPtr<ABTBLootDrop>> ABTBSiegeStage::GetLootDrops() const
{
    return Salvage->GetDrops();
}

bool ABTBSiegeStage::AreSalvageBotsIdle() const
{
    return Salvage->AreBotsIdle();
}
