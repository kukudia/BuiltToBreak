// Owns one playable exploration world: voxel columns, streaming actors and in-session terrain edits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/FleetAbstraction.h"
#include "UI/BTBCombatHudState.h"
#include "World/Terrain/DistanceTerrain.h"
#include "World/WorldBuildingLibrary.h"
#include "World/WorldBuildingSites.h"
#include "World/WorldStreaming.h"
#include "Sim/TurretFire.h"
#include "BTBWorldStage.generated.h"

class ABTBVehicle;
class ABTBStructureActor;
class ABTBWorldColumnActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UProceduralMeshComponent;
class UBTBSalvageSession;

struct FBTBOutpostStatus
{
    FString Name;
    double DistanceCm = 0;
    FVector Location = FVector::ZeroVector;
    int32 Remaining = 0;
    int32 Total = 0;
    int32 Emplacements = 0;
    bool IsCleared() const { return Remaining == 0 && Emplacements == 0; }
};

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBWorldStage : public AActor
{
    GENERATED_BODY()

public:
    ABTBWorldStage();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    // Generates the initial ring synchronously so the player has collision when spawned.
    bool InitializeWorld(FString& OutError);
    bool IsWorldReady() const { return bReady; }

    void SetFocus(const FVector& InFocus) { Focus = InFocus; }
    const FVector& GetFocus() const { return Focus; }
    FVector GetSpawnPositionCm() const;
    int32 GetSeed() const { return Seed; }
    const BTB::World::FWorldGenerationSettings& GetSettings() const { return Settings; }

    int32 GetLoadedColumnCount() const;
    int32 GetGeneratedColumnCount() const;
    int32 GetDistanceTerrainTriangles() const;
    bool IsDistanceTerrainCollisionDisabled() const;
    int32 GetColumnActorCount() const { return ColumnActors.Num(); }
    const BTB::World::FWorldBuildingLibrary& GetBuildingLibrary() const { return BuildingLibrary; }
    ABTBStructureActor* FindStreamedBuilding(FIntPoint Column) const;
    ABTBVehicle* FindActiveOutpostDefender(FIntPoint Column, int32 Index) const;
    bool IsOutpostDefenderParked(FIntPoint Column, int32 Index) const;
    TOptional<FBTBOutpostStatus> GetNearestOutpostStatus() const;
    void GatherNameplateTargets(TArray<FBTBNameplateTarget>& OutTargets) const;
    void GatherStructureNameplateTargets(TArray<FBTBStructureNameplateTarget>& OutTargets) const;
    const FBTBPlayerKillNotices& GetPlayerKillNotices() const { return PlayerKillNotices; }
    TConstArrayView<FBTBCombatNotice> GetCombatNotices() const { return CombatNotices; }
    void ApplyPlayerWeaponHit(ABTBVehicle& Target, const FVector& HitPoint, float Damage, double Now,
        const FVector& Impulse = FVector::ZeroVector);
    void FireExplorationTurrets(ABTBVehicle& Player, const FVector& ViewOrigin, const FVector& ViewDirection,
        bool bTriggerHeld);
    bool HasColumnActor(const FIntVector& Coordinate) const;
    int32 GetStreamingLoadSerial() const;
    int32 GetColumnGenerationSerial(const FIntVector& Coordinate) const;
    double GetElapsedSeconds() const;

    // M9 far patrol: actual vehicles that switch to the statistical path while far, offscreen and idle.
    int32 GetFarPatrolCount() const { return FarPatrol.Num(); }
    bool IsFarPatrolAbstracted() const { return bFarPatrolAbstracted; }
    FVector GetFarPatrolLocation(int32 Index) const;
    const UBTBSalvageSession& GetSalvage() const { return *Salvage; }
    UBTBSalvageSession& GetSalvage() { return *Salvage; }
    int64 GetFarPatrolSteps() const;

    // Blasts affect terrain and buildings. Direct terrain impacts leave buildings to the support system.
    int32 DamageTerrainSphere(const FVector& OriginCm, double RadiusCm, double Energy);
    void DamageBuildingsSphere(const FVector& OriginCm, double RadiusCm, double Damage,
        const FDesignExplosionDefinition* Explosion = nullptr);
    // Adds or removes one surface layer in a square around the location. Returns the number of changed cells.
    int32 EditTerrainAt(const FVector& WorldLocation, int32 RadiusCells, int32 Delta);
    uint8 GetCellAt(const FVector& WorldLocation) const;
    int32 GetSurfaceZAt(int32 WorldX, int32 WorldY) const;
    // Generates the column on demand; used before teleporting to an area that is not loaded yet.
    int32 EnsureSurfaceZAt(int32 WorldX, int32 WorldY);
    // Fraction of columns under the box that are currently loaded, for the player streaming guard.
    float GetAreaReadiness(const FBox& Bounds) const;

    UPROPERTY(EditAnywhere, Category = "World")
    int32 Seed = 14721;

    UPROPERTY(EditAnywhere, Category = "World")
    float CellSizeCm = 200.0f;

    UPROPERTY(EditAnywhere, Category = "World")
    int32 ChunkSize = 8;

    UPROPERTY(EditAnywhere, Category = "World")
    int32 WorldHeight = 24;

    UPROPERTY(EditAnywhere, Category = "World")
    int32 WorldRadiusInChunks = 32;

    UPROPERTY(EditAnywhere, Category = "World")
    int32 LoadRadius = 3;

    UPROPERTY(EditAnywhere, Category = "World")
    int32 UnloadRadius = 5;

    UPROPERTY(EditAnywhere, Category = "World|Buildings", meta = (ClampMin = "0", ClampMax = "1"))
    float BuildingChance = 0.2f;

    UPROPERTY(EditAnywhere, Category = "World")
    float SpawnClearanceCm = 600.0f;

    UPROPERTY(EditAnywhere, Category = "World|Presentation")
    TObjectPtr<UMaterialInterface> TerrainMaterial;

    UPROPERTY(EditAnywhere, Category = "World|Presentation", meta = (ClampMin = "0", Units = "cm"))
    float DistanceTerrainViewCm = 60000.0f;

private:
    struct FOutpostGuard;
    struct FStreamedBuilding;
    void RegisterBuildingSite(FIntVector Column);
    void TickStreamedBuildings(FIntVector FocusColumn);
    void ClearStreamedBuildings();
    void InvalidateBuildingSupport(const TSet<FIntVector>& TouchedColumns);
    void ReleaseBuildingCargo(FIntPoint Column, int32 ModuleIndex, const FVector& Position);
    void RegisterOutpost(FStreamedBuilding& Entry, const BTB::Design::FDesignDocument& Design);
    void TickOutposts(double Now);
    void ClearOutposts();
    bool TryActivateGuard(FOutpostGuard& Guard, const FTransform& Pose);
    void UpdateParkedGuard(FOutpostGuard& Guard, const FTransform& Pose, bool bVisible);
    void HibernateGuard(FOutpostGuard& Guard);
    void PilotGuard(FOutpostGuard& Guard, ABTBVehicle& Player, double Now, int32 Slot);
    void SpawnColumnActor(const FIntVector& Coordinate);
    void RefreshColumnSeams(const FIntVector& Coordinate);
    void DestroyColumnActor(const FIntVector& Coordinate);
    void RebuildTerrainSeams(const TSet<FIntVector>& TouchedColumns);
    void RebuildColumn(const FIntVector& Coordinate);
    FIntVector LocationToCell(const FVector& WorldLocation) const;
    void SpawnFarPatrol();
    void TickFarPatrol(float DeltaSeconds);
    bool IsLocationOffscreen(const FVector& Location) const;

    UPROPERTY()
    TMap<FIntVector, TObjectPtr<ABTBWorldColumnActor>> ColumnActors;

    UPROPERTY()
    TArray<TObjectPtr<ABTBVehicle>> FarPatrol;

    UPROPERTY(VisibleAnywhere, Category = "World")
    TObjectPtr<UBTBSalvageSession> Salvage;

    UPROPERTY(VisibleAnywhere, Category = "World|Presentation")
    TObjectPtr<UProceduralMeshComponent> DistanceMesh;

    BTB::World::FDistanceTerrain DistanceTerrain;
    TUniquePtr<BTB::Sim::FFleetAbstraction> FarFleet;
    bool bFarPatrolAbstracted = false;
    float FarPatrolAccumulator = 0.0f;

    TUniquePtr<BTB::World::FWorldSession> Session;
    TUniquePtr<BTB::World::FRegionStreaming> Streaming;
    BTB::World::FWorldGenerationSettings Settings;
    BTB::World::FWorldBuildingLibrary BuildingLibrary;
    TSharedPtr<const BTB::World::FWorldBuildingSites> BuildingSites;
    TArray<BTB::World::FWorldBuildingSite> SurveyedOutposts;
    BTB::Design::FDesignCatalog BuildingCatalog;
    struct FOutpostGuard
    {
        BTB::Design::FDesignDocument Design;
        FTransform InitialPose;
        TOptional<FTransform> DormantPose;
        FBox LocalBounds = FBox(ForceInit);
        TArray<float> Health;
        FVector LinearVelocity = FVector::ZeroVector;
        FVector AngularVelocity = FVector::ZeroVector;
        TWeakObjectPtr<ABTBVehicle> Unit;
        TWeakObjectPtr<UInstancedStaticMeshComponent> Parked;
        bool bDefeated = false;
        bool bSpawnFailed = false;
    };
    struct FStreamedBuilding
    {
        BTB::World::FWorldBuildingSite Site;
        TWeakObjectPtr<ABTBStructureActor> Actor;
        TArray<float> Health;
        TArray<int32> BrokenContacts;
        TArray<FOutpostGuard> Garrison;
        TMap<int32, TArray<BTB::Salvage::FCargoItem>> Cargo;
        int32 BuiltModules = 0;
        bool bReady = false;
    };
    TMap<FIntPoint, FStreamedBuilding> StreamedBuildings;
    TArray<FIntPoint> OutpostColumns;
    TMap<FString, int32> BuildingPartIndices;
    FVector Focus = FVector::ZeroVector;
    double StartedAt = 0.0;
    BTB::Combat::FTurretFire TurretFire;
    FBTBPlayerKillNotices PlayerKillNotices;
    TArray<FBTBCombatNotice> CombatNotices;
    bool bReady = false;
};
