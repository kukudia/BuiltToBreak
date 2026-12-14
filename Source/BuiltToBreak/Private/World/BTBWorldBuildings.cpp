// Owns live and dormant instances of buildings placed by exploration's site planner.
#include "World/BTBWorldStage.h"
#include "Build/PartArt.h"
#include "Design/StructuralMaterials.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Salvage/BTBSalvageSession.h"
#include "Siege/BTBStructureActor.h"

void ABTBWorldStage::RegisterBuildingSite(FIntVector Column)
{
    const FIntPoint Key(Column.X, Column.Y);
    if (BuildingSites && !StreamedBuildings.Contains(Key))
    {
        if (const auto Site = BuildingSites->Select(Key))
        {
            auto& Entry = StreamedBuildings.Add(Key);
            Entry.Site = *Site;
            const auto& Design = BuildingLibrary.GetTemplates()[Site->TemplateIndex].Design;
            RegisterOutpost(Entry, Design);
            if (!Entry.Garrison.IsEmpty())
            {
                OutpostColumns.Add(Key);
            }
            const auto& Parts = Design.Parts;
            for (int32 Index = 0; Index < Parts.Num(); ++Index)
            {
                if (Parts[Index].Cargo.IsSet() && !Parts[Index].Cargo->IsEmpty())
                {
                    Entry.Cargo.Add(Index, *Parts[Index].Cargo);
                }
            }
        }
    }
}

void ABTBWorldStage::ReleaseBuildingCargo(FIntPoint Column, int32 ModuleIndex, const FVector& Position)
{
    auto& Entry = StreamedBuildings.FindChecked(Column);
    TArray<BTB::Salvage::FCargoItem> Cargo;
    Entry.Cargo.RemoveAndCopyValue(ModuleIndex, Cargo);
    for (int32 Index = 0; Index < Cargo.Num(); ++Index)
    {
        const FVector Offset(0, 0, 70 + Index * 15);
        Salvage->SpawnDrop(Cargo[Index], Position + Offset);
    }
}

void ABTBWorldStage::DamageBuildingsSphere(const FVector& OriginCm, double RadiusCm, double Damage,
    const FDesignExplosionDefinition* Explosion)
{
    if (!FMath::IsFinite(RadiusCm) || RadiusCm <= 0.0 || OriginCm.ContainsNaN())
    {
        return;
    }
    for (const auto& Pair : StreamedBuildings)
    {
        const auto& Entry = Pair.Value;
        if (auto* Actor = Entry.Actor.Get(); Entry.bReady && Actor &&
            Actor->GetComponentsBoundingBox().ComputeSquaredDistanceToPoint(OriginCm) <= FMath::Square(RadiusCm))
        {
            Actor->ApplyModuleBlast(OriginCm, RadiusCm, Damage, Explosion);
            Actor->RefreshSupport([this](const FVector& Point)
            {
                return GetCellAt(Point - FVector(0, 0, 5)) != 0;
            });
        }
    }
}

void ABTBWorldStage::GatherStructureNameplateTargets(TArray<FBTBStructureNameplateTarget>& OutTargets) const
{
    const auto& Templates = BuildingLibrary.GetTemplates();
    for (const auto& Pair : StreamedBuildings)
    {
        const auto& Entry = Pair.Value;
        if (const auto* Structure = Entry.Actor.Get(); Entry.bReady && Structure)
        {
            OutTargets.Add({Structure, Templates[Entry.Site.TemplateIndex].Design.Id, EBTBStructureMarker::Building});
        }
    }
}

ABTBStructureActor* ABTBWorldStage::FindStreamedBuilding(FIntPoint Column) const
{
    const auto* Entry = StreamedBuildings.Find(Column);
    return Entry && Entry->bReady ? Entry->Actor.Get() : nullptr;
}

void ABTBWorldStage::InvalidateBuildingSupport(const TSet<FIntVector>& TouchedColumns)
{
    for (auto& Pair : StreamedBuildings)
    {
        auto& Entry = Pair.Value;
        if (!Entry.bReady || !Entry.Actor.IsValid())
        {
            continue;
        }
        const FIntVector Min = Session->WorldToColumn(Entry.Site.FootprintCm.Min);
        const FIntVector Max = Session->WorldToColumn(Entry.Site.FootprintCm.Max);
        for (const FIntVector Column : TouchedColumns)
        {
            if (Column.X >= Min.X && Column.X <= Max.X && Column.Y >= Min.Y && Column.Y <= Max.Y)
            {
                Entry.Actor->InvalidateSupport();
                break;
            }
        }
    }
}

void ABTBWorldStage::ClearStreamedBuildings()
{
    ClearOutposts();
    for (auto& Pair : StreamedBuildings)
    {
        if (auto* Actor = Pair.Value.Actor.Get())
        {
            Actor->Destroy();
        }
    }
    StreamedBuildings.Reset();
    BuildingPartIndices.Reset();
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
                    Actor->CaptureBrokenContacts(Entry.BrokenContacts);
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
                Actor->RefreshSupport([this](const FVector& Point)
                {
                    return GetCellAt(Point - FVector(0, 0, 5)) != 0;
                });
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
        Actor->OnModuleDestroyed.AddWeakLambda(this, [this, Column = NextColumn](int32 Module, const FVector& Position)
        {
            ReleaseBuildingCargo(Column, Module, Position);
        });
        Actor->SetActorHiddenInGame(true);
        Actor->SetActorEnableCollision(false);
    }
    // Do not expose partial collision or visuals while a large building is being assembled.
    do
    {
        const auto& Part = Design.Parts[Next->BuiltModules++];
        const auto& Definition = BuildingCatalog[BuildingPartIndices.FindChecked(Part.TypeId)];
        const auto Properties = BTB::Design::ResolveStructuralProperties(Definition, Part.MaterialId,
            Part.LocalTransform.GetScale3D());
        auto* Surface = BTB::PartArt::LoadStructuralSurface(Part.MaterialId);
        Actor->AddModule(Part.LocalTransform, Properties.Durability, false, *Mesh, Surface ? Surface : Material,
            Part.MaterialId);
    }
    while (Next->BuiltModules < Design.Parts.Num() && FPlatformTime::Seconds() < FinishBy);
    if (Next->BuiltModules == Design.Parts.Num())
    {
        if (!Next->Health.IsEmpty())
        {
            Actor->RestoreModuleHealth(Next->Health);
            Next->Health.Reset();
        }
        Actor->BuildModuleVisualBatches();
        Actor->SetActorHiddenInGame(false);
        Actor->SetActorEnableCollision(true);
        const FBox& Footprint = Next->Site.FootprintCm;
        FString Error;
        if (Actor->ConfigureSupport(Design, BuildingCatalog, [&Footprint](const FVector& Point)
            {
                return FMath::IsNearlyEqual(Point.Z, Footprint.Min.Z, 25.0) &&
                    Point.X >= Footprint.Min.X && Point.X < Footprint.Max.X &&
                    Point.Y >= Footprint.Min.Y && Point.Y < Footprint.Max.Y;
            }, Error))
        {
            // Revisited buildings keep their original anchors even when the terrain beneath them was edited.
            Actor->RestoreBrokenContacts(Next->BrokenContacts);
            Next->BrokenContacts.Reset();
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("Exploration building support could not be prepared: %s"), *Error);
        }
        if (Actor->ConfigureRepairBays(Design, BuildingCatalog, nullptr, Error))
        {
            Actor->SetRepairActive(true);
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("Building power: %s"), *Error);
        }
        Next->bReady = true;
    }
}
