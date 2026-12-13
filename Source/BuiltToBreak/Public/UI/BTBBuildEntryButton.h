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

    UPROPERTY(BlueprintAssignable)
    FBTBBuildEntryClicked OnEntryHovered;

    UPROPERTY(BlueprintAssignable)
    FBTBBuildEntryClicked OnEntryClicked;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;

private:
    UFUNCTION()
    void HandleClicked();
    UFUNCTION()
    void HandleHovered();

    UPROPERTY()
    FString Payload;

    UPROPERTY()
    TObjectPtr<UTextBlock> LabelText;
    UPROPERTY()
    TObjectPtr<UImage> EntryIcon;
};
