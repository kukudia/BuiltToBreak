// C++-only workshop UI. Reads the build core and raises one intent delegate; the player controller is
// the only owner of flow, target, file and selection changes.
#pragma once

#include "Blueprint/UserWidget.h"
#include "Build/BuildWorkshop.h"
#include "Build/BuildTypes.h"
#include "CoreMinimal.h"
#include "BTBBuildWidget.generated.h"

class ABTBBuildStage;
class UBorder;
class UCheckBox;
class UCanvasPanel;
class UComboBoxString;
class UEditableTextBox;
class UScrollBox;
class UTextBlock;
class UVerticalBox;
class UBTBBuildEntryButton;
class UBTBMenuDesignPreview;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FBTBBuildWidgetIntent, FName, Intent, FString, Value, int32, Index);

UCLASS()
class BUILTTOBREAK_API UBTBBuildWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetWorkshop(BTB::Build::FBuildWorkshop* InWorkshop);
    void SetStage(ABTBBuildStage* InStage);
    void Refresh();
    void RefreshStats();
    void ToggleDiagnosticPanel();
    void RefreshLibrary();
    virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;
    void SetHint(const FString& InHint);
    void SetToast(const FString& InToast, bool bError);
    void ClearToast();

    FString GetNameInput() const;
    bool IsTextInputFocused() const;
    bool BlocksWorldInput() const;
    void UseHotbar(int32 Index, bool bAssign);
    void Back();
    void RestorePause(const FString& DraftName);
    // Unity BuildHotbar.Clear: right-clicking a slot empties it and persists the preference.
    void ClearHotbarSlot(int32 Index);
    FString GetTargetLabel() const;
    FString GetStatusLabel() const;
    FString GetStatsLabel() const;
    FString GetToastLabel() const;
    FString GetHintLabel() const;
    FString GetPreviewedDesignName() const { return PreviewedDesign; }
    bool ReadVehicleGenerationForm(FString& Name, FString& Seed, FString& Turrets, int32& ClassIndex) const;
    bool ReadOutpostFields(FVector& DeploymentCm, double& Yaw, double& RangeCm, FString& Error) const;

    UPROPERTY(BlueprintAssignable)
    FBTBBuildWidgetIntent OnIntent;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeDestruct() override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
    float LibraryEntranceTime = 0.0f;
    float LibraryRefreshDelay = -1.0f;
    void BuildLayout();
    void HandleWorkshopAction(BTB::Build::EBuildAction Action, int32 BlockId);
    UFUNCTION()
    void SelectLibraryDesign(FString Name);
    UFUNCTION()
    void HandleDesignEntryHovered(FString Name);
    UFUNCTION()
    void HandleDesignEntryUnhovered(FString Name);
    // Moves the library highlight to the hover-previewed row while the loaded row keeps its marker.
    void ApplyLibraryHighlight();
    void RebuildPartPalette();
    void RefreshToolButtons();
    // Saves one slot as "part|material" (the source stores both in its preference blob).
    void PersistHotbarSlot(int32 Index);
    void HandleWorkshopChanged();
    void RefreshHotbar();
    void BuildVehicleGeneration(UVerticalBox* Column);
    void RefreshVehicleGeneration();
    void BuildOutpostPanel();
    void SetOutpostOpen(bool bOpen);
    void RefreshOutpostPanel();
    void RefreshOutpostPreview();
    void EmitIntent(FName Intent, const FString& Value = FString(), int32 Index = 0);

    UFUNCTION()
    void HandleDesignEntryClicked(FString Payload);

    UFUNCTION()
    void HandleStructuralMaterial(FString Label, ESelectInfo::Type SelectionType);

    UFUNCTION()
    void HandlePartEntryClicked(FString Payload);

    UFUNCTION()
    void HandlePartCategoryClicked(FString Payload);

    UFUNCTION()
    void HandleKindEntryClicked(FString Payload);

    UFUNCTION()
    void HandleToolEntryClicked(FString Payload);

    UFUNCTION()
    void HandleCommandEntryClicked(FString Payload);

    UFUNCTION()
    void HandleDebugChanged(bool bChecked);

    UFUNCTION()
    void HandleHotbarClicked(FString Payload);

    UFUNCTION()
    void HandleOutpostSelection(FString Value, ESelectInfo::Type Method);

    UFUNCTION()
    void HandleOutpostFieldChanged(const FText& Text);

    UBTBBuildEntryButton* MakeEntry(const FString& Name, const FString& Payload, const FString& Label,
        const FLinearColor& Tint, int32 FontSize = 14);

    UPROPERTY()
    TObjectPtr<UCanvasPanel> RootCanvas;

    UPROPERTY()
    TObjectPtr<UTextBlock> TitleText;

    UPROPERTY()
    TObjectPtr<UTextBlock> TargetText;

    UPROPERTY()
    TObjectPtr<UTextBlock> StatusText;

    UPROPERTY()
    TObjectPtr<UTextBlock> StatsText;

    UPROPERTY()
    TObjectPtr<UTextBlock> CountsText;

    UPROPERTY()
    TObjectPtr<UTextBlock> HintText;

    UPROPERTY()
    TObjectPtr<UTextBlock> ToastText;

    UPROPERTY()
    TObjectPtr<UBorder> ToastBorder;

    UPROPERTY()
    TObjectPtr<UTextBlock> LibraryHeaderText;

    UPROPERTY()
    TObjectPtr<UBorder> LibraryPanel;

    UPROPERTY()
    TObjectPtr<UBorder> PausePanel;

    UPROPERTY()
    TObjectPtr<UBorder> PalettePanel;

    UPROPERTY()
    TObjectPtr<UBTBBuildEntryButton> DeleteBlockButton;

    UPROPERTY()
    TObjectPtr<UVerticalBox> HangarResizePanel;

    UPROPERTY()
    TObjectPtr<UTextBlock> HangarSizeText;

    UPROPERTY()
    TObjectPtr<UBTBBuildEntryButton> HangarDoorButton;

    UPROPERTY()
    TObjectPtr<UBTBBuildEntryButton> OutpostButton;

    UPROPERTY()
    TObjectPtr<UBorder> OutpostPanel;

    UPROPERTY()
    TObjectPtr<UComboBoxString> OutpostDefender;

    UPROPERTY()
    TObjectPtr<UComboBoxString> StructuralMaterialSelector;

    UPROPERTY()
    TObjectPtr<UComboBoxString> OutpostEnemy;

    UPROPERTY()
    TObjectPtr<UComboBoxString> OutpostBuildingExample;

    UPROPERTY()
    TObjectPtr<UBTBBuildEntryButton> OutpostGenerate;

    UPROPERTY()
    TObjectPtr<UTextBlock> OutpostPreviewHint;

    UPROPERTY()
    TObjectPtr<UTextBlock> OutpostStatus;

    UPROPERTY()
    TArray<TObjectPtr<UEditableTextBox>> OutpostFields;

    UPROPERTY()
    TObjectPtr<UBTBBuildEntryButton> OutpostToggle;

    UPROPERTY()
    TArray<TObjectPtr<UBTBBuildEntryButton>> HotbarButtons;

    UPROPERTY()
    TObjectPtr<UEditableTextBox> NameInput;

    UPROPERTY() TObjectPtr<UVerticalBox> GenerationPanel;
    UPROPERTY() TObjectPtr<UBTBBuildEntryButton> GenerationToggle;
    UPROPERTY() TObjectPtr<UBTBBuildEntryButton> GenerationSubmit;
    UPROPERTY() TObjectPtr<UComboBoxString> GenerationClass;
    UPROPERTY() TObjectPtr<UEditableTextBox> GenerationName;
    UPROPERTY() TObjectPtr<UEditableTextBox> GenerationSeed;
    UPROPERTY() TObjectPtr<UEditableTextBox> GenerationTurrets;
    UPROPERTY() TObjectPtr<UTextBlock> GenerationSeedLabel;
    UPROPERTY() TObjectPtr<UTextBlock> GenerationTurretsLabel;
    FString GenerationLanguage;

    UPROPERTY()
    TObjectPtr<UScrollBox> DesignList;

    UPROPERTY()
    TArray<TObjectPtr<UBTBBuildEntryButton>> DesignEntries;

    TArray<FString> DesignEntryNames;

    UPROPERTY()
    TObjectPtr<UBTBMenuDesignPreview> LibraryPreview;

    UPROPERTY()
    TObjectPtr<UTextBlock> LibraryPreviewStatus;


    UPROPERTY()
    TObjectPtr<UScrollBox> PartList;

    UPROPERTY()
    TArray<TObjectPtr<UBTBBuildEntryButton>> CategoryButtons;

    int32 PartCategory = 0;

    UPROPERTY()
    TObjectPtr<UCheckBox> DebugCheck;

    UPROPERTY()
    TObjectPtr<UVerticalBox> DebugPanel;

    UPROPERTY()
    TArray<TObjectPtr<UBTBBuildEntryButton>> DiagnosticButtons;

    UPROPERTY()
    TArray<TObjectPtr<UBTBBuildEntryButton>> ToolButtons;

    BTB::Build::FBuildWorkshop* Workshop = nullptr;
    TWeakObjectPtr<ABTBBuildStage> Stage;
    int32 EntrySerial = 0;
    FString PendingDeleteName;
    FString DisplayedTargetName;
    FString PreviewedDesign;
    TOptional<BTB::Build::EBuildTargetKind> PreviewedKind;
    bool bLibraryHoverPreview = false;
    bool bLibraryHoverLeft = false;
    TArray<FString> HotbarParts;
    // Parallel to HotbarParts: the structural finish pinned with the slot, empty for fixed modules.
    TArray<FString> HotbarMaterials;
    bool bUpdatingDebugCheck = false;
    bool bRefreshingOutpost = false;
    FString OutpostTarget;
};
