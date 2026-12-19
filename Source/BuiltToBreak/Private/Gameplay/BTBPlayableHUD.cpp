// Presents health, targets destroyed and immediate keyboard guidance while the slice awaits the P2 UMG architecture.
#include "Gameplay/BTBPlayableHUD.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBPrompt.h"

#include "Engine/Canvas.h"
#include "Gameplay/BTBPlayableGameMode.h"
#include "Sim/BTBVehicle.h"

void ABTBPlayableHUD::DrawHUD()
{
    Super::DrawHUD();
    if (!Canvas)
    {
        return;
    }

    const ABTBPlayableGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBPlayableGameMode>();
    const ABTBVehicle* Player = Mode ? Mode->GetPlayerVehicle() : nullptr;
    const ABTBVehicle* Target = Mode ? Mode->GetTargetVehicle() : nullptr;
    const float Health = Player ? Player->GetDamageModel().GetTotalDurability() : 0.0f;
    const float MaxHealth = Player ? Player->GetDamageModel().GetTotalMaxDurability() : 0.0f;
    const FString Status = Player
        ? FString::Printf(TEXT("HULL  %.0f / %.0f     TARGETS  %d / %d     HOVER  %s"), Health, MaxHealth,
            Mode->GetTargetsDestroyed(), Mode->TargetsToWin, Player->IsHoverPowered() ? TEXT("ON") : TEXT("OFF"))
        : BTB_LABEL("HudViewModel.ShipLostPressRToRestart");
    DrawRect(FLinearColor(0.02f, 0.04f, 0.07f, 0.85f), 22.0f, 20.0f, 440.0f, 86.0f);
    BTB::Prompt::Draw(*this, Status, FLinearColor::White, 36.0f, 30.0f, nullptr, 1.0f, false);

    if (Target && Player)
    {
        FHitResult Hit;
        const bool bLocked = Mode->CanFire(Player, Target, Hit);
        const FLinearColor TargetColor = bLocked ? FLinearColor(1.0f, 0.55f, 0.18f) : FLinearColor::Gray;
        const auto& Damage = Target->GetDamageModel();
        DrawText(FString::Printf(TEXT("%s   %.0f m   HULL %.0f%%"), bLocked ? TEXT("TARGET LOCKED") : TEXT("NO LOCK"),
            FVector::Dist(Player->GetActorLocation(), Target->GetActorLocation()) / 100.0,
            100.0f * Damage.GetTotalDurability() / FMath::Max(1.0f, Damage.GetTotalMaxDurability())),
            TargetColor, 36.0f, 62.0f, nullptr, 1.0f, false);
        FVector2D Screen;
        if (PlayerOwner && PlayerOwner->ProjectWorldLocationToScreen(Target->GetCockpitLocation(), Screen))
        {
            DrawText(TEXT("[ TARGET ]"), TargetColor, Screen.X - 32.0f, Screen.Y - 28.0f, nullptr, 1.0f, false);
        }
    }
    else if (Player)
    {
        BTB::Prompt::Draw(*this, Mode->IsMissionComplete() ? BTB_LABEL("HudViewModel.TrialCompletePressRToFlyAgain") : TEXT("NEXT TARGET INBOUND"),
            FLinearColor(0.35f, 0.9f, 1.0f), 36.0f, 62.0f, nullptr, 1.0f, false);
    }
    BTB::Prompt::Draw(*this, BTB_LABEL("HudViewModel.WasdMoveQEAltitudeSpaceHover"),
        FLinearColor::White, 36.f, Canvas->ClipY - 42.f, nullptr, 0.9f, Canvas->ClipX - 72.f);
}
