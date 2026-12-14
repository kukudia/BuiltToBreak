// Production pause overlay. Buttons call back into the owning world controller.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BTBPauseWidget.generated.h"

UCLASS()
class BUILTTOBREAK_API UBTBPauseWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UBTBPauseWidget(const FObjectInitializer& ObjectInitializer);
    void SetActions(TFunction<void()> InResume, TFunction<void()> InRestart, TFunction<void()> InMainMenu,
        TFunction<void()> InSettings);

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
    TFunction<void()> ResumeAction;
    TFunction<void()> RestartAction;
    TFunction<void()> MainMenuAction;
    TFunction<void()> SettingsAction;
};
