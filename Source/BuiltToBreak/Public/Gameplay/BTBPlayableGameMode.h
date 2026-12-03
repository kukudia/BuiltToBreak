// Owns the P2 flow: main menu, one-ship combat trial, pause and restart.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BTBPlayableGameMode.generated.h"

class ABTBVehicle;
class ACameraActor;
class APlayerController;
class UBTBAudioSubsystem;

UENUM(BlueprintType)
enum class EBTBGameFlow : uint8
{
    Menu,
    Playing,
    Won,
    Lost,
};

UCLASS()
class BUILTTOBREAK_API ABTBPlayableGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ABTBPlayableGameMode();

    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    bool IsDemoMode() const { return bDemoMode; }

    ABTBVehicle* GetPlayerVehicle() const { return PlayerVehicle; }
    ABTBVehicle* GetTargetVehicle() const { return TargetVehicle; }
    ABTBVehicle* GetShowcaseVehicle() const { return ShowcaseVehicle; }
    int32 GetTargetsDestroyed() const { return TargetsDestroyed; }
    bool IsMissionComplete() const { return TargetsDestroyed >= TargetsToWin; }
    bool CanFire(const ABTBVehicle* Shooter, const ABTBVehicle* Target, FHitResult& OutHit) const;
    void FirePlayerShot();
    void RestartMission();

    // Flow is owned here; the controller only presents it and forwards menu intent.
    EBTBGameFlow GetFlow() const { return Flow; }
    bool IsMenuOpen() const { return Flow == EBTBGameFlow::Menu; }
    void StartMission(const FString& DesignPath = FString());
    void OpenMenu();
    void ResumeMission();
    FString GetMissionDesignPath() const { return MissionDesignPath; }
    static FString GetDefaultDesignPath();

    UPROPERTY(EditDefaultsOnly, Category = "Mission", meta = (ClampMin = "1"))
    int32 TargetsToWin = 3;

private:
    ABTBVehicle* SpawnVehicle(const FVector& Location, const FString& DesignPath);
    void SpawnMenuShowcase();
    void SpawnMissionActors();
    void SpawnNextTarget();
    void ApplyReturnFire();
    void EndMissionLost();
    void SetFlow(EBTBGameFlow NewFlow);
    void ScheduleScreenshot(const FString& ShotName);
    void CaptureScreenshot();
    UBTBAudioSubsystem* GetAudio() const;
    void RunCollisionSmoke();
    void RunFractureSmoke();
    void RunNavigationSmoke();
    void RunMenuSmoke();
    void StartDemo();
    void TickDemo(float DeltaSeconds);
    void CaptureDemoFrame();
    void FinishDemo();

    UPROPERTY()
    TObjectPtr<ABTBVehicle> PlayerVehicle;

    UPROPERTY()
    TObjectPtr<ABTBVehicle> TargetVehicle;

    UPROPERTY()
    TObjectPtr<ABTBVehicle> ShowcaseVehicle;

    UPROPERTY()
    TObjectPtr<APlayerController> MissionController;

    UPROPERTY()
    TObjectPtr<ACameraActor> ResultCamera;

    FTimerHandle TargetRespawnTimer;
    FTimerHandle ReturnFireTimer;
    FTimerHandle ScreenshotTimer;
    FTimerHandle ScreenshotExitTimer;
    int32 TargetsDestroyed = 0;
    EBTBGameFlow Flow = EBTBGameFlow::Menu;
    EBTBGameFlow SuspendedFlow = EBTBGameFlow::Menu;
    FString MissionDesignPath;
    FString PendingShotName;
    bool bDemoMode = false;
    FString DemoDirectory;
    double DemoStartSeconds = 0.0;
    double DemoDurationSeconds = 30.0;
    double DemoNextShotSeconds = 0.0;
    int32 DemoFrameIndex = 0;
};
