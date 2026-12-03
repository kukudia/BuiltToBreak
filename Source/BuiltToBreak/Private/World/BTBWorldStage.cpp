// World session ownership, streaming actor bookkeeping and terrain edits.
#include "World/BTBWorldStage.h"

#include "Engine/World.h"
#include "World/BTBWorldColumnActor.h"

ABTBWorldStage::ABTBWorldStage()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);
}

bool ABTBWorldStage::InitializeWorld(FString& OutError)
{
    Settings.Seed = Seed;
    Settings.CellSizeCm = CellSizeCm;
    Settings.ChunkSize = ChunkSize;
    Settings.WorldHeight = WorldHeight;
    Settings.WorldRadiusInChunks = WorldRadiusInChunks;
    Settings.LoadRadius = LoadRadius;
    Settings.UnloadRadius = UnloadRadius;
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
    Session = MakeUnique<BTB::World::FWorldSession>(Settings, Seed);
    Streaming = MakeUnique<BTB::World::FRegionStreaming>(*Session, Settings);
    Focus = Session->GetSpawnPositionCm();

    // Generate the opening ring before the player exists; every column the guard can touch has collision.
    const FIntVector Center = Session->WorldToColumn(Focus);
    for (int32 Attempt = 0; Attempt < 4096; ++Attempt)
    {
        const BTB::World::FStreamingStep Step = Streaming->LoadNext(Center, 0.0);
        if (Step.bLoadedWork)
        {
            SpawnColumnActor(Step.LoadedColumn);
            continue;
        }
        if (!Step.bRetiredWork)
        {
            break;
        }
    }

    bReady = true;
    StartedAt = GetWorld() ? static_cast<double>(GetWorld()->GetTimeSeconds()) : 0.0;
    OutError.Reset();
    return true;
}

void ABTBWorldStage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    for (const TPair<FIntVector, TObjectPtr<ABTBWorldColumnActor>>& Pair : ColumnActors)
    {
        if (IsValid(Pair.Value))
        {
            Pair.Value->Destroy();
        }
    }
    ColumnActors.Reset();
    Streaming.Reset();
    Session.Reset();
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
    const BTB::World::FStreamingStep Step = Streaming->LoadNext(Session->WorldToColumn(Focus), Now);
    for (const FIntVector& Retired : Step.RetiredColumns)
    {
        DestroyColumnActor(Retired);
    }
    if (Step.bLoadedWork)
    {
        SpawnColumnActor(Step.LoadedColumn);
    }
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
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ABTBWorldColumnActor* Actor = GetWorld()->SpawnActor<ABTBWorldColumnActor>(ABTBWorldColumnActor::StaticClass(),
        Session->ColumnToWorldOriginCm(Coordinate), FRotator::ZeroRotator, Params);
    if (!Actor)
    {
        return;
    }
    Actor->SetCoordinate(Coordinate);
    Actor->BuildMesh(*Session, Settings);
    ColumnActors.Add(Coordinate, Actor);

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

    // Rebuild the touched columns and their seams.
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
    return Changed;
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
    if (!Session)
    {
        return INDEX_NONE;
    }
    for (int32 Z = Settings.WorldHeight - 1; Z >= 0; --Z)
    {
        if (Session->GetCell(FIntVector(WorldX, WorldY, Z)) != 0)
        {
            return Z;
        }
    }
    return INDEX_NONE;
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
