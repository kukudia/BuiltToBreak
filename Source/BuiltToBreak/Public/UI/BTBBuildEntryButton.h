// List row for the workshop library and part palette. A UButton cannot report which row was clicked,
// so the row owns its payload and rebroadcasts it as a dynamic delegate.
#pragma once

#include "Components/Button.h"
#include "CoreMinimal.h"
#include "BTBBuildEntryButton.generated.h"

class UTextBlock;
class UImage;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBTBBuildEntryClicked, FString, Payload);

UCLASS()
class BUILTTOBREAK_API UBTBBuildEntryButton : public UButton
{
    GENERATED_BODY()

public:
    void Configure(const FString& InPayload, const FString& InLabel, const FLinearColor& Tint,
        int32 FontSize = 14);
    void SetLabel(const FString& InLabel);
    void SetIcon(UTexture2D* Texture);
    void SetSelected(bool bSelected);
    // Library rows highlight the hover-previewed Design while the loaded Design keeps a persistent
    // marker (accent text/border plus a leading dot). Other lists only use SetSelected.
    void SetState(bool bSelected, bool bLoaded);
    bool IsSelected() const { return bSelected; }
    bool IsLoaded() const { return bLoaded; }
    FString GetDisplayedLabel() const;

    UPROPERTY(BlueprintAssignable)
    FBTBBuildEntryClicked OnEntryHovered;

    UPROPERTY(BlueprintAssignable)
    FBTBBuildEntryClicked OnEntryUnhovered;

    UPROPERTY(BlueprintAssignable)
    FBTBBuildEntryClicked OnEntryClicked;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;

private:
    UFUNCTION()
    void HandleClicked();
    UFUNCTION()
    void HandleHovered();
    UFUNCTION()
    void HandleUnhovered();
    void ApplyVisualState();

    UPROPERTY()
    FString Payload;

    UPROPERTY()
    FString BaseLabel;

    FLinearColor RowTint = FLinearColor(0.05f, 0.10f, 0.14f, 0.95f);
    bool bSelected = false;
    bool bLoaded = false;

    UPROPERTY()
    TObjectPtr<UTextBlock> LabelText;
    UPROPERTY()
    TObjectPtr<UImage> EntryIcon;
};
