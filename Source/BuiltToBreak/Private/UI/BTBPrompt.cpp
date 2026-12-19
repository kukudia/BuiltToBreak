// A token names an action, never a physical key. Both HUD paths use the same chord expansion.
#include "UI/BTBPrompt.h"

#include "Gameplay/Input/BTBShortcuts.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputTriggers.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScaleBox.h"
#include "Components/TextBlock.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "GameFramework/HUD.h"

namespace BTB::Prompt
{
struct FRun
{
    FString Text;
    bool bCap = false;
    float Width = 0;
};

static FString Legend(const FKey& Key)
{
    if (!Key.IsValid())
    {
        return TEXT("?");
    }
    static const TMap<FKey, FString> Short = {
        {EKeys::LeftShift, TEXT("Shift")}, {EKeys::RightShift, TEXT("Shift")},
        {EKeys::LeftControl, TEXT("Ctrl")}, {EKeys::RightControl, TEXT("Ctrl")},
        {EKeys::LeftAlt, TEXT("Alt")}, {EKeys::RightAlt, TEXT("Alt")},
        {EKeys::LeftMouseButton, TEXT("LMB")}, {EKeys::RightMouseButton, TEXT("RMB")},
        {EKeys::MouseWheelAxis, TEXT("Wheel")}, {EKeys::Escape, TEXT("Esc")},
        {EKeys::Delete, TEXT("Del")}, {EKeys::SpaceBar, TEXT("Space")}
    };
    const auto* Alias = Short.Find(Key);
    return Alias ? *Alias : Key.GetDisplayName(false).ToString();
}

static TArray<FRun> Expand(const FString& Text)
{
    TArray<FRun> Runs;
    int32 Start = 0;
    while (Start < Text.Len())
    {
        const int32 Open = Text.Find(TEXT("<"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Start);
        const int32 End = Open < 0 ? -1 : Text.Find(TEXT(">"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open);
        if (End < 0)
        {
            Runs.Add(FRun{Text.Mid(Start)});
            break;
        }
        if (Open > Start)
        {
            Runs.Add(FRun{Text.Mid(Start, Open - Start)});
        }
        FString Name = Text.Mid(Open + 1, End - Open - 1);
        Start = End + 1;
        const bool bNegative = Name == TEXT("Back") || Name == TEXT("Left") || Name == TEXT("Down");
        static const TMap<FString, FString> Aliases = {
            {TEXT("Left"), TEXT("Right")}, {TEXT("Back"), TEXT("Forward")},
            {TEXT("Up"), TEXT("Lift")}, {TEXT("Down"), TEXT("Lift")},
            {TEXT("Click"), TEXT("Fire")}, {TEXT("Look"), TEXT("Navigate")}
        };
        if (const auto* Alias = Aliases.Find(Name))
        {
            Name = *Alias;
        }
        const auto* Mapping = Keys::Mapping(FName(*(TEXT("IA_") + Name)), bNegative);
        if (Mapping)
        {
            for (const auto& Trigger : Mapping->Triggers)
            {
                const auto* Chord = Cast<UInputTriggerChordAction>(Trigger.Get());
                if (Chord && Chord->ChordAction)
                {
                    Runs.Add(FRun{Legend(Keys::Primary(Chord->ChordAction->GetFName())), true});
                    Runs.Add(FRun{TEXT("+")});
                }
            }
        }
        Runs.Add(FRun{Mapping ? Legend(Mapping->Key) : FString(TEXT("?")), true});
    }
    return Runs;
}

FString Plain(const FString& Text)
{
    FString Result;
    for (const auto& Run : Expand(Text))
    {
        Result += Run.Text;
    }
    return Result;
}

static const FLinearColor Face(0.64f, 0.94f, 0.91f);
static const FLinearColor Ink(0.012f, 0.047f, 0.069f);

UWidget* Wrap(UTextBlock* Source)
{
    auto* Scale = NewObject<UScaleBox>(Source->GetOuter());
    Scale->SetStretch(EStretch::ScaleToFit);
    Scale->SetStretchDirection(EStretchDirection::DownOnly);
    auto* Row = NewObject<UHorizontalBox>(Scale);
    Scale->SetContent(Row);
    Row->AddChildToHorizontalBox(Source);
    Source->SetVisibility(ESlateVisibility::Collapsed);
    return Scale;
}

void Set(UTextBlock* Source, const FString& Text)
{
    auto* Row = Cast<UHorizontalBox>(Source->GetParent());
    if (!Row || Source->GetVisibility() != ESlateVisibility::Collapsed)
    {
        Source->SetText(FText::FromString(Text));
        return;
    }
    if (Source->GetText().ToString() == Text && Row->GetChildrenCount() > 1)
    {
        return;
    }
    Source->SetText(FText::FromString(Text));
    while (Row->GetChildrenCount() > 1)
    {
        Row->RemoveChildAt(1);
    }
    for (const auto& Run : Expand(Text))
    {
        auto* Label = NewObject<UTextBlock>(Row);
        Label->SetText(FText::FromString(Run.Text));
        Label->SetFont(Source->GetFont());
        Label->SetColorAndOpacity(Run.bCap ? FSlateColor(Ink) : Source->GetColorAndOpacity());
        UWidget* Child = Label;
        if (Run.bCap)
        {
            auto* Cap = NewObject<UBorder>(Row);
            Cap->SetBrush(FSlateRoundedBoxBrush(Face, 4.f, FLinearColor(0.26f, 0.55f, 0.59f), 1.f));
            Cap->SetPadding(FMargin(5, 1));
            Cap->SetContent(Label);
            Child = Cap;
        }
        auto* Slot = Row->AddChildToHorizontalBox(Child);
        Slot->SetVerticalAlignment(VAlign_Center);
        Slot->SetPadding(FMargin(Run.bCap ? 1.5f : 0.f, 0));
    }
}

void Draw(AHUD& Hud, const FString& Text, FLinearColor Color, float X, float Y, UFont* Font,
    float Scale, float MaxWidth)
{
    auto Runs = Expand(Text);
    float Total = 0;
    float Height = 0;
    for (auto& Run : Runs)
    {
        float H = 0;
        Hud.GetTextSize(Run.Text, Run.Width, H, Font);
        Height = FMath::Max(Height, H);
        Total += Run.Width + (Run.bCap ? 10.f : 0.f);
    }
    if (MaxWidth > 0 && Total > 0)
    {
        Scale = FMath::Min(Scale, MaxWidth / Total);
    }
    for (const auto& Run : Runs)
    {
        if (Run.bCap)
        {
            Hud.DrawRect(Ink, X + Scale, Y, (Run.Width + 8) * Scale, (Height + 3) * Scale);
            Hud.DrawRect(Face, X + Scale, Y - Scale, (Run.Width + 8) * Scale, (Height + 2) * Scale);
            X += 5 * Scale;
        }
        Hud.DrawText(Run.Text, Run.bCap ? Ink : Color, X, Y, Font, Scale);
        X += (Run.Width + (Run.bCap ? 5.f : 0.f)) * Scale;
    }
}
}
