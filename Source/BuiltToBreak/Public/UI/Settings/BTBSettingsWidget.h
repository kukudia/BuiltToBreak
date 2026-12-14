// Shared settings screen. Video changes are provisional until confirmed, including on close/destruction.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BTBSettingsWidget.generated.h"

class UBTBGameSettings;
class STextBlock;

UCLASS()
class BUILTTOBREAK_API UBTBSettingsWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UBTBSettingsWidget(const FObjectInitializer& ObjectInitializer);
    TFunction<void()> OnClose;
    void ShowModal(TFunction<void()> InReturn);
    void Open();
    void ApplyChanges();
    void ConfirmChanges();
    void CancelChanges();
    bool IsAwaitingConfirmation() const { return ConfirmDeadline > 0.0; }

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;
    virtual void NativeDestruct() override;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FBTBSettingsTransactionTest;
    friend class FCheckBilingualMenu;
    friend class FCheckPauseMenu;
#endif
    enum class ECategory : uint8 { Display, Audio, Controls, General };
    ECategory Category = ECategory::Display;
    TSharedRef<SWidget> MakeNavigation();
    TSharedRef<SWidget> MakeSlider(bool bVolume);
    void RevertVideo();
    void SavePreferences();
    TSharedRef<SWidget> MakeChoice(const TArray<TSharedPtr<FString>>& Options, int32 Index,
        TFunction<void(int32)> Changed);

    UPROPERTY()
    TObjectPtr<UBTBGameSettings> Preferences;
    TArray<TSharedPtr<FString>> Modes;
    TArray<TSharedPtr<FString>> ResolutionLabels;
    TArray<TSharedPtr<FString>> Languages;
    TArray<TSharedPtr<FString>> Qualities;
    TArray<FIntPoint> Resolutions;
    TSharedPtr<STextBlock> Feedback;
    EWindowMode::Type DraftMode = EWindowMode::Windowed;
    FIntPoint DraftResolution;
    int32 DraftQuality = 2;
    FString DraftLanguage;
    float DraftVolume = 1.0f;
    float DraftSensitivity = 1.0f;
    double ConfirmDeadline = 0.0;
};
