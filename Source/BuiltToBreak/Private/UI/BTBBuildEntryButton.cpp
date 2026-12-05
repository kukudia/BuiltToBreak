// Displays a workshop action or a catalog part with an optional baked thumbnail.
#include "UI/BTBBuildEntryButton.h"

#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateColor.h"

void UBTBBuildEntryButton::Configure(const FString& InPayload, const FString& InLabel, const FLinearColor& Tint,
    int32 FontSize)
{
    Payload = InPayload;
    if (!LabelText)
    {
        LabelText = NewObject<UTextBlock>(this, TEXT("EntryLabel"));
        LabelText->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", FontSize));
        SetContent(LabelText);
    }
    LabelText->SetText(FText::FromString(InLabel));
    LabelText->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.96f, 1.0f, 1.0f)));
    LabelText->SetJustification(ETextJustify::Left);
    SetBackgroundColor(Tint);
    SetToolTipText(FText::FromString(InLabel));
}

TSharedRef<SWidget> UBTBBuildEntryButton::RebuildWidget()
{
    if (!OnClicked.IsBound())
    {
        OnClicked.AddDynamic(this, &UBTBBuildEntryButton::HandleClicked);
    }
    return Super::RebuildWidget();
}

void UBTBBuildEntryButton::HandleClicked()
{
    OnEntryClicked.Broadcast(Payload);
}
void UBTBBuildEntryButton::SetLabel(const FString& InLabel)
{
    if (LabelText)
    {
        LabelText->SetText(FText::FromString(InLabel));
    }
}

void UBTBBuildEntryButton::SetIcon(UTexture2D* Texture)
{
    if (!EntryIcon && Texture && LabelText)
    {
        auto* Row = NewObject<UHorizontalBox>(this);
        EntryIcon = NewObject<UImage>(this);
        Row->AddChildToHorizontalBox(EntryIcon)->SetPadding(FMargin(0, 0, 8, 0));
        SetContent(Row);
        Row->AddChildToHorizontalBox(LabelText)->SetVerticalAlignment(VAlign_Center);
    }
    if (EntryIcon)
    {
        EntryIcon->SetVisibility(Texture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (Texture)
        {
            FSlateBrush Brush;
            Brush.SetResourceObject(Texture);
            Brush.SetImageSize(FVector2D(40, 40));
            EntryIcon->SetBrush(Brush);
        }
    }
}
