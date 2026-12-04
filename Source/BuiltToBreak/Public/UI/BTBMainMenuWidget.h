// C++-only main menu and pause screen. Reads the local design library and graphics settings; raises
// intent delegates so the player controller remains the only owner of flow changes.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BTBMainMenuWidget.generated.h"

class UButton;
class UCanvasPanel;
class UComboBoxString;
class UBTBMenuDesignPreview;
class UTextBlock;
class UVerticalBox;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBTBMenuLaunchRequested, FString, DesignPath);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBTBMenuResumeRequested);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBTBMenuWorkshopRequested);

UCLASS()
class BUILTTOBREAK_API UBTBMainMenuWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetDesignLibrary(const TArray<FString>& InDesignPaths);
    void SetPaused(bool bInPaused);
    FString GetSelectedDesignPath() const;

    UPROPERTY(BlueprintAssignable)
    FBTBMenuLaunchRequested OnLaunchRequested;

    FBTBMenuLaunchRequested OnSiegeRequested;
    FBTBMenuLaunchRequested OnTrialRequested;

    UPROPERTY(BlueprintAssignable)
    FBTBMenuResumeRequested OnResumeRequested;

    UPROPERTY(BlueprintAssignable)
    FBTBMenuWorkshopRequested OnWorkshopRequested;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;

private:
    UFUNCTION()
    void HandleLaunchClicked();
    UFUNCTION()
    void HandleSiegeClicked();
    UFUNCTION()
    void HandleTrialClicked();

    UFUNCTION()
    void HandleResumeClicked();

    UFUNCTION()
    void HandleWorkshopClicked();

    UFUNCTION()
    void HandleDesignChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

    UFUNCTION()
    void HandleQualityChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

    void RefreshDesignOptions();
    void ApplyQuality(int32 Level);

    UPROPERTY()
    TObjectPtr<UCanvasPanel> RootCanvas;

    UPROPERTY()
    TObjectPtr<UComboBoxString> DesignCombo;

    UPROPERTY()
    TObjectPtr<UComboBoxString> QualityCombo;

    UPROPERTY()
    TObjectPtr<UButton> LaunchButton;

    UPROPERTY()
    TObjectPtr<UButton> SiegeButton;

    UPROPERTY()
    TObjectPtr<UButton> TrialButton;

    UPROPERTY()
    TObjectPtr<UButton> ResumeButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> StatusText;

    UPROPERTY()
    TObjectPtr<UTextBlock> ModeText;

    TArray<FString> DesignPaths;
    TArray<FString> DesignLabels;
    UPROPERTY()
    TObjectPtr<UBTBMenuDesignPreview> DesignPreview;
    FString SelectedDesignPath;
    bool bPaused = false;
};
