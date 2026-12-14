// World session ownership, streaming actor bookkeeping and terrain edits.
#include "World/BTBWorldStage.h"

#include "Design/Parts/PartCatalog.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Salvage/BTBSalvageSession.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "World/BTBWorldColumnActor.h"

ABTBWorldStage::ABTBWorldStage()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);
    Salvage = CreateDefaultSubobject<UBTBSalvageSession>(TEXT("Salvage"));
    DistanceMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("DistanceTerrain"));
    DistanceMesh->SetupAttachment(Root);
    DistanceMesh->SetAbsolute(true, true, true);
    DistanceMesh->SetCollisionProfileName(TEXT("NoCollision"));
    DistanceMesh->SetGenerateOverlapEvents(false);
    DistanceMesh->SetCastShadow(false);
    DistanceMesh->SetAffectDistanceFieldLighting(false);
}

bool ABTBWorldStage::InitializeWorld(FString& OutError)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_InitializeExplorationWorld);
    Settings.Seed = Seed;
    Settings.CellSizeCm = CellSizeCm;
    Settings.ChunkSize = ChunkSize;
    Settings.WorldHeight = WorldHeight;
    Settings.WorldRadiusInChunks = WorldRadiusInChunks;
    Settings.LoadRadius = LoadRadius;
    Settings.UnloadRadius = UnloadRadius;
    Settings.BuildingChance = FMath::Clamp(BuildingChance, 0.0f, 1.0f);
    Settings.SpawnClearanceCm = SpawnClearanceCm;
    Settings.bRandomizeSeed = false;
    if (!Settings.Validate(OutError))
    {
        return false;
    }

    for (const TPair<FIntVector, TObjectPtr<ABTBWorldColumnActor>>& Pair : ColumnActors)
    {
        if (IsValid(Pair.Value))
        {
            Pair.Value->Destroy();
        }
    }
    ColumnActors.Reset();
    ClearStreamedBuildings();
    DistanceTerrain = {};
    DistanceMesh->ClearAllMeshSections();
    BuildingLibrary = {};
    BuildingCatalog.Reset();
    FString CatalogError;
    if (BTB::Design::LoadPartCatalog(BuildingCatalog, CatalogError))
    {
        BuildingLibrary.Load(BTB::Build::FBuildLibrary(), BuildingCatalog);
        BuildingLibrary.LoadBundledIfEmpty(BuildingCatalog);
        for (const auto& Entry : BuildingCatalog)
        {
            BuildingPartIndices.Add(Entry.Id, static_cast<int32>(&Entry - BuildingCatalog.GetData()));
        }
        for (const FString& Error : BuildingLibrary.GetErrors())
        {
            UE_LOG(LogTemp, Warning, TEXT("Exploration building skipped: %s"), *Error);
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("Exploration building catalog unavailable: %s"), *CatalogError);
    }
    BuildingSites = MakeShared<BTB::World::FWorldBuildingSites>(Settings, BuildingLibrary.GetTemplates());
    // Survey the starting region without spawning actors or requesting terrain.
    SurveyedOutposts.Reset();
    const int32 SurveyRadius = FMath::Min(Settings.WorldRadiusInChunks, 32);
    for (int32 X = -SurveyRadius; X <= SurveyRadius; ++X)
    {
        for (int32 Y = -SurveyRadius; Y <= SurveyRadius; ++Y)
        {
            const auto Site = BuildingSites->Select(FIntPoint(X, Y));
            if (Site && BuildingLibrary.GetTemplates()[Site->TemplateIndex].Design.bOutpost)
            {
                SurveyedOutposts.Add(*Site);
            }
        }
    }
    BTB::World::FWorldSession::FHeightSampler HeightSampler;
    if (!BuildingLibrary.GetTemplates().IsEmpty() && Settings.BuildingChance > 0)
    {
        HeightSampler = [Sites = BuildingSites](int32 X, int32 Y) { return Sites->SampleHeight(X, Y); };
    }
    Session = MakeUnique<BTB::World::FWorldSession>(Settings, Seed, BTB::World::FWorldSession::FColumnProfile(),
        MoveTemp(HeightSampler));
    Streaming = MakeUnique<BTB::World::FRegionStreaming>(*Session, Settings);
    Focus = Session->GetSpawnPositionCm();
    TurretFire.Reset();

    // Generate all neighbor data first. Building collision while the ring is still growing bakes temporary
    // walls and recooks each seam when the next column is generated.
    const FIntVector Center = Session->WorldToColumn(Focus);
    TArray<FIntVector> OpeningColumns;
    const double RingStartedAt = FPlatformTime::Seconds();
    for (int32 Attempt = 0; Attempt < 4096; ++Attempt)
    {
        const BTB::World::FStreamingStep Step = Streaming->LoadNext(Center, 0.0);
        if (Step.bLoadedWork)
        {
            OpeningColumns.Add(Step.LoadedColumn);
            continue;
        }
        if (!Step.bRetiredWork)
        {
            break;
        }
    }
    for (const FIntVector& Coordinate : OpeningColumns)
    {
        SpawnColumnActor(Coordinate);
        RegisterBuildingSite(Coordinate);
    }
    const double RingBuildMs = 1000.0 * (FPlatformTime::Seconds() - RingStartedAt);
    int32 MeshTriangles = 0;
    int32 CellTriangles = 0;
    for (const auto& Pair : ColumnActors)
    {
        MeshTriangles += Pair.Value->GetMeshTriangleCount();
        CellTriangles += Pair.Value->GetCellTriangleCount();
    }
    UE_LOG(LogTemp, Display, TEXT("BTB exploration opening ring: %d meshes in %.2f ms, %d triangles (%d cell-wise)"),
        ColumnActors.Num(), RingBuildMs, MeshTriangles, CellTriangles);

    if (DistanceTerrainViewCm > 0.0f)
    {
        DistanceMesh->SetMaterial(0, TerrainMaterial);
        DistanceTerrain.Refresh(*DistanceMesh, *Session, Center, DistanceTerrainViewCm, true);
    }

    bReady = true;
    StartedAt = GetWorld() ? static_cast<double>(GetWorld()->GetTimeSeconds()) : 0.0;
    Salvage->Start(Seed);
    SpawnFarPatrol();
    OutError.Reset();
    return true;
}

void ABTBWorldStage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    TurretFire.Reset();
    ClearStreamedBuildings();
    for (const TPair<FIntVector, TObjectPtr<ABTBWorldColumnActor>>& Pair : ColumnActors)
    {
        if (IsValid(Pair.Value))
        {
            Pair.Value->Destroy();
        }
    }
    ColumnActors.Reset();
    for (ABTBVehicle* Ship : FarPatrol)
    {
        if (IsValid(Ship))
        {
            Ship->Destroy();
        }
    }
    FarPatrol.Reset();
    FarFleet.Reset();
    DistanceTerrain = {};
    bFarPatrolAbstracted = false;
    Streaming.Reset();
    Session.Reset();
    BuildingSites.Reset();
    SurveyedOutposts.Reset();
    Super::EndPlay(EndPlayReason);
}

void ABTBWorldStage::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bReady || !Session || !Streaming)
    {
        return;
    }

    const double Now = GetWorld() ? static_cast<double>(GetWorld()->GetTimeSeconds()) : 0.0;
    const FIntVector FocusColumn = Session->WorldToColumn(Focus);
    const BTB::World::FStreamingStep Step = Streaming->LoadNext(FocusColumn, Now);
    for (const FIntVector& Retired : Step.RetiredColumns)
    {
        DestroyColumnActor(Retired);
    }
    if (Step.bLoadedWork)
    {
        SpawnColumnActor(Step.LoadedColumn);
        RegisterBuildingSite(Step.LoadedColumn);
        RefreshColumnSeams(Step.LoadedColumn);
    }
    if (DistanceTerrainViewCm > 0.0f && !Step.bSkipped)
    {
        DistanceTerrain.Refresh(*DistanceMesh, *Session, FocusColumn, DistanceTerrainViewCm,
            Step.bLoadedWork || Step.bRetiredWork);
    }
    TickFarPatrol(DeltaSeconds);
    TickStreamedBuildings(FocusColumn);
    TurretFire.Tick(*GetWorld(), Now);
    TickOutposts(Now);
    Salvage->UpdateCollection(DeltaSeconds);
}

void ABTBWorldStage::SpawnFarPatrol()
{
    if (!Session)
    {
        return;
    }
    FarFleet = MakeUnique<BTB::Sim::FFleetAbstraction>();
    BTB::Sim::FFleetAbstractionSettings M9;
    M9.EnterDistanceCm = 30000.0f;
    M9.ExitDistanceCm = 15000.0f;
    M9.StepSeconds = 0.2f;
    FarFleet->Configure(M9);

    const FVector Origin = Session->GetSpawnPositionCm();
    TArray<BTB::Sim::FAbstractShipState> States;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const float YOffset = (Index - 1.5f) * 2000.0f;
        const float X = Origin.X - 35000.0f;
        const float Y = Origin.Y + YOffset;
        const int32 CellX = FMath::RoundToInt(X / Settings.CellSizeCm);
        const int32 CellY = FMath::RoundToInt(Y / Settings.CellSizeCm);
        const int32 Surface = EnsureSurfaceZAt(CellX, CellY);
        if (Surface == INDEX_NONE)
        {
            continue;
        }

        FActorSpawnParameters Params;
        Params.Owner = this;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const FVector Location(X, Y, (Surface + 2) * Settings.CellSizeCm);
        ABTBVehicle* Ship = GetWorld()->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), Location,
            FRotator::ZeroRotator, Params);
        if (!Ship)
        {
            continue;
        }
        Ship->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
        Ship->bIsPlayerVehicle = false;
        FString Error;
        if (!Ship->InitializeVehicle(Error))
        {
            Ship->Destroy();
            continue;
        }
        Ship->SetActorTickEnabled(false);
        if (UBTBHullBody* Hull = Ship->GetHull())
        {
            Hull->SetSimulatePhysics(false);
        }
        FarPatrol.Add(Ship);
        Salvage->WatchEnemy(*Ship);

        BTB::Sim::FAbstractShipState State;
        State.Id = Index;
        State.PositionCm = Location;
        State.VelocityCmPerSec = FVector(400.0f, 0.0f, 0.0f);
        State.Health = Ship->GetDamageModel().GetTotalDurability();
        State.MaxHealth = Ship->GetDamageModel().GetTotalMaxDurability();
        State.AliveParts = Ship->GetAssembly().Parts.Num();
        State.TotalParts = State.AliveParts;
        States.Add(State);
    }
    FarFleet->SetShips(MoveTemp(States));
    bFarPatrolAbstracted = FarPatrol.Num() > 0;
    UE_LOG(LogTemp, Display, TEXT("BTB M9 far patrol: %d ships at %.0f cm"), FarPatrol.Num(), 35000.0f);
}

bool ABTBWorldStage::IsLocationOffscreen(const FVector& Location) const
{
    const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!Controller)
    {
        return true;
    }
    FVector CameraLocation;
    FRotator CameraRotation;
    Controller->GetPlayerViewPoint(CameraLocation, CameraRotation);
    const FVector ToTarget = (Location - CameraLocation).GetSafeNormal();
    return FVector::DotProduct(CameraRotation.Vector(), ToTarget) < 0.1f;
}

void ABTBWorldStage::TickFarPatrol(float DeltaSeconds)
{
    if (!FarFleet || FarPatrol.IsEmpty())
    {
        return;
    }
    for (auto& Ship : FarPatrol)
    {
        if (IsValid(Ship) && Ship->IsCockpitDestroyed())
        {
            Ship->ReleaseDestroyedHull();
            Ship->Destroy();
            Ship = nullptr;
        }
    }

    float MinDistance = TNumericLimits<float>::Max();
    bool bOffscreen = true;
    for (int32 Index = 0; Index < FarPatrol.Num(); ++Index)
    {
        if (ABTBVehicle* Ship = FarPatrol[Index]; IsValid(Ship))
        {
            const FVector Position = Ship->GetActorLocation();
            MinDistance = FMath::Min(MinDistance, static_cast<float>(FVector::Dist2D(Focus, Position)));
            bOffscreen &= IsLocationOffscreen(Position);
        }
    }

    if (bFarPatrolAbstracted)
    {
        FarPatrolAccumulator += DeltaSeconds;
        if (FarPatrolAccumulator >= FarFleet->GetSettings().StepSeconds)
        {
            FarFleet->Advance(FarPatrolAccumulator, 0.0f);
            FarPatrolAccumulator = 0.0f;
        }
        for (int32 Index = 0; Index < FarPatrol.Num() && Index < FarFleet->GetShips().Num(); ++Index)
        {
            if (IsValid(FarPatrol[Index]))
            {
                FarPatrol[Index]->SetActorLocation(FarFleet->GetShips()[Index].PositionCm, false, nullptr,
                    ETeleportType::TeleportPhysics);
            }
        }
        if (FarFleet->ShouldResume(MinDistance, bOffscreen, false))
        {
            bFarPatrolAbstracted = false;
            for (int32 Index = 0; Index < FarPatrol.Num() && Index < FarFleet->GetShips().Num(); ++Index)
            {
                ABTBVehicle* Ship = FarPatrol[Index];
                if (!IsValid(Ship))
                {
                    continue;
                }
                Ship->SetActorLocation(FarFleet->GetShips()[Index].PositionCm, false, nullptr,
                    ETeleportType::TeleportPhysics);
                Ship->SetActorTickEnabled(true);
                Ship->SetHoverRequested(true);
                if (UBTBHullBody* Hull = Ship->GetHull())
                {
                    Hull->SetSimulatePhysics(true);
                }
            }
            UE_LOG(LogTemp, Display, TEXT("BTB M9 far patrol resumed at %.0f cm"), MinDistance);
        }
    }
    else if (FarFleet->ShouldAbstract(MinDistance, bOffscreen, false))
    {
        bFarPatrolAbstracted = true;
        FarPatrolAccumulator = 0.0f;
        for (ABTBVehicle* Ship : FarPatrol)
        {
            if (IsValid(Ship))
            {
                Ship->SetActorTickEnabled(false);
                if (UBTBHullBody* Hull = Ship->GetHull())
                {
                    Hull->SetSimulatePhysics(false);
                }
            }
        }
        UE_LOG(LogTemp, Display, TEXT("BTB M9 far patrol abstracted at %.0f cm"), MinDistance);
    }
}

FVector ABTBWorldStage::GetFarPatrolLocation(int32 Index) const
{
    if (FarFleet && FarFleet->GetShips().IsValidIndex(Index))
    {
        return FarFleet->GetShips()[Index].PositionCm;
    }
    return FVector::ZeroVector;
}

int64 ABTBWorldStage::GetFarPatrolSteps() const
{
    return FarFleet ? FarFleet->GetStepCount() : 0;
}

void ABTBWorldStage::SpawnColumnActor(const FIntVector& Coordinate)
{
    if (!Session || HasColumnActor(Coordinate))
    {
        return;
    }
    const BTB::World::FWorldColumn* Column = Session->FindColumn(Coordinate);
    if (!Column || !Column->IsGenerated())
    {
        return;
    }

    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ABTBWorldColumnActor* Actor = GetWorld()->SpawnActor<ABTBWorldColumnActor>(ABTBWorldColumnActor::StaticClass(),
        Session->ColumnToWorldOriginCm(Coordinate), FRotator::ZeroRotator, Params);
    if (!Actor)
    {
        return;
    }
    Actor->SetCoordinate(Coordinate);
    Actor->SetTerrainMaterial(TerrainMaterial);
    Actor->BuildMesh(*Session, Settings);
    ColumnActors.Add(Coordinate, Actor);
}

void ABTBWorldStage::RefreshColumnSeams(const FIntVector& Coordinate)
{
    // A newly loaded neighbor removes the seam wall the previous edge column baked against empty space.
    RebuildColumn(Coordinate + FIntVector(1, 0, 0));
    RebuildColumn(Coordinate + FIntVector(-1, 0, 0));
    RebuildColumn(Coordinate + FIntVector(0, 1, 0));
    RebuildColumn(Coordinate + FIntVector(0, -1, 0));
}

void ABTBWorldStage::DestroyColumnActor(const FIntVector& Coordinate)
{
    if (TObjectPtr<ABTBWorldColumnActor>* Found = ColumnActors.Find(Coordinate))
    {
        if (IsValid(*Found))
        {
            (*Found)->Destroy();
        }
        ColumnActors.Remove(Coordinate);
    }
}

void ABTBWorldStage::RebuildColumn(const FIntVector& Coordinate)
{
    if (TObjectPtr<ABTBWorldColumnActor>* Found = ColumnActors.Find(Coordinate))
    {
        if (IsValid(*Found) && Session)
        {
            (*Found)->BuildMesh(*Session, Settings);
        }
    }
}

int32 ABTBWorldStage::EditTerrainAt(const FVector& WorldLocation, int32 RadiusCells, int32 Delta)
{
    if (!Session)
    {
        return 0;
    }
    RadiusCells = FMath::Clamp(RadiusCells, 0, 8);
    const FIntVector Center = LocationToCell(WorldLocation);
    TSet<FIntVector> TouchedColumns;
    int32 Changed = 0;
    for (int32 DY = -RadiusCells; DY <= RadiusCells; ++DY)
    {
        for (int32 DX = -RadiusCells; DX <= RadiusCells; ++DX)
        {
            const int32 WorldX = Center.X + DX;
            const int32 WorldY = Center.Y + DY;
            const int32 Surface = GetSurfaceZAt(WorldX, WorldY);
            const int32 TargetZ = Delta > 0 ? Surface + 1 : Surface;
            if (TargetZ < 0)
            {
                continue;
            }
            const uint8 Material = Delta > 0 ? static_cast<uint8>(BTB::World::EVoxelMaterial::Metal)
                                             : static_cast<uint8>(BTB::World::EVoxelMaterial::Air);
            if (Session->SetCell(FIntVector(WorldX, WorldY, TargetZ), Material))
            {
                ++Changed;
                const FIntVector Column(FMath::FloorToInt(static_cast<float>(WorldX) / Settings.ChunkSize),
                    FMath::FloorToInt(static_cast<float>(WorldY) / Settings.ChunkSize), 0);
                TouchedColumns.Add(Column);
            }
        }
    }

    RebuildTerrainSeams(TouchedColumns);
    return Changed;
}

int32 ABTBWorldStage::DamageTerrainSphere(const FVector& OriginCm, double RadiusCm, double Energy)
{
    if (!Session)
    {
        return 0;
    }

    const TArray<FIntVector> Removed = Session->DamageSphere(OriginCm, RadiusCm, Energy);
    TSet<FIntVector> TouchedColumns;
    for (const FIntVector& Cell : Removed)
    {
        const FVector CellCenter = (FVector(Cell) + FVector(0.5)) * Settings.CellSizeCm;
        TouchedColumns.Add(Session->WorldToColumn(CellCenter));
    }
    RebuildTerrainSeams(TouchedColumns);
    return Removed.Num();
}

void ABTBWorldStage::RebuildTerrainSeams(const TSet<FIntVector>& TouchedColumns)
{
    TSet<FIntVector> Rebuild;
    for (const FIntVector& Column : TouchedColumns)
    {
        Rebuild.Add(Column);
        Rebuild.Add(Column + FIntVector(1, 0, 0));
        Rebuild.Add(Column + FIntVector(-1, 0, 0));
        Rebuild.Add(Column + FIntVector(0, 1, 0));
        Rebuild.Add(Column + FIntVector(0, -1, 0));
    }
    for (const FIntVector& Column : Rebuild)
    {
        RebuildColumn(Column);
    }
    InvalidateBuildingSupport(TouchedColumns);
}

FIntVector ABTBWorldStage::LocationToCell(const FVector& WorldLocation) const
{
    return FIntVector(FMath::FloorToInt(WorldLocation.X / Settings.CellSizeCm),
        FMath::FloorToInt(WorldLocation.Y / Settings.CellSizeCm),
        FMath::FloorToInt(WorldLocation.Z / Settings.CellSizeCm));
}

uint8 ABTBWorldStage::GetCellAt(const FVector& WorldLocation) const
{
    return Session ? Session->GetCell(LocationToCell(WorldLocation)) : 0;
}

int32 ABTBWorldStage::GetSurfaceZAt(int32 WorldX, int32 WorldY) const
{
    uint8 Material = 0;
    return Session ? Session->FindSurface(WorldX, WorldY, Material) : INDEX_NONE;
}

int32 ABTBWorldStage::EnsureSurfaceZAt(int32 WorldX, int32 WorldY)
{
    if (!Session)
    {
        return INDEX_NONE;
    }
    const FIntVector Column(FMath::FloorToInt(static_cast<float>(WorldX) / Settings.ChunkSize),
        FMath::FloorToInt(static_cast<float>(WorldY) / Settings.ChunkSize), 0);
    if (Session->IsColumnInBounds(Column))
    {
        Session->EnsureColumn(Column);
    }
    return GetSurfaceZAt(WorldX, WorldY);
}

float ABTBWorldStage::GetAreaReadiness(const FBox& Bounds) const
{
    if (!Session || !Bounds.IsValid)
    {
        return 1.0f;
    }
    const FIntVector Minimum = Session->WorldToColumn(Bounds.Min);
    const FIntVector Maximum = Session->WorldToColumn(Bounds.Max);
    int32 Total = 0;
    int32 Loaded = 0;
    for (int32 Y = Minimum.Y; Y <= Maximum.Y; ++Y)
    {
        for (int32 X = Minimum.X; X <= Maximum.X; ++X)
        {
            ++Total;
            Loaded += Session->HasColumn(FIntVector(X, Y, 0)) ? 1 : 0;
        }
    }
    return Total > 0 ? static_cast<float>(Loaded) / Total : 1.0f;
}

FVector ABTBWorldStage::GetSpawnPositionCm() const
{
    return Session ? Session->GetSpawnPositionCm() : GetActorLocation();
}

int32 ABTBWorldStage::GetLoadedColumnCount() const
{
    return Session ? Session->GetLoadedColumnCount() : 0;
}

int32 ABTBWorldStage::GetGeneratedColumnCount() const
{
    return Session ? Session->GetGeneratedColumnCount() : 0;
}

int32 ABTBWorldStage::GetDistanceTerrainTriangles() const
{
    const FProcMeshSection* Section = DistanceMesh->GetProcMeshSection(0);
    return Section ? Section->ProcIndexBuffer.Num() / 3 : 0;
}

bool ABTBWorldStage::IsDistanceTerrainCollisionDisabled() const
{
    return DistanceMesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision;
}

bool ABTBWorldStage::HasColumnActor(const FIntVector& Coordinate) const
{
    return ColumnActors.Contains(Coordinate);
}

int32 ABTBWorldStage::GetStreamingLoadSerial() const
{
    return Session ? Session->GetLoadSerial() : 0;
}

int32 ABTBWorldStage::GetColumnGenerationSerial(const FIntVector& Coordinate) const
{
    return Session ? Session->GetColumnGenerationSerial(Coordinate) : 0;
}

double ABTBWorldStage::GetElapsedSeconds() const
{
    return GetWorld() ? static_cast<double>(GetWorld()->GetTimeSeconds()) - StartedAt : 0.0;
}
