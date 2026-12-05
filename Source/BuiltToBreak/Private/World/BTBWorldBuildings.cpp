// Owns live and dormant instances of buildings placed by exploration's site planner.
#include "World/BTBWorldStage.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Siege/BTBStructureActor.h"

void ABTBWorldStage::RegisterBuildingSite(FIntVector Column)
{
    const FIntPoint Key(Column.X, Column.Y);
    if (BuildingSites && !StreamedBuildings.Contains(Key))
    {
        if (const auto Site = BuildingSites->Select(Key))
        {
            StreamedBuildings.Add(Key).Site = *Site;
        }
    }
}

ABTBStructureActor* ABTBWorldStage::FindStreamedBuilding(FIntPoint Column) const
{
    const auto* Entry = StreamedBuildings.Find(Column);
    return Entry && Entry->bReady ? Entry->Actor.Get() : nullptr;
}

void ABTBWorldStage::ClearStreamedBuildings()
{
    for (auto& Pair : StreamedBuildings)
    {
        if (auto* Actor = Pair.Value.Actor.Get())
        {
            Actor->Destroy();
        }
    }
    StreamedBuildings.Reset();
    BuildingPartDurability.Reset();
}

void ABTBWorldStage::TickStreamedBuildings(FIntVector FocusColumn)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_StreamExplorationBuildings);
    FStreamedBuilding* Next = nullptr;
    FIntPoint NextColumn = FIntPoint::ZeroValue;
    int32 BestDistance = MAX_int32;
    int32 LiveCount = 0;
    for (auto& Pair : StreamedBuildings)
    {
        auto& Entry = Pair.Value;
        const int32 Distance = FMath::Max(FMath::Abs(Pair.Key.X - FocusColumn.X),
            FMath::Abs(Pair.Key.Y - FocusColumn.Y));
        const bool bLoadedGround = Distance <= Settings.UnloadRadius && GetAreaReadiness(Entry.Site.FootprintCm) >= 1.0f;
        if (auto* Actor = Entry.Actor.Get())
        {
            if (!bLoadedGround)
            {
                if (Entry.bReady)
                {
                    Actor->CaptureModuleHealth(Entry.Health);
                }
                Actor->Destroy();
                Entry.Actor.Reset();
                Entry.BuiltModules = 0;
                Entry.bReady = false;
                continue;
            }
            ++LiveCount;
            if (Entry.bReady)
            {
                continue;
            }
        }
        if (bLoadedGround && (Distance < BestDistance || (Distance == BestDistance &&
            (Pair.Key.X < NextColumn.X || (Pair.Key.X == NextColumn.X && Pair.Key.Y < NextColumn.Y)))))
        {
            Next = &Entry;
            NextColumn = Pair.Key;
            BestDistance = Distance;
        }
    }
    if (!Next || (!Next->Actor.IsValid() && LiveCount >= 64))
    {
        return;
    }
    const auto& Design = BuildingLibrary.GetTemplates()[Next->Site.TemplateIndex].Design;
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/BTB/Maps/Materials/M_MeridianStructure.M_MeridianStructure"));
    if (!Mesh)
    {
        return;
    }
    const double FinishBy = FPlatformTime::Seconds() + Settings.LoadingFrameBudgetMilliseconds / 1000.0;
    ABTBStructureActor* Actor = Next->Actor.Get();
    if (!Actor)
    {
        FActorSpawnParameters Spawn;
        Spawn.Owner = this;
        Spawn.OverrideLevel = GetLevel();
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Spawn.Name = MakeUniqueObjectName(GetLevel(), ABTBStructureActor::StaticClass(),
            FName(*FString::Printf(TEXT("world-%d-%d-%d"), Seed, NextColumn.X, NextColumn.Y)));
        Actor = GetWorld()->SpawnActor<ABTBStructureActor>(ABTBStructureActor::StaticClass(),
            Next->Site.BuildingToWorld, Spawn);
        if (!Actor)
        {
            return;
        }
        Actor->Tags.Add(FName(*FString::Printf(TEXT("world-%d-%d-%d"), Seed, NextColumn.X, NextColumn.Y)));
        Next->Actor = Actor;
        Actor->SetActorHiddenInGame(true);
        Actor->SetActorEnableCollision(false);
    }
    // Do not expose partial collision or visuals while a large building is being assembled.
    do
    {
        const auto& Part = Design.Parts[Next->BuiltModules++];
        Actor->AddModule(Part.LocalTransform, BuildingPartDurability.FindChecked(Part.TypeId), false, *Mesh, Material);
    }
    while (Next->BuiltModules < Design.Parts.Num() && FPlatformTime::Seconds() < FinishBy);
    if (Next->BuiltModules == Design.Parts.Num())
    {
        if (!Next->Health.IsEmpty())
        {
            Actor->RestoreModuleHealth(Next->Health);
            Next->Health.Reset();
        }
        Actor->SetActorHiddenInGame(false);
        Actor->SetActorEnableCollision(true);
        Next->bReady = true;
    }
}
