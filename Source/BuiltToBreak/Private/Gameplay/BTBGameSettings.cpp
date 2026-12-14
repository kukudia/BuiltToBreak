// Loads and merges the player's audio, camera and language preferences.
#include "Gameplay/BTBGameSettings.h"

#include "AudioDevice.h"
#include "UI/BTBLanguage.h"
#include "BTBAudioSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

const TCHAR* UBTBGameSettings::DefaultSlot()
{
    return TEXT("BTBSettings");
}

UBTBGameSettings* UBTBGameSettings::LoadOrCreate(const FString& Slot)
{
    if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
    {
        if (UBTBGameSettings* Loaded = Cast<UBTBGameSettings>(UGameplayStatics::LoadGameFromSlot(Slot, 0)))
        {
            Loaded->MasterVolume = FMath::Clamp(Loaded->MasterVolume, 0.0f, 1.0f);
            Loaded->MouseSensitivity = FMath::Clamp(Loaded->MouseSensitivity, 0.25f, 4.0f);
            Loaded->Language = Loaded->Language == TEXT("zh-Hans") ? TEXT("zh-Hans") : TEXT("en");
            return Loaded;
        }
    }
    return Cast<UBTBGameSettings>(UGameplayStatics::CreateSaveGameObject(UBTBGameSettings::StaticClass()));
}

bool UBTBGameSettings::Save(const FString& Slot) const
{
    UBTBGameSettings* Copy = Cast<UBTBGameSettings>(
        UGameplayStatics::CreateSaveGameObject(UBTBGameSettings::StaticClass()));
    if (!Copy)
    {
        return false;
    }
    Copy->MasterVolume = FMath::Clamp(MasterVolume, 0.0f, 1.0f);
    Copy->MouseSensitivity = FMath::Clamp(MouseSensitivity, 0.25f, 4.0f);
    Copy->Language = Language == TEXT("zh-Hans") ? TEXT("zh-Hans") : TEXT("en");
    return UGameplayStatics::SaveGameToSlot(Copy, Slot, 0);
}

void UBTBGameSettings::Apply(UWorld* World) const
{
    BTB::UI::ApplyLanguage(Language);
    const float Volume = FMath::Clamp(MasterVolume, 0.0f, 1.0f);
    if (World)
    {
        if (UGameInstance* Instance = World->GetGameInstance())
        {
            if (UBTBAudioSubsystem* Audio = Instance->GetSubsystem<UBTBAudioSubsystem>())
            {
                Audio->SetBusGain(BTB::Audio::EAudioBus::Master, Volume);
                return;
            }
        }
    }
    if (GEngine)
    {
        if (FAudioDevice* Device = GEngine->GetMainAudioDeviceRaw())
        {
            Device->SetTransientPrimaryVolume(Volume);
        }
    }
}
