// Owns the finite siege terrain and restores only the cells inside the base footprint.
#pragma once

#include "GameFramework/Actor.h"
#include "Siege/SiegeIslandBounds.h"
#include "World/WorldStreaming.h"
#include "BTBSiegeIsland.generated.h"

class ABTBWorldColumnActor;
class UMaterialInterface;

UCLASS(NotBlueprintable)
class ABTBSiegeIsland : public AActor
{
    GENERATED_BODY()

public:
    ABTBSiegeIsland();
    bool Initialize(const FBox& FoundationBounds, int32 Seed, float MinimumWidthCm, float EdgeMarginCm,
        float PreferredCellCm, float DepthCm, UMaterialInterface* Material, float VoidDistanceCm = 8000.0f);
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    float GetCellSizeCm() const { return Session ? Session->GetSettings().CellSizeCm : 0.0f; }
    bool IsGenerated() const { return Session.IsValid() && !Columns.IsEmpty(); }
    const BTB::Siege::FIslandBounds& GetPlayableBounds() const { return Playable; }
    // The authored base footprint. Only this rectangle anchors modules; craters are tracked anywhere
    // on the playable island (see DamageSphere).
    const FBox& GetFoundationBounds() const { return FoundationBounds; }
    // Units outside the finite island are retired; the source tests the same limits every tick.
    bool BeyondRecovery(const FVector& WorldPoint) const { return IsGenerated() && Playable.BeyondRecovery(WorldPoint); }
    bool SupportsAnchor(const FVector& WorldPoint) const;
    FIntVector AnchorCell(const FVector& WorldPoint) const;
    int32 DamageSphere(const FVector& WorldPoint, double RadiusCm, double Energy,
        TArray<FIntVector>* OutRemoved = nullptr);
    bool NeedsGroundRepair() const { return !DamagedFoundation.IsEmpty(); }
    void RepairGround();

private:
    void Rebuild(const TSet<FIntVector>& Cells);

    TUniquePtr<BTB::World::FWorldSession> Session;
    UPROPERTY()
    TMap<FIntVector, TObjectPtr<ABTBWorldColumnActor>> Columns;
    BTB::Siege::FIslandBounds Playable;
    FBox FoundationBounds = FBox(ForceInit);
    TMap<FIntVector, uint8> DamagedFoundation;
};
