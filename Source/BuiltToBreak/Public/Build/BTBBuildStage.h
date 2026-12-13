// Renders one workshop construct with instanced graybox parts and owns the editor-only presentation:
// ghost preview, selection shell, grid/range/connector DrawDebug layer and transient build feedback.
#pragma once

#include "BTBAudioTypes.h"
#include "Build/BuildTypes.h"
#include "Build/BuildWorkshop.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Power/PowerNetwork.h"
#include "Design/DesignTopology.h"
#include "BTBBuildStage.generated.h"

class UInstancedStaticMeshComponent;
class ULineBatchComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;

enum class EBTBWorkshopDiagnostic : uint8
{
    PowerCoverage,
    PowerConnections,
    ConnectionStatus,
    Durability,
    PowerStatus,
    Count
};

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
    void BeginDesignReveal(const APawn& Pawn);
    void TickDesignReveal(APawn& Pawn, float DeltaSeconds);
    void FinishDesignReveal();
    bool IsRevealingDesign() const { return DesignReveal.IsSet(); }
    int32 GetMinimumOrbitBlocks() const { return MinimumOrbitBlocks; }

    void SetDebugDrawEnabled(bool bEnabled);
    bool IsDebugDrawEnabled() const { return bDrawDebug; }
    void ToggleDebugDraw();
    bool IsDiagnosticEnabled(int32 Index) const;
    void SetDiagnosticEnabled(int32 Index, bool bEnabled);
    const FString& GetDiagnosticError() const { return DiagnosticError; }

    // Action presentation is intentionally separate from the core so audio/VFX never gate an edit.
    void PlayBuildFeedback(BTB::Build::EBuildAction Action, int32 BlockId);
    void PlayRejectedFeedback(const FVector& PositionCm);

    int32 GetRenderedBlockCount() const { return RenderedBlockCount; }
    double GetRenderedMassKg() const { return RenderedMassKg; }
    float GetRenderedRequiredPower() const { return RenderedRequiredPower; }
    float GetRenderedGeneratorOutput() const { return RenderedGeneratorOutput; }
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
    void DrawPorts(float DeltaSeconds);
    TArray<float> PortStrength;
    bool bShowPorts = false;
    void DrawDiagnostics();
    void RebuildDiagnostics();
    bool DiagnosticFlags[static_cast<int32>(EBTBWorkshopDiagnostic::Count)] = {};
    bool bDiagnosticsDirty = true;
    BTB::Design::FDesignDocument DiagnosticDesign;
    BTB::Design::FBlockGraph DiagnosticGraph;
    TArray<BTB::Power::FPowerNode> DiagnosticNodes;
    TMap<int32, int32> DiagnosticLoadByPart;
    BTB::Power::FPowerNetwork DiagnosticPower;
    TArray<FIntPoint> DiagnosticLinks;
    FString DiagnosticError;
    void PlaySfx(BTB::Audio::EBTBSfx Sfx, const FVector& LocationCm);
    void ResetBlockVisuals();
    void AppendBlockVisuals(int32 EndIndex);
    void UpdateFoundation(const FBox& Bounds);
    void UpdateRevealCamera(APawn& Pawn, int32 Total) const;

    struct FDesignReveal
    {
        FBox Bounds = FBox(ForceInit);
        FVector StartCamera = FVector::ZeroVector;
        FQuat StartRotation = FQuat::Identity;
        double StartYaw = 0;
        double Elapsed = 0;
        double NextBlockAt = 0;
    };
    TOptional<FDesignReveal> DesignReveal;

    UPROPERTY(EditDefaultsOnly, Category="Workshop|Loading", meta=(ClampMin="0", Units="s"))
    float InitialRevealInterval = 0.25f;

    UPROPERTY(EditDefaultsOnly, Category="Workshop|Loading", meta=(ClampMin="0.001", Units="s"))
    float MinimumRevealInterval = 0.002f;

    UPROPERTY(EditDefaultsOnly, Category="Workshop|Loading", meta=(ClampMin="0.01", Units="s"))
    float RevealIntervalHalfLife = 1.0f;

    UPROPERTY(EditDefaultsOnly, Category="Workshop|Loading", meta=(ClampMin="2"))
    int32 MinimumOrbitBlocks = 5;

    UPROPERTY(EditDefaultsOnly, Category="Workshop|Loading", meta=(ClampMin="0.001", Units="s"))
    float OrbitSecondsPerBlock = 0.05f;

    UPROPERTY(EditDefaultsOnly, Category="Workshop|Loading", meta=(ClampMin="0.01", Units="s"))
    float OrbitBlendSeconds = 0.35f;

    UPROPERTY(EditDefaultsOnly, Category="Workshop|Loading", meta=(ClampMin="0", ClampMax="89", Units="deg"))
    float OrbitElevation = 25;

    UPROPERTY(EditDefaultsOnly, Category="Workshop|Loading", meta=(ClampMin="0", ClampMax="0.9"))
    float OrbitRadiusVariation = 0.25f;

    UPROPERTY(EditDefaultsOnly, Category="Workshop|Loading", meta=(ClampMin="1", Units="deg"))
    float OrbitRadiusWaveDegrees = 120;

    UPROPERTY(VisibleAnywhere, Category = "Build")
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY(VisibleAnywhere, Category = "Build")
    TObjectPtr<UStaticMeshComponent> Floor;

    UPROPERTY(VisibleAnywhere, Category = "Build")
    TObjectPtr<UInstancedStaticMeshComponent> Parts;

    UPROPERTY(VisibleAnywhere, Category = "Build")
    TObjectPtr<UStaticMeshComponent> Ghost;

    UPROPERTY(VisibleAnywhere, Category = "Build")
    TObjectPtr<UInstancedStaticMeshComponent> Selection;

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> HangarShell;

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> HangarGhost;

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> CoreParts;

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
    double RenderedMassKg = 0.0;
    float RenderedRequiredPower = 0.0f;
    float RenderedGeneratorOutput = 0.0f;
    TMap<FString, UStaticMesh*> RevealMeshesByType;
    TMap<UStaticMesh*, UInstancedStaticMeshComponent*> ArtBatches;
    int32 FeedbackSoundCount = 0;
    bool bDrawDebug = true;
    bool bInitialized = false;
};
