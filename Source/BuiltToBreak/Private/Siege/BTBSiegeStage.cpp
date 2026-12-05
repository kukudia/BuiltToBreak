// Runs the match against the selected level’s authored base and hangars.
#include "Siege/BTBSiegeStage.h"

#include "BTBAudioSubsystem.h"
#include "Components/LineBatchComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Bots/BTBCollectionBot.h"
#include "Design/DesignStore.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/CargoPersistence.h"
#include "Sim/BTBVehicle.h"
#include "Sim/BTBSimulationSubsystem.h"
#include "Sim/FleetPilot.h"
#include "Siege/Hangars/BTBSiegeHangar.h"
#include "Siege/BaseDesign.h"
#include "Siege/BTBStructureActor.h"
#include "Sim/BTBHullBody.h"

namespace
{
constexpr int32 MaxCombatLines = 384;

UBTBAudioSubsystem* FindCombatAudio(const UWorld& World)
{
    UGameInstance* GameInstance = World.GetGameInstance();
    return GameInstance ? GameInstance->GetSubsystem<UBTBAudioSubsystem>() : nullptr;
}

FString ResolveSiegeProjectPath(const FString& Path)
{
    return FPaths::IsRelative(Path) ? FPaths::ProjectDir() / Path : Path;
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
    CombatLines = CreateDefaultSubobject<ULineBatchComponent>(TEXT("CombatLines"));
    CombatLines->SetupAttachment(Root);
    CombatLines->bUseEditorCompositing = false;

    DefenderDesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    AttackerDesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    CatalogFile.FilePath = TEXT("Config/DesignParts.json");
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
    ClearWeather();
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
    Super::EndPlay(EndPlayReason);
}

void ABTBSiegeStage::ClearWeather()
{
    Weather.Clear();
    WeatherView.Clear();
}

void ABTBSiegeStage::TickWeather(double Now)
{
    WeatherView.Apply(*this, Weather, Weather.Tick(Now, GetBaseFocus()));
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
    if (!BTB::Design::FDesignStore::LoadCatalog(ResolveSiegeProjectPath(CatalogFile.FilePath), Catalog, OutError))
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
    DefenderBounds = DefenderBody.BoundsCm;

    BTB::Siege::FSiegeMatchSettings MatchSettings;
    MatchSettings.InitialCoins = StartingCoins;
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
    const bool bBaseReady = BaseDesignFile.FilePath.IsEmpty()
        ? ReadBaseLayout(OutError) : DeployBaseDesign(Catalog, OutError);
    if (!bBaseReady)
    {
        Status = OutError;
        return false;
    }
    StartedAt = NowSeconds();
    bInitializedOk = true;
    if (DefenderDisplayName.IsEmpty())
    {
        DefenderDisplayName = FPaths::GetCleanFilename(DefenderDesignFile.FilePath);
        DefenderDisplayName.RemoveFromEnd(TEXT(".design.json"));
    }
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
    return Base && IsBaseAlive()
        ? Base->GetRepairQuote(BaseRepairCoinsPerHealth, BaseReplacementValue, BaseReferenceModuleCount) : 0;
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
    if (Price == 0)
    {
        OutStatus = TEXT("The base does not need repairs.");
        return false;
    }
    if (!Match.CanAfford(Price))
    {
        OutStatus = FString::Printf(TEXT("Base repair needs %lld coins."), Price);
        return false;
    }
    if (!Base->HasSpaceToRepair())
    {
        OutStatus = TEXT("Clear ships or wreckage from the damaged modules before repair.");
        return false;
    }
    if (!Match.TrySpend(Price))
    {
        return false;
    }
    Base->RestoreModules();
    OutStatus = FString::Printf(TEXT("Base repaired for %lld coins."), Price);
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
    TArray<FHangarBay> NewBays;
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
    int64 ReplacementValue = 0;
    int32 ReferenceModuleCount = 0;
    for (const BTB::Design::FDesignPart& Part : Design.Parts)
    {
        const auto* Placement = Hangars.FindByPredicate([&Part](const auto& Hangar)
        {
            return Hangar.Id.Equals(Part.Id, ESearchCase::CaseSensitive);
        });
        if (!Placement)
        {
            const FVector Size = Part.LocalTransform.GetScale3D();
            ReplacementValue += FMath::RoundToInt64(Size.X * Size.Y * Size.Z * BaseCoinsPerCell(Part));
            ++ReferenceModuleCount;
            const auto* Definition = Catalog.FindByPredicate([&Part](const auto& Entry) { return Entry.Id == Part.TypeId; });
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
            Base->AddModule(Part.LocalTransform, Definition->MaxDurability, bCore, *Mesh, Finish);
            continue;
        }
        ReplacementValue += BTB::Siege::HangarShellCost(*Placement);
        ReferenceModuleCount += 1 + BTB::Siege::HangarTileCount(Placement->Size, Placement->Entrance);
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
        FHangarBay& Bay = NewBays.AddDefaulted_GetRef();
        Bay.Placement = Hangar->GetPlacement();
        Bay.Hangar = Hangar;
    }

    // Built arenas still contain the editable preview. Hide its tagged modules only after the
    // replacement has initialized, leaving the arena environment and ground in place.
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
        if (Actor->IsA<ABTBSiegeHangar>())
        {
            Actor->SetActorHiddenInGame(true);
            Actor->SetActorEnableCollision(false);
        }
    }

    DeployedBase = Base;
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
    BaseReferenceModuleCount = ReferenceModuleCount;
    Bays = MoveTemp(NewBays);
    MarkMilestone(FString::Printf(TEXT("Deployed base %s with %d modules"), *Design.Id, Base->GetModuleCount()));
    return true;
}

bool ABTBSiegeStage::ReadBaseLayout(FString& OutError)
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

    for (int32 Index = 0; Index < Hangars.Num(); ++Index)
    {
        FHangarBay& Bay = Bays.AddDefaulted_GetRef();
        Bay.Placement = MoveTemp(Placements[Index]);
        Bay.Hangar = Hangars[Index];
    }
    return true;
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
        Slot.bOccupied = Bay.Defender.IsValid();
        Slot.bHasHangar = true;
        Slot.bOperational = Bay.Hangar.IsValid();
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

    const FTransform Dock = BTB::Siege::GetHangarDockTransform(Bays[Slot].Hangar->GetActorTransform(),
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

    FHangarBay& Bay = Bays[Slot];
    Bay.Defender = Vehicle;
    Bay.Dock = Dock;
    Bay.Approach = Bay.Hangar->GetApproachLocation(Dock.GetLocation());
    Vehicle->GetHull()->SetSimulatePhysics(false);
    if (bEnableSalvage && !bSalvageInitialized)
    {
        InitializeSalvage(Vehicle);
    }
    Status = FString::Printf(TEXT("Deployed defender in %s for %lld coins"), *Bays[Slot].Placement.Id, Price);
    MarkMilestone(Status);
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

    // A previous wave's snapshot cannot settle cargo picked up or lost in this wave.
    bReturnCargoSaved = false;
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
    Clock.BeginBattle(WaveSpawnDelaySeconds);
    bReturning = false;
    for (FHangarBay& Bay : Bays)
    {
        Bay.bLaunchedThisWave = false;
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
    Params.OverrideLevel = GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ABTBVehicle* Vehicle = GetWorld()->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), Location, Rotation, Params);
    if (!Vehicle)
    {
        OutError = TEXT("Could not spawn a siege vehicle.");
        return nullptr;
    }

    Vehicle->DesignFile.FilePath = DesignPath;
    Vehicle->PartCatalogFile.FilePath = CatalogFile.FilePath;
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
        // Only a real defeat converts a wreck; a stalemate release must not spray salvage.
        if (bEnableSalvage && Attackers[Index].Vehicle->IsCockpitDestroyed())
        {
            SpawnWreckLoot(Attackers[Index].Vehicle);
        }
        if (Attackers[Index].Vehicle->IsCockpitDestroyed())
        {
            FinalizeDestroyedShip(*Attackers[Index].Vehicle);
        }
        Attackers[Index].Vehicle->Destroy();
    }
    Attackers.RemoveAt(Index);
}

void ABTBSiegeStage::PlayShotFeedback(const FVector& Start, const FVector& End, bool bDefender, bool bPartDestroyed)
{
    if (CombatLines->BatchedLines.Num() + 4 > MaxCombatLines)
    {
        return;
    }

    const FLinearColor Color = bDefender ? FLinearColor(0.29f, 0.87f, 1.0f) : FLinearColor(1.0f, 0.32f, 0.10f);
    const FVector Beam = (End - Start).GetSafeNormal();
    FVector Right, Up;
    Beam.FindBestAxisVectors(Right, Up);
    const float SparkRadius = bPartDestroyed ? 230.0f : 110.0f;
    FBatchedLine Lines[] = {
        {Start, End, Color, 0.14f, 21.0f, SDPG_World},
        {End - Right * SparkRadius, End + Right * SparkRadius, Color, 0.20f, 18.0f, SDPG_World},
        {End - Up * SparkRadius, End + Up * SparkRadius, FLinearColor::White, 0.20f, 14.0f, SDPG_World},
        {End, End - Beam * SparkRadius, FLinearColor::White, 0.20f, 18.0f, SDPG_World}
    };
    CombatLines->DrawLines(Lines);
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
    for (ABTBCollectionBot* Bot : CollectionBots)
    {
        if (IsValid(Bot))
        {
            Bot->Destroy();
        }
    }
    for (ABTBLootDrop* Drop : LootDrops)
    {
        if (IsValid(Drop))
        {
            Drop->Destroy();
        }
    }
    SalvageHolds.Reset();
    CollectionBots.Reset();
    LootDrops.Reset();
    SalvageDropSerial = 0;
    SalvageSettings = BTB::Salvage::FSalvageSettings::FromUnityDefaults();
    if (SalvageSpecialPartChanceOverride >= 0.0f)
    {
        SalvageSettings.SpecialPartChance = FMath::Clamp(SalvageSpecialPartChanceOverride, 0.0f, 1.0f);
    }
    FString Error;
    BTB::Design::FDesignDocument Design;
    if (!BTB::Design::FDesignStore::LoadCatalog(ResolveSiegeProjectPath(CatalogFile.FilePath), SalvageCatalog, Error) ||
        !BTB::Design::FDesignStore::Load(ResolveSiegeProjectPath(DefenderDesignFile.FilePath), SalvageCatalog,
            Design, Error))
    {
        UE_LOG(LogTemp, Warning, TEXT("BTBSiegeStage: salvage disabled: %s"), *Error);
        return;
    }

    BTB::Bots::FCollectionBotConfig BotConfig;
    BotConfig.TargetRangeCm = 6000.0f;
    BotConfig.FindTargetIntervalSeconds = 0.5f;
    BotConfig.PickupDistanceCm = 120.0f;
    BotConfig.MissionTimeoutSeconds = 45.0f;
    BotConfig.bRequiresPower = true;

    for (int32 PartIndex = 0; PartIndex < Design.Parts.Num(); ++PartIndex)
    {
        const BTB::Design::FDesignPart& Part = Design.Parts[PartIndex];
        const FString Path = Part.ResourcePath;
        BTB::Salvage::ECargoKind Kind = BTB::Salvage::ECargoKind::Coins;
        int32 Capacity = 0;
        bool bIsHold = true;
        if (Path.EndsWith(TEXT("CargoHold.prefab"), ESearchCase::IgnoreCase))
        {
            Kind = BTB::Salvage::ECargoKind::SpecialPart;
            Capacity = 8;
        }
        else if (Path.EndsWith(TEXT("CoinHold.prefab"), ESearchCase::IgnoreCase))
        {
            Kind = BTB::Salvage::ECargoKind::Coins;
            Capacity = 100;
        }
        else if (Path.EndsWith(TEXT("TechnologyHold.prefab"), ESearchCase::IgnoreCase))
        {
            Kind = BTB::Salvage::ECargoKind::Technology;
            Capacity = 100;
        }
        else
        {
            bIsHold = false;
        }

        if (bIsHold)
        {
            FSalvageHoldBinding& Binding = SalvageHolds.AddDefaulted_GetRef();
            Binding.PartId = Part.Id;
            Binding.LocalOffset = Part.LocalTransform.GetLocation();
            Binding.PartIndex = PartIndex;
            Binding.Hold = MakeUnique<BTB::Salvage::FCargoHold>(Kind, Capacity, true);
            if (Part.Cargo.IsSet())
            {
                // Restoring a saved hold precedes power checks, which only govern new intake.
                Binding.Hold->Restore(Part.Cargo.GetValue());
            }
            continue;
        }

        if (!Path.EndsWith(TEXT("CollectionBotContainer.prefab"), ESearchCase::IgnoreCase))
        {
            continue;
        }

        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const FVector HomeOffset = Part.LocalTransform.GetLocation() + FVector(0.0f, 0.0f, 200.0f);
        const FVector Home = Defender->GetActorTransform().TransformPosition(HomeOffset);
        ABTBCollectionBot* Bot = GetWorld()->SpawnActor<ABTBCollectionBot>(ABTBCollectionBot::StaticClass(), Home,
            Defender->GetActorRotation(), Params);
        if (!Bot)
        {
            continue;
        }
        if (BotPartIndex == INDEX_NONE)
        {
            BotPartIndex = PartIndex;
        }
        Bot->Initialize(this, Defender, HomeOffset, BotConfig,
            FString::Printf(TEXT("bot-%d"), CollectionBots.Num()));
        CollectionBots.Add(Bot);
    }

    MarkMilestone(FString::Printf(TEXT("Salvage initialized: %d holds, %d bots"), SalvageHolds.Num(),
        CollectionBots.Num()));
}

ABTBVehicle* ABTBSiegeStage::FindSalvageDefender() const
{
    for (const FHangarBay& Bay : Bays)
    {
        if (Bay.Defender.IsValid())
        {
            return Bay.Defender.Get();
        }
    }
    return nullptr;
}

ABTBLootDrop* ABTBSiegeStage::FindLootDrop(const FString& DropId) const
{
    for (ABTBLootDrop* Drop : LootDrops)
    {
        if (IsValid(Drop) && Drop->GetDropId() == DropId)
        {
            return Drop;
        }
    }
    return nullptr;
}

int32 ABTBSiegeStage::FindSalvagePowerNode(const ABTBVehicle& Vehicle, int32 PartIndex)
{
    // Fracture compacts the live power array, while the design part indices stay stable.
    return Vehicle.GetPowerNodes().IndexOfByPredicate([PartIndex](const BTB::Power::FPowerNode& Node)
    {
        return Node.PartIndex == PartIndex;
    });
}

void ABTBSiegeStage::ApplySalvagePower()
{
    ABTBVehicle* Defender = FindSalvageDefender();
    UBTBSimulationSubsystem* Simulation = GetWorld() ? GetWorld()->GetSubsystem<UBTBSimulationSubsystem>() : nullptr;
    const bool bAlive = Defender && !Defender->IsCockpitDestroyed();
    TConstArrayView<BTB::Power::FPowerNodeState> States;
    if (Simulation && Defender)
    {
        States = Simulation->GetPowerStates(Defender->GetUnit());
    }

    for (FSalvageHoldBinding& Binding : SalvageHolds)
    {
        const bool bRetained = bAlive && Defender->IsPartAlive(Binding.PartIndex);
        const int32 Node = bRetained ? FindSalvagePowerNode(*Defender, Binding.PartIndex) : INDEX_NONE;
        Binding.Hold->SetOperational(States.IsValidIndex(Node) && States[Node].bWorking);
        if (States.IsValidIndex(Node))
        {
            Simulation->SetLoadRequested(Defender->GetUnit(), Node, Binding.Hold->GetReservedCount() > 0);
        }
    }

    const int32 BotNode = bAlive ? FindSalvagePowerNode(*Defender, BotPartIndex) : INDEX_NONE;
    if (States.IsValidIndex(BotNode))
    {
        bool bAnyBotWorking = false;
        for (const ABTBCollectionBot* Bot : CollectionBots)
        {
            if (IsValid(Bot) && (!Bot->IsDocked() || Bot->GetMission().HasTarget()))
            {
                bAnyBotWorking = true;
                break;
            }
        }
        Simulation->SetLoadRequested(Defender->GetUnit(), BotNode, bAnyBotWorking);
    }
}

void ABTBSiegeStage::TickSalvage(float DeltaSeconds)
{
    if (!bSalvageInitialized)
    {
        return;
    }

    ApplySalvagePower();
    ABTBVehicle* Defender = FindSalvageDefender();
    if (!Defender)
    {
        return;
    }

    const FTransform DefenderTransform = Defender->GetActorTransform();
    for (int32 Index = LootDrops.Num() - 1; Index >= 0; --Index)
    {
        ABTBLootDrop* Drop = LootDrops[Index];
        if (!IsValid(Drop) || Drop->IsConsumed())
        {
            LootDrops.RemoveAt(Index);
            continue;
        }
        if (Drop->IsCarried() || !Drop->IsAvailable() ||
            Drop->GetItem().Kind == BTB::Salvage::ECargoKind::SpecialPart)
        {
            continue;
        }

        FSalvageHoldBinding* Best = nullptr;
        FVector BestPosition = FVector::ZeroVector;
        float BestDistanceSquared = SalvageAttractRangeCm * SalvageAttractRangeCm;
        for (FSalvageHoldBinding& Binding : SalvageHolds)
        {
            if (!Defender->IsPartAlive(Binding.PartIndex) || Binding.Hold->GetKind() != Drop->GetItem().Kind ||
                !Binding.Hold->CanReceive(Drop->GetItem(), Drop->GetDropId()))
            {
                continue;
            }
            const FVector HoldPosition = DefenderTransform.TransformPosition(Binding.LocalOffset);
            const float DistanceSquared = static_cast<float>(FVector::DistSquared(HoldPosition, Drop->GetActorLocation()));
            if (DistanceSquared < BestDistanceSquared)
            {
                BestDistanceSquared = DistanceSquared;
                Best = &Binding;
                BestPosition = HoldPosition;
            }
        }

        if (!Best)
        {
            continue;
        }

        // A packet reserves before power, exactly like the source attraction path; the hold powers up on the
        // next rebuild and only then accepts the store.
        if (!Best->Hold->IsReservedBy(Drop->GetDropId()))
        {
            Best->Hold->Reserve(Drop->GetItem(), Drop->GetDropId());
        }
        if (!Best->Hold->IsOperational())
        {
            continue;
        }

        Drop->StopScatter();
        const FVector Moved = FMath::VInterpConstantTo(Drop->GetActorLocation(), BestPosition, DeltaSeconds, 1200.0f);
        Drop->SetActorLocation(Moved);
        if (FVector::DistSquared(Moved, BestPosition) <= 900.0f)
        {
            if (Best->Hold->Store(Drop->GetItem(), Drop->GetDropId()) > 0)
            {
                Best->Hold->ReleaseReservation(Drop->GetDropId());
                Drop->Consume();
                LootDrops.RemoveAt(Index);
            }
        }
    }
}

void ABTBSiegeStage::SpawnWreckLoot(ABTBVehicle* Attacker)
{
    if (!Attacker || SalvageMaximumDrops <= 0)
    {
        return;
    }

    const BTB::Design::FDesignDocument& Design = Attacker->GetDesign();
    for (int32 PartIndex = 0; PartIndex < Design.Parts.Num() && LootDrops.Num() < SalvageMaximumDrops; ++PartIndex)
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
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        ABTBLootDrop* Drop = GetWorld()->SpawnActor<ABTBLootDrop>(ABTBLootDrop::StaticClass(), Position,
            FRotator::ZeroRotator, Params);
        if (Drop)
        {
            Drop->Initialize(Conversion.Drop, this, Position, ++SalvageDropSerial);
            LootDrops.Add(Drop);
        }
    }
    MarkMilestone(FString::Printf(TEXT("Wreck salvaged: %d packets"), LootDrops.Num()));
}

int32 ABTBSiegeStage::GetSalvageDropCount() const
{
    int32 Count = 0;
    for (const ABTBLootDrop* Drop : LootDrops)
    {
        Count += IsValid(Drop) && !Drop->IsConsumed() ? 1 : 0;
    }
    return Count;
}

int32 ABTBSiegeStage::GetSalvageStoredSpecialCount() const
{
    return CountRetainedCargo(BTB::Salvage::ECargoKind::SpecialPart);
}

int32 ABTBSiegeStage::GetSalvageStoredCoinCount() const
{
    return CountRetainedCargo(BTB::Salvage::ECargoKind::Coins);
}

int32 ABTBSiegeStage::CountRetainedCargo(BTB::Salvage::ECargoKind Kind) const
{
    const ABTBVehicle* Defender = FindSalvageDefender();
    if (!Defender || Defender->IsCockpitDestroyed())
    {
        return 0;
    }

    int32 Count = 0;
    for (const FSalvageHoldBinding& Binding : SalvageHolds)
    {
        if (!Defender->IsPartAlive(Binding.PartIndex) || Binding.Hold->GetKind() != Kind)
        {
            continue;
        }
        for (const BTB::Salvage::FCargoItem& Item : Binding.Hold->GetContents())
        {
            Count += Item.Amount;
        }
    }
    return Count;
}

int32 ABTBSiegeStage::GetSalvageDeliveries() const
{
    int32 Count = 0;
    for (const ABTBCollectionBot* Bot : CollectionBots)
    {
        Count += IsValid(Bot) ? Bot->GetDeliveries() : 0;
    }
    return Count;
}

const FString& ABTBSiegeStage::GetSalvageOwnerId() const
{
    static const FString OwnerId = TEXT("defender");
    return OwnerId;
}

bool ABTBSiegeStage::IsSalvageOwnerOperational() const
{
    const ABTBVehicle* Defender = FindSalvageDefender();
    return Defender && !Defender->IsCockpitDestroyed();
}

FVector ABTBSiegeStage::GetSalvageDefenderLocation() const
{
    const ABTBVehicle* Defender = FindSalvageDefender();
    return Defender ? Defender->GetActorLocation() : GetActorLocation();
}

bool ABTBSiegeStage::IsBotPowered() const
{
    const ABTBVehicle* Defender = FindSalvageDefender();
    if (!Defender || Defender->IsCockpitDestroyed())
    {
        return false;
    }
    UBTBSimulationSubsystem* Simulation = GetWorld() ? GetWorld()->GetSubsystem<UBTBSimulationSubsystem>() : nullptr;
    if (Simulation)
    {
        const int32 Node = FindSalvagePowerNode(*Defender, BotPartIndex);
        const TConstArrayView<BTB::Power::FPowerNodeState> States = Simulation->GetPowerStates(Defender->GetUnit());
        return States.IsValidIndex(Node) && States[Node].bWorking;
    }
    return false;
}

bool ABTBSiegeStage::AreSalvageBotsIdle() const
{
    for (const ABTBCollectionBot* Bot : CollectionBots)
    {
        if (!IsValid(Bot))
        {
            continue;
        }
        if (!Bot->IsDocked() || Bot->GetMission().HasTarget())
        {
            return false;
        }
    }

    // Do not settle the return while a reachable special part still waits for a collector; otherwise the
    // settlement can beat the next scan interval and silently lose loot.
    const ABTBVehicle* Defender = FindSalvageDefender();
    if (!Defender)
    {
        return true;
    }
    bool bHasCapacity = false;
    for (const FSalvageHoldBinding& Binding : SalvageHolds)
    {
        if (Binding.Hold->GetKind() == BTB::Salvage::ECargoKind::SpecialPart && Binding.Hold->GetFree() > 0)
        {
            bHasCapacity = true;
            break;
        }
    }
    if (!bHasCapacity)
    {
        return true;
    }

    const FVector Home = Defender->GetActorLocation();
    for (const ABTBLootDrop* Drop : LootDrops)
    {
        if (!IsValid(Drop) || Drop->IsConsumed() || !Drop->IsAvailable() ||
            Drop->GetItem().Kind != BTB::Salvage::ECargoKind::SpecialPart)
        {
            continue;
        }
        if (FVector::DistSquared(Drop->GetActorLocation(), Home) <= 6000.0f * 6000.0f)
        {
            return false;
        }
    }
    return true;
}

void ABTBSiegeStage::BuildBotMissionViews(const FString& BotId, TArray<BTB::Bots::FBotLootView>& OutLoot,
    TArray<BTB::Bots::FBotHoldView>& OutHolds) const
{
    OutLoot.Reset();
    OutHolds.Reset();
    for (const ABTBLootDrop* Drop : LootDrops)
    {
        if (!IsValid(Drop) || Drop->IsConsumed())
        {
            continue;
        }
        BTB::Bots::FBotLootView& View = OutLoot.AddDefaulted_GetRef();
        View.Id = Drop->GetDropId();
        View.Position = Drop->GetActorLocation();
        View.Kind = Drop->GetItem().Kind;
        View.bAvailable = Drop->IsAvailable();
        View.bCarried = Drop->IsCarried();
        View.bClaimedByMe = Drop->IsClaimedBy(BotId);
        View.Amount = Drop->GetItem().Amount;
    }

    const ABTBVehicle* Defender = FindSalvageDefender();
    const FTransform DefenderTransform = Defender ? Defender->GetActorTransform() : FTransform::Identity;
    for (const FSalvageHoldBinding& Binding : SalvageHolds)
    {
        BTB::Bots::FBotHoldView& View = OutHolds.AddDefaulted_GetRef();
        View.Id = Binding.PartId;
        View.OwnerId = GetSalvageOwnerId();
        View.Position = DefenderTransform.TransformPosition(Binding.LocalOffset);
        View.bOperational = Binding.Hold->IsOperational();
        View.Kind = Binding.Hold->GetKind();
        View.Free = Binding.Hold->GetFree();
    }
}

bool ABTBSiegeStage::TryClaimLoot(const FString& DropId, const FString& HoldId, const FString& BotId)
{
    ABTBLootDrop* Drop = FindLootDrop(DropId);
    if (!Drop || !Drop->IsAvailable())
    {
        return false;
    }

    FSalvageHoldBinding* Binding = SalvageHolds.FindByPredicate(
        [&HoldId](const FSalvageHoldBinding& Candidate) { return Candidate.PartId == HoldId; });
    if (!Binding || !Binding->Hold->Reserve(Drop->GetItem(), DropId))
    {
        return false;
    }
    if (!Drop->Claim(BotId, HoldId))
    {
        Binding->Hold->ReleaseReservation(DropId);
        return false;
    }
    return true;
}

void ABTBSiegeStage::ReleaseBotClaims(const FString& BotId)
{
    for (ABTBLootDrop* Drop : LootDrops)
    {
        if (!IsValid(Drop) || Drop->IsConsumed() || !Drop->IsClaimedBy(BotId))
        {
            continue;
        }
        for (FSalvageHoldBinding& Binding : SalvageHolds)
        {
            Binding.Hold->ReleaseReservation(Drop->GetDropId());
        }
        Drop->ReleaseClaim();
    }
}

void ABTBSiegeStage::CarryLoot(const FString& DropId, AActor* Carrier)
{
    if (ABTBLootDrop* Drop = FindLootDrop(DropId))
    {
        Drop->Carry(Carrier);
    }
}

int32 ABTBSiegeStage::DeliverBotCargo(const FString& DropId, const FString& HoldId)
{
    ABTBLootDrop* Drop = FindLootDrop(DropId);
    FSalvageHoldBinding* Binding = SalvageHolds.FindByPredicate(
        [&HoldId](const FSalvageHoldBinding& Candidate) { return Candidate.PartId == HoldId; });
    if (!Drop || Drop->IsConsumed() || !Binding)
    {
        return 0;
    }

    // An unpowered hold keeps the claim and reservation so the bot retries after the next power rebuild.
    if (!Binding->Hold->IsOperational())
    {
        return 0;
    }

    const int32 Stored = Binding->Hold->Store(Drop->GetItem(), DropId);
    Binding->Hold->ReleaseReservation(DropId);
    if (Stored <= 0)
    {
        Drop->ReleaseClaim();
        return 0;
    }

    const int32 Remaining = Drop->GetItem().Amount - Stored;
    if (Remaining > 0)
    {
        Drop->DeliverPartial(Remaining);
    }
    else
    {
        Drop->Consume();
    }
    return Stored;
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

void ABTBSiegeStage::SpawnSalvageDropForTest(const FVector& Position, bool bSpecialPart)
{
    BTB::Salvage::FCargoItem Item;
    Item.Kind = bSpecialPart ? BTB::Salvage::ECargoKind::SpecialPart : BTB::Salvage::ECargoKind::Coins;
    Item.ResourcePath = bSpecialPart ? TEXT("Blocks/Turret") : FString();
    Item.Amount = bSpecialPart ? 1 : 2;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ABTBLootDrop* Drop = GetWorld()->SpawnActor<ABTBLootDrop>(ABTBLootDrop::StaticClass(), Position,
        FRotator::ZeroRotator, Params);
    if (Drop)
    {
        Drop->Initialize(Item, this, Position, ++SalvageDropSerial);
        LootDrops.Add(Drop);
    }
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

    ABTBVehicle* Defender = FindSalvageDefender();
    const bool bAlive = Defender && !Defender->IsCockpitDestroyed();
    TArray<BTB::Salvage::FCargoOwnerRecord> Records;
    Records.Reserve(SalvageHolds.Num());
    for (const FSalvageHoldBinding& Binding : SalvageHolds)
    {
        if (!bAlive || !Defender->IsPartAlive(Binding.PartIndex))
        {
            continue;
        }
        BTB::Salvage::FCargoOwnerRecord& Record = Records.AddDefaulted_GetRef();
        Record.PartId = Binding.PartId;
        Record.OwnerId = GetSalvageOwnerId();
        Record.bPlayerOwned = true;
        Record.bHasCockpit = bAlive;
        Record.Hold = Binding.Hold.Get();
    }

    const bool bSaved = BTB::Salvage::SaveReturnCargo(ResolveSiegeProjectPath(ReturnDesignPath.FilePath),
        SalvageCatalog, bSurvived && bAlive, Records, ReturnCargoFailure, ReturnCargoDetail);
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
        if (Bay.Defender.IsValid() && Bay.RouteLeg == 0 &&
            Bay.Defender->GetActorLocation().Equals(Bay.Dock.GetLocation(), 1.0))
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
        if (!Bay.Defender.IsValid() && Bay.Hangar.IsValid() && BTB::Siege::HangarFitsBlueprint(Bay.Placement.Size, Size))
        {
            ++Count;
        }
    }
    return Count;
}

FString ABTBSiegeStage::GetHangarLabel(int32 Slot) const
{
    return Bays.IsValidIndex(Slot) ? Bays[Slot].Placement.Id : FString();
}

FString ABTBSiegeStage::GetHangarStatus(int32 Slot) const
{
    if (!Bays.IsValidIndex(Slot) || !Bays[Slot].Hangar.IsValid())
    {
        return TEXT("Unavailable");
    }
    const FHangarBay& Bay = Bays[Slot];
    if (Bay.Defender.IsValid())
    {
        return Bay.RouteLeg == 0 ? TEXT("Docked") : TEXT("In service");
    }
    return BTB::Siege::HangarFitsBlueprint(Bay.Placement.Size, DefenderBounds.GetSize())
        ? TEXT("Clear") : TEXT("Does not fit");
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
    UpdateHangarRoutes(DeltaSeconds, false);
    const double Now = NowSeconds();
    for (FHangarBay& Bay : Bays)
    {
        ABTBVehicle* Defender = Bay.Defender.Get();
        if (!Defender || Bay.RouteLeg != 2 || Now < Bay.NextShotAt)
        {
            continue;
        }
        Bay.NextShotAt = Now + 0.55;
        for (int32 MountIndex = 0; MountIndex < Defender->GetTurretMountsLocal().Num(); ++MountIndex)
        {
            FVector Mount;
            if (!Defender->TryGetTurretWorldLocation(MountIndex, Mount))
            {
                Defender->SetTurretTargetAvailable(MountIndex, false);
                continue;
            }
            ABTBVehicle* NearestTarget = nullptr;
            FVector ImpactPoint = FVector::ZeroVector;
            double NearestDistanceSquared = FMath::Square(14500.0);
            // The wave caps the attacker list. Check one cockpit ray per eligible enemy and mount.
            for (const FSiegeAttacker& Attacker : Attackers)
            {
                ABTBVehicle* Target = Attacker.Vehicle;
                if (!IsValid(Target) || Target->IsCockpitDestroyed())
                {
                    continue;
                }
                const FVector Aim = Target->GetCockpitLocation();
                if (FVector::DistSquared(Mount, Aim) > FMath::Square(14500.0))
                {
                    continue;
                }
                FHitResult Hit;
                const FCollisionQueryParams Query(SCENE_QUERY_STAT(SiegeDefenderSight), false, Defender);
                if (GetWorld()->LineTraceSingleByChannel(Hit, Mount, Aim, ECC_Visibility, Query)
                    && Hit.GetActor() == Target)
                {
                    const double DistanceSquared = FVector::DistSquared(Mount, Hit.ImpactPoint);
                    if (DistanceSquared < NearestDistanceSquared)
                    {
                        NearestDistanceSquared = DistanceSquared;
                        NearestTarget = Target;
                        ImpactPoint = Hit.ImpactPoint;
                    }
                }
            }
            if (!Defender->SetTurretTargetAvailable(MountIndex, NearestTarget != nullptr) || !NearestTarget)
            {
                continue;
            }
            const int32 DestroyedBefore = NearestTarget->GetDamageModel().GetNewlyDestroyed().Num();
            if (NearestTarget->ApplyWeaponHit(ImpactPoint, 24.0f, Now))
            {
                ++DefenderHitCount;
                PlayShotFeedback(Mount, ImpactPoint, true,
                    NearestTarget->GetDamageModel().GetNewlyDestroyed().Num() > DestroyedBefore);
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
        // A returning ship first descends outside the shell, then moves along the entrance axis.
        const FVector Station = Bay.Approach + FVector(0.0, 0.0, 1400.0);
        const bool bAtDock = Vehicle && Bay.RouteLeg == 0 && Vehicle->GetActorLocation().Equals(Bay.Dock.GetLocation(), 1.0);
        const bool bNeedsDoor = Vehicle && (bReturningToBase ? !bAtDock : Bay.RouteLeg < 2);
        Hangar->AdvanceDoor(DeltaSeconds, bNeedsDoor);
        if (!Vehicle || (bReturningToBase && bAtDock) || (!bReturningToBase && Bay.RouteLeg == 2))
        {
            continue;
        }

        if (!Hangar->IsDoorOpen())
        {
            bAllDocked = false;
            continue;
        }

        if (bReturningToBase && Bay.RouteLeg == 2)
        {
            Vehicle->GetHull()->SetSimulatePhysics(false);
            Vehicle->SetActorRotation(Bay.Dock.GetRotation(), ETeleportType::TeleportPhysics);
        }
        const FVector Target = bReturningToBase
            ? (Bay.RouteLeg == 2 ? Bay.Approach : Bay.Dock.GetLocation())
            : (Bay.RouteLeg == 0 ? Bay.Approach : Station);
        const FVector Next = FMath::VInterpConstantTo(Vehicle->GetActorLocation(), Target, DeltaSeconds,
            FMath::Max(100.0f, ServiceSpeedCmPerSec));
        Vehicle->SetActorLocation(Next, false, nullptr, ETeleportType::TeleportPhysics);
        if (Next.Equals(Target, 1.0))
        {
            Bay.RouteLeg = FMath::Clamp(Bay.RouteLeg + (bReturningToBase ? -1 : 1), 0, 2);
            if (!bReturningToBase && Bay.RouteLeg == 2)
            {
                Vehicle->SetTargetHeightCm(Station.Z);
                Vehicle->SetBrakeRequested(true);
                Vehicle->GetHull()->SetSimulatePhysics(true);
                Vehicle->GetHull()->SetPhysicsLinearVelocity(FVector::ZeroVector);
                Vehicle->GetHull()->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
                if (!Bay.bLaunchedThisWave)
                {
                    Bay.bLaunchedThisWave = true;
                    MarkMilestone(FString::Printf(TEXT("Launched from %s"), *Bay.Placement.Id));
                }
            }
            else if (bReturningToBase && Bay.RouteLeg == 0)
            {
                MarkMilestone(FString::Printf(TEXT("Docked in %s"), *Bay.Placement.Id));
            }
        }
        bAllDocked &= Bay.RouteLeg == 0 && Next.Equals(Bay.Dock.GetLocation(), 1.0);
    }
    return bAllDocked;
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
        const BTB::AI::FFleetCommand Command = BTB::AI::FFleetPilot::Evaluate(View);
        Vehicle->ApplyInputFrame(Command.Frame, Command.ViewYawDegrees);

        if (Now >= Attacker.NextShotAt && DistanceCm < AttackerFireRangeCm)
        {
            const FVector Start = Vehicle->GetCockpitLocation();
            if (ABTBStructureActor* Base = DeployedBase.Get())
            {
                const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBSiegeBaseShot), false, Vehicle);
                FHitResult Hit;
                if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Target, ECC_Visibility, Query))
                {
                    const bool bBroken = Hit.GetActor() == Base && Hit.GetComponent() &&
                        Base->ApplyModuleDamage(*Hit.GetComponent(), BaseWeaponDamage);
                    PlayShotFeedback(Start, Hit.ImpactPoint, false, bBroken);
                }
            }
            else
            {
                ApplyBaseDamage(BaseWeaponDamage);
                PlayShotFeedback(Start, Target, false, false);
            }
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
    Status = TEXT("Base core destroyed.");
    MarkMilestone(TEXT("Defeat: base core destroyed"));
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

void ABTBSiegeStage::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bInitializedOk)
    {
        return;
    }

    if (!IsBaseAlive() && Match.GetPhase() != BTB::Siege::EPhase::Defeat)
    {
        ResolveDefeat();
        return;
    }

    const double Now = NowSeconds();
    if (bEnableSalvage)
    {
        TickSalvage(DeltaSeconds);
    }
    switch (Match.GetPhase())
    {
    case BTB::Siege::EPhase::Battle:
    {
        TickWeather(Now);
        if (Match.GetPhase() != BTB::Siege::EPhase::Battle)
        {
            break;
        }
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
            TArray<BTB::Siege::FPhaseShip> Ships;
            for (const FHangarBay& Bay : Bays)
            {
                if (!Bay.Defender.IsValid())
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
            ReturningStartedAt = Now;
            for (const FHangarBay& Bay : Bays)
            {
                if (ABTBVehicle* Defender = Bay.Defender.Get())
                {
                    for (int32 Mount = 0; Mount < Defender->GetTurretMountsLocal().Num(); ++Mount)
                    {
                        Defender->SetTurretTargetAvailable(Mount, false);
                    }
                }
            }
            Status = TEXT("Wave cleared; ships returning to their bays.");
            MarkMilestone(TEXT("Wave cleared: returning"));
        }
        const bool bSalvageGrace = !bEnableSalvage || Now - ReturningStartedAt >= SalvageReturnGraceSeconds;
        if (bSalvageGrace && UpdateHangarRoutes(DeltaSeconds, true) && AreSalvageBotsIdle() &&
            Match.CompleteReturn())
        {
            ++ReturnSettlements;
            bReturning = false;
            if (bEnableSalvage && !bReturnCargoSaved)
            {
                SaveReturnCargoNow(true);
            }
            AutoWaveAt = bAutoAdvanceWaves ? Now + AutoAdvanceSeconds : -1.0;
            Status = TEXT("Return settled; refit is available.");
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
