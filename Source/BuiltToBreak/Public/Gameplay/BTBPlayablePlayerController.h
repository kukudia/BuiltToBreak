// Presents the game mode flow through UMG: HUD in flight, menu/pause otherwise.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "BTBPlayablePlayerController.generated.h"

class UBTBHudViewModel;
class UBTBHudWidget;
class UBTBMainMenuWidget;

UCLASS()
class BUILTTOBREAK_API ABTBPlayablePlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    virtual void BeginPlay() override;
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void SetupInputComponent() override;

    void ShowGameplayUI();
    void ShowMenu(bool bPaused);
    void HideMenu();

    UBTBHudViewModel* GetHudViewModel() const { return HudViewModel; }
    UBTBHudWidget* GetHudWidget() const { return HudWidget; }
    UBTBMainMenuWidget* GetMenuWidget() const { return MenuWidget; }

private:
    void EnsureWidgets();
    void UpdateHud();
    void ToggleMenu();
    void FireWeapon();
    void RestartMission();

    UFUNCTION()
    void HandleLaunchRequested(FString DesignPath);
    UFUNCTION()
    void HandleSiegeRequested(FString DesignPath, FString BasePath);
    UFUNCTION()
    void HandleTrialRequested(FString DesignPath);

    UFUNCTION()
    void HandleResumeRequested();

    UFUNCTION()
    void HandleWorkshopRequested();

    UPROPERTY()
    TObjectPtr<UBTBHudViewModel> HudViewModel;

    UPROPERTY()
    TObjectPtr<UBTBHudWidget> HudWidget;

    UPROPERTY()
    TObjectPtr<UBTBMainMenuWidget> MenuWidget;

    float CameraYaw = 0.0f;
    float CameraPitch = -8.0f;
    float MouseSensitivity = 1.0f;
    double NextShotTime = 0.0;
    bool bMenuLibraryInitialized = false;
    bool bPreviousHoverHeld = false;
};
