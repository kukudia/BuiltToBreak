// Routes exploration and siege controls and manages the exploration pointer.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Camera/BTBPlayerCamera.h"
#include "BTBWorldPlayerController.generated.h"

class UBTBPauseWidget;
class UBTBSettingsWidget;

UCLASS()
class BUILTTOBREAK_API ABTBWorldPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    ABTBWorldPlayerController();
    virtual void BeginPlay() override;
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void SetupInputComponent() override;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    virtual void FlushPressedKeys() override;
    void ResetExplorationPointer();
    // Esc toggles the production pause overlay; resume restores the previous input mode.
    void TogglePause();
    void ResumeGame();
    // Restarts the current exploration or siege run from the pause overlay.
    void RestartFromPause();
    bool IsPauseMenuOpen() const { return bPauseMenuOpen; }
    float GetMouseSensitivity() const { return MouseSensitivity; }
    bool IsRightMouseLookHeld() const { return Camera.IsLooking(); }
    void ResetSiegePointer();

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FCheckPauseMenu;
#endif
    void OpenSettings();
    void FocusPause();
    void DigTerrain();
    void BuildTerrain();
    void EditTerrain(bool bBuild);
    void EnterSiegeMode();
    void ExitSiegeMode();
    void ReturnToMenu();
    void ReturnExplorationCargo();
    void ZoomOrbit(float Scroll);
    bool IsExplorationPointerRequested() const;

    FBTBPlayerCamera Camera;
    bool bFireRequiresRelease = false;
    bool bPauseMenuOpen = false;
    float MouseSensitivity = 1.0f;

    UPROPERTY()
    TObjectPtr<UBTBPauseWidget> PauseWidget;

    UPROPERTY()
    TObjectPtr<UBTBSettingsWidget> SettingsPage;
};
