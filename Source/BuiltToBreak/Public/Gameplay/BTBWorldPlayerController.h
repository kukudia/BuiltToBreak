// Routes exploration and siege controls and manages the exploration pointer.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "BTBWorldPlayerController.generated.h"

class UBTBPauseWidget;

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
    void AdjustMasterVolume(float Delta);
    void AdjustMouseSensitivity(float Delta);
    void SetMasterVolume(float Value);
    void SetMouseSensitivity(float Value);
    FString GetSettingsReadout() const;
    float GetMouseSensitivity() const { return MouseSensitivity; }
    float GetMasterVolume() const;
    bool IsRightMouseLookHeld() const { return bRightMouseLookHeld; }
    void SetSiegeRightMouseLook(bool bHeld);

private:
    void DigTerrain();
    void BuildTerrain();
    void EditTerrain(bool bBuild);
    void EnterSiegeMode();
    void ExitSiegeMode();
    void ReturnToMenu();
    void ReturnExplorationCargo();
    void ZoomOrbit(float Scroll);
    void SetExplorationPointerReleased(bool bReleased);

    float CameraYaw = 0.0f;
    float CameraPitch = -14.0f;
    float OrbitScale = 1.0f;
    bool bFireRequiresRelease = false;
    bool bPauseMenuOpen = false;
    bool bRightMouseLookHeld = false;
    float MouseSensitivity = 1.0f;

    UPROPERTY()
    TObjectPtr<UBTBPauseWidget> PauseWidget;
};
