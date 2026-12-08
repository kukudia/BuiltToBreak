// Hosts the build workshop: one pure build core, one stage actor, environment, camera pawn and the
// `-BTBBuildSmoke` end-to-end script. Target switching and all edits stay in the core.
#pragma once

#include "Build/BuildWorkshop.h"
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BTBBuildGameMode.generated.h"

class ABTBBuildStage;

UCLASS()
class BUILTTOBREAK_API ABTBBuildGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ABTBBuildGameMode();

    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    BTB::Build::FBuildWorkshop* GetWorkshop() const { return Workshop.Get(); }
    ABTBBuildStage* GetStage() const { return Stage; }
    bool IsReady() const { return Workshop.IsValid() && Workshop->IsInitialized() && Stage != nullptr; }
    bool IsSmokeRun() const { return bSmoke; }

    bool SwitchTargetKind(BTB::Build::EBuildTargetKind Kind, FString& OutError);
    void ReturnToWorkshopEntry();

    UPROPERTY(EditDefaultsOnly, Category = "Workshop")
    FString ReturnLevelName = TEXT("/Game/BTB/Maps/L_FinchPreview");

private:
    void EnsureStage();
    void EnsureEnvironment();
    void FocusOnConstruct();
    void StartSmoke();
    void TickSmoke();
    void FinishSmoke(bool bPassed, const FString& Error);
    void RecordSmokeStep(const FString& Step);

    TUniquePtr<BTB::Build::FBuildWorkshop> Workshop;

    UPROPERTY()
    TObjectPtr<ABTBBuildStage> Stage;

    UPROPERTY()
    TArray<TObjectPtr<AActor>> SpawnedLighting;

    FString WorkshopRoot;
    FString SmokeOutputPath;
    FString SmokeScreenshotPath;
    TArray<FString> SmokeSteps;

    bool bSmoke = false;
    bool bFinished = false;
    bool bAwaitingScreenshot = false;
    double ScreenshotAt = 0.0;
    int32 SmokeStep = 0;
    double SmokeStepStartedAt = 0.0;
    double SmokeStartedAt = 0.0;

    int32 PlayerBlocks = 0;
    int32 EnemyBlocks = 0;
    int32 BuildingBlocks = 0;
    int32 BaseBlocks = 0;
    int32 RenderedBlocks = 0;
    int32 FeedbackEffects = 0;
    int32 FeedbackSounds = 0;
    bool bCockpitRejected = false;
    bool bSaveRoundTrip = false;
    bool bUiVerified = false;
    bool bDebugToggled = false;
    FString UiTargetLabel;
    FString LastFeedback;
};
