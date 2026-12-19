// Displays a workshop action or a catalog part with an optional baked thumbnail.
#include "UI/BTBBuildEntryButton.h"
#include "UI/BTBPrompt.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBTypography.h"
#include "UI/BTBUIStyle.h"
#include "Components/ButtonSlot.h"
#include "Brushes/SlateRoundedBoxBrush.h"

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
    BaseLabel = InLabel;
    RowTint = Tint;
    if (!LabelText)
    {
        LabelText = NewObject<UTextBlock>(this, TEXT("EntryLabel"));
        LabelText->SetFont(BTB::UI::Font("Regular", FontSize));
        SetContent(InLabel.Contains(TEXT("<")) && InLabel.Contains(TEXT(">")) && !GetName().StartsWith(TEXT("DesignEntry"))
            ? BTB::Prompt::Wrap(LabelText) : static_cast<UWidget*>(LabelText));
    }
    UBTBUISettings::StyleButton(this);
    bSelected = false;
    bLoaded = false;
    ApplyVisualState();
    LabelText->SetJustification(ETextJustify::Left);
    SetToolTipText(FText::FromString(LabelText->GetParent() == this ? InLabel : BTB::Prompt::Plain(InLabel)));
}

TSharedRef<SWidget> UBTBBuildEntryButton::RebuildWidget()
{
    if (!OnClicked.IsBound())
    {
        OnClicked.AddDynamic(this, &UBTBBuildEntryButton::HandleClicked);
        OnHovered.AddDynamic(this, &UBTBBuildEntryButton::HandleHovered);
        OnUnhovered.AddDynamic(this, &UBTBBuildEntryButton::HandleUnhovered);
    }
    return Super::RebuildWidget();
}

void UBTBBuildEntryButton::HandleClicked()
{
    OnEntryClicked.Broadcast(Payload);
}
void UBTBBuildEntryButton::SetLabel(const FString& InLabel)
{
    BaseLabel = InLabel;
    ApplyVisualState();
}

void UBTBBuildEntryButton::SetIcon(UTexture2D* Texture)
{
    if (!EntryIcon && Texture && LabelText)
    {
        auto* Row = NewObject<UHorizontalBox>(this);
        EntryIcon = NewObject<UImage>(this);
        Row->AddChildToHorizontalBox(EntryIcon)->SetPadding(FMargin(0, 0, 8, 0));
        SetContent(Row);
        CastChecked<UButtonSlot>(Row->Slot)->SetHorizontalAlignment(HAlign_Left);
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

void UBTBBuildEntryButton::HandleHovered()
{
    OnEntryHovered.Broadcast(Payload);
}

void UBTBBuildEntryButton::HandleUnhovered()
{
    OnEntryUnhovered.Broadcast(Payload);
}

void UBTBBuildEntryButton::SetSelected(bool bInSelected)
{
    SetState(bInSelected, bLoaded);
}

void UBTBBuildEntryButton::SetState(bool bInSelected, bool bInLoaded)
{
    bSelected = bInSelected;
    bLoaded = bInLoaded;
    ApplyVisualState();
}

FString UBTBBuildEntryButton::GetDisplayedLabel() const
{
    return LabelText ? LabelText->GetText().ToString() : BaseLabel;
}

void UBTBBuildEntryButton::ApplyVisualState()
{
    const auto& Settings = UBTBUISettings::Get();
    FButtonStyle Style = UBTBUISettings::ButtonStyle();
    // Configure() gives every row its own base tint; selection and loaded markers sit on top of it.
    FSlateRoundedBoxBrush Normal(RowTint, Settings.CornerRadius, Settings.OutlineColor, 1.f);
    if (bSelected)
    {
        Normal = FSlateRoundedBoxBrush(Settings.AccentColor.CopyWithNewOpacity(0.2f), Settings.CornerRadius, Settings.AccentColor, 1.25f);
    }
    else if (bLoaded)
    {
        // The loaded Design stays recognisable when the pointer previews another row.
        Normal = FSlateRoundedBoxBrush(RowTint, Settings.CornerRadius, Settings.AccentColor.CopyWithNewOpacity(0.85f), 1.25f);
    }
    Style.SetNormal(Normal);
    if (bSelected || bLoaded)
    {
        Style.SetHovered(FSlateRoundedBoxBrush(Settings.AccentColor.CopyWithNewOpacity(0.24f), Settings.CornerRadius,
            Settings.AccentColor, 1.25f));
    }
    SetStyle(Style);
    if (LabelText)
    {
        const bool bAccent = bSelected || bLoaded;
        BTB::Prompt::Set(LabelText, (bLoaded ? FString(TEXT("\u25CF ")) : FString()) + BaseLabel);
        LabelText->SetColorAndOpacity(bAccent ? Settings.AccentColor : Settings.TextColor);
    }
}
