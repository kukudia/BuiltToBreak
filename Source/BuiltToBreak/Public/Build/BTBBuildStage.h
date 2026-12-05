// Renders one workshop construct with instanced graybox parts and owns the editor-only presentation:
// ghost preview, selection shell, grid/range/connector DrawDebug layer and transient build feedback.
#pragma once

#include "BTBAudioTypes.h"
#include "Build/BuildTypes.h"
#include "Build/BuildWorkshop.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BTBBuildStage.generated.h"

class UInstancedStaticMeshComponent;
class ULineBatchComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;

UCLASS()
class BUILTTOBREAK_API ABTBBuildStage : public AActor
{
    GENERATED_BODY()

public:
    ABTBBuildStage();

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void Tick(float DeltaSeconds) override;

    void InitializeStage(BTB::Build::FBuildWorkshop* InWorkshop);
    BTB::Build::FBuildWorkshop* GetWorkshop() const { return Workshop; }

    void RefreshBlocks();
    void UpdateSelection();
    void SetGhost(const BTB::Build::FBuildPreviewResult& Preview);
    void ClearGhost();
    FString ShowOutpostPreview(const BTB::Design::FOutpostDefinition& Outpost, int32 Selected,
        const FVector& Deployment, double Yaw);
    void ClearOutpostPreview();
    // Frames the current construct in front of the pawn; used after target switches and on open.
    void FocusCameraOnConstruct(class APawn* Pawn) const;
    FBox GetConstructBounds() const;

    void SetDebugDrawEnabled(bool bEnabled);
    bool IsDebugDrawEnabled() const { return bDrawDebug; }
    void ToggleDebugDraw();

    // Action presentation is intentionally separate from the core so audio/VFX never gate an edit.
    void PlayBuildFeedback(BTB::Build::EBuildAction Action, int32 BlockId);
    void PlayRejectedFeedback(const FVector& PositionCm);

    int32 GetRenderedBlockCount() const { return RenderedBlockCount; }
    int32 GetFeedbackSoundCount() const { return FeedbackSoundCount; }
    int32 GetFeedbackEffectCount() const { return Effects.Num(); }
    const FString& GetLastFeedback() const { return LastFeedback; }
    FVector GetLastFeedbackLocation() const { return LastFeedbackLocationCm; }
    const BTB::Build::FBuildPreviewResult& GetLastPreview() const { return LastPreview; }

private:
    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> OutpostPreviewParts;

    UPROPERTY(Transient)
    TObjectPtr<ULineBatchComponent> OutpostPreviewLines;

    TMap<UStaticMesh*, UInstancedStaticMeshComponent*> OutpostPreviewBatches;

    void HandleWorkshopChanged();
    void HandleWorkshopAction(BTB::Build::EBuildAction Action, int32 BlockId);
    void EnsureMaterials();
    void ApplyTargetPalette();
    void DrawAxisHandles();
    void DrawDebugScene();
    void TickEffects(float DeltaSeconds);
    void AddPulse(const FVector& CenterCm, const FVector& ExtentCm, const FLinearColor& Color, float Duration,
        bool bRing);
    void PlaySfx(BTB::Audio::EBTBSfx Sfx, const FVector& LocationCm);

    UPROPERTY(VisibleAnywhere, Category = "Build")
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY(VisibleAnywhere, Category = "Build")
    TObjectPtr<UStaticMeshComponent> Floor;

    UPROPERTY(VisibleAnywhere, Category = "Build")
    TObjectPtr<UInstancedStaticMeshComponent> Parts;

    UPROPERTY(VisibleAnywhere, Category = "Build")
    TObjectPtr<UStaticMeshComponent> Ghost;

    UPROPERTY(VisibleAnywhere, Category = "Build")
    TObjectPtr<UStaticMeshComponent> Selection;

    // Structure targets display their ground footprint. Persistence of Unity's foundation/outpost fields is
    // a separate format task; this slab is derived from the placed blocks for editing clarity.
    UPROPERTY(VisibleAnywhere, Category = "Build")
    TObjectPtr<UStaticMeshComponent> Foundation;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> BaseMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> PartsMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> GhostMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> SelectionMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> FoundationMaterial;

    struct FBuildPulse
    {
        FVector CenterCm = FVector::ZeroVector;
        FVector ExtentCm = FVector(50.0f);
        FLinearColor Color = FLinearColor::White;
        float AgeSeconds = 0.0f;
        float DurationSeconds = 0.5f;
        bool bRing = false;
    };

    BTB::Build::FBuildWorkshop* Workshop = nullptr;
    BTB::Build::FBuildPreviewResult LastPreview;
    TArray<FBuildPulse> Effects;
    FVector LastSelectionCenterCm = FVector::ZeroVector;
    FVector LastFeedbackLocationCm = FVector::ZeroVector;
    FString LastFeedback;
    int32 RenderedBlockCount = 0;
    TMap<UStaticMesh*, UInstancedStaticMeshComponent*> ArtBatches;
    int32 FeedbackSoundCount = 0;
    bool bDrawDebug = true;
    bool bInitialized = false;
};
