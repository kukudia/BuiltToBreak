// C++-only main menu and pause screen. Reads the local design library and graphics settings; raises
// intent delegates so the player controller remains the only owner of flow changes.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Design/DesignStore.h"
#include "BTBMainMenuWidget.generated.h"

class UBTBSettingsWidget;
class UButton;
class UCanvasPanel;
class UComboBoxString;
class UBTBMenuDesignPreview;
class UTextBlock;
class UVerticalBox;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBTBMenuLaunchRequested, FString, DesignPath);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBTBMenuSiegeRequested, FString, DefenderPath, FString, BasePath);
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
    const FString& GetSelectedBasePath() const { return SelectedBasePath; }
    // Selection is a persistent mode highlight; hover only nudges the label. Both live under the pointer.
    bool IsModeSelected(FName ButtonName) const
    {
        return ButtonName == TEXT("SiegeMode") ? bSiege : ButtonName == TEXT("ExplorationMode") ? !bSiege : false;
    }

    UPROPERTY(BlueprintAssignable)
    FBTBMenuLaunchRequested OnLaunchRequested;

    FBTBMenuSiegeRequested OnSiegeRequested;
    FBTBMenuLaunchRequested OnTrialRequested;

    UPROPERTY(BlueprintAssignable)
    FBTBMenuResumeRequested OnResumeRequested;

    UPROPERTY(BlueprintAssignable)
    FBTBMenuWorkshopRequested OnWorkshopRequested;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FCheckBilingualMenu;
#endif
    UFUNCTION()
    void SelectExploration();
    UFUNCTION()
    void SelectSiege();
    UFUNCTION()
    void HandleQuit();
    void RefreshPreview();
    UFUNCTION()
    void ToggleGuide();
    UPROPERTY()
    TObjectPtr<UWidget> Guide;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    bool bSiege = false;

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
    void HandleBaseChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

    UFUNCTION()
    void HandleSettingsClicked();

    void RefreshDesignOptions();
    void RefreshBaseOptions(const BTB::Design::FDesignCatalog& Catalog);
    TArray<TWeakObjectPtr<UButton>> ModeButtons;
    float EntranceTime = 0.0f;
    UPROPERTY()
    TObjectPtr<UWidget> MenuContent;
    UPROPERTY()
    TObjectPtr<UBTBSettingsWidget> SettingsPage;

    UPROPERTY()
    TObjectPtr<UCanvasPanel> RootCanvas;

    UPROPERTY()
    TObjectPtr<UComboBoxString> DesignCombo;

    UPROPERTY()
    TObjectPtr<UComboBoxString> BaseCombo;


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
    TArray<FString> BasePaths;
    FString SelectedBasePath;
    UPROPERTY()
    TObjectPtr<UBTBMenuDesignPreview> DesignPreview;
    FString SelectedDesignPath;
    bool bPaused = false;
};
