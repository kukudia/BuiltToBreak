// C++-only UMG HUD. The widget is a pure view over UBTBHudViewModel; it never reads the game mode.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BTBHudWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UCanvasPanelSlot;
class UProgressBar;
class UTextBlock;
class UVerticalBox;
class UBTBHudViewModel;

UCLASS()
class BUILTTOBREAK_API UBTBHudWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetViewModel(UBTBHudViewModel* InViewModel);
    void Refresh();
    // Screen-space cockpit marker. The player controller owns projection; the widget owns presentation.
    void SetTargetMarker(const FVector2D& ScreenPosition, bool bVisible);

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeDestruct() override;

private:
    UFUNCTION()
    void HandleViewModelChanged();

    UPROPERTY()
    TObjectPtr<UBTBHudViewModel> ViewModel;

    UPROPERTY()
    TObjectPtr<UTextBlock> HullText;

    UPROPERTY()
    TObjectPtr<UTextBlock> TargetsText;

    UPROPERTY()
    TObjectPtr<UTextBlock> HoverText;

    UPROPERTY()
    TObjectPtr<UTextBlock> TargetText;

    UPROPERTY()
    TObjectPtr<UTextBlock> BannerText;

    UPROPERTY()
    TObjectPtr<UTextBlock> MarkerText;

    UPROPERTY()
    TObjectPtr<UTextBlock> PromptText;

    UPROPERTY()
    TObjectPtr<UProgressBar> HullBar;

    UPROPERTY()
    TObjectPtr<UBorder> BannerPanel;

    UPROPERTY()
    TObjectPtr<UBorder> StatusPanel;

    UPROPERTY()
    TObjectPtr<UCanvasPanel> RootCanvas;

    UPROPERTY()
    TObjectPtr<UCanvasPanelSlot> MarkerSlot;
};
