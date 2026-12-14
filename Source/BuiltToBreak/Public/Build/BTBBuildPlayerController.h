// Workshop input and HUD owner. It translates keyboard/mouse into build-core intents; it never edits
// the construct or the file system directly.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "BTBBuildPlayerController.generated.h"

class ABTBBuildGameMode;
class ABTBBuildStage;
class UBTBBuildWidget;
class UBTBSettingsWidget;

UCLASS()
class BUILTTOBREAK_API ABTBBuildPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    virtual void BeginPlay() override;
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    virtual void FlushPressedKeys() override;
    virtual void SetupInputComponent() override;

    UBTBBuildWidget* GetBuildWidget() const { return BuildWidget; }

private:
    void EnsureWidget();
    void RestoreWorkshopInput();
    void OpenSettings();
    ABTBBuildGameMode* GetBuildMode() const;
    ABTBBuildStage* GetStage() const;
    void ShowError(const FString& Error);

    UFUNCTION()
    void HandleIntent(FName Intent, FString Value, int32 Index);

    void PlaceOrSelect();
    void ReleaseAxisDrag();
    bool BeginAxisDrag(const FVector& Origin, const FVector& Direction);
    void UpdateAxisDrag();
    void CancelAxisDrag();
    void ToggleAutoOrient();
    struct FAxisDrag
    {
        int32 BlockId = INDEX_NONE;
        FVector Center = FVector::ZeroVector;
        FVector InitialCenter = FVector::ZeroVector;
        FQuat Rotation = FQuat::Identity;
        FVector Axis = FVector::ZeroVector;
        FVector Plane = FVector::ZeroVector;
        FVector Start = FVector::ZeroVector;
        int32 Steps = 0;
        bool bRotate = false;
        bool bCopyGesture = false;
    };
    TOptional<FAxisDrag> AxisDrag;
    void DeleteBlock();
    void UndoKey();
    void RedoKey();
    void SaveKey();
    void RotatePendingKey();
    void ToggleDebugKey();
    void ExitWorkshop();
    void UseHotbar(int32 Index);
    void UpdateNavigation(float DeltaSeconds);
    void BeginNavigate();
    void EndNavigate();
    bool IsEditingWorld() const;
public:
    bool IsNavigating() const { return bNavigating; }
private:

    bool GetCursorRay(FVector& OutOrigin, FVector& OutDirection) const;
    void UpdateCamera(float DeltaSeconds);
    void UpdateGhostPreview();
    void ManipulateSelection();
    void FocusCamera();
    static FVector NearestWorldAxis(float YawDegrees);

    UPROPERTY()
    TObjectPtr<UBTBBuildWidget> BuildWidget;

    UPROPERTY()
    TObjectPtr<UBTBSettingsWidget> SettingsPage;

    float CameraYaw = -45.0f;
    float CameraPitch = -20.0f;
    float MouseSensitivity = 1.0f;
    bool bFocusedConstruct = false;
    bool bConfiguredPawn = false;
    bool bNavigating = false;

    UPROPERTY(EditDefaultsOnly, Category="Workshop|Navigation", meta=(ClampMin="0"))
    float FreeFlySpeedCmPerSecond = 1000.0f;

    UPROPERTY(EditDefaultsOnly, Category="Workshop|Navigation", meta=(ClampMin="1"))
    float SprintMultiplier = 2.0f;
};
