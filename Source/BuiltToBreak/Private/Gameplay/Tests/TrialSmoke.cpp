// Standalone smoke test invoked with -BTBTrialSmoke after loading the trial map.
#include "TrialSmoke.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Gameplay/BTBPlayableGameMode.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Camera/CameraActor.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Sim/BTBVehicle.h"
#include "TimerManager.h"
#include "UI/BTBHudViewModel.h"
#include "UnrealClient.h"

namespace
{
void CaptureCheckpoint(const TCHAR* Name)
{
    if (FParse::Param(FCommandLine::Get(), TEXT("BTBTrialCapture")))
    {
        const FString Directory = FPaths::ProjectDir() / TEXT("LocalArtifacts/P2/Trial");
        IFileManager::Get().MakeDirectory(*Directory, true);
        FScreenshotRequest::RequestScreenshot(Directory / (FString(Name) + TEXT(".png")), true, false);
    }
}
}

void RunTrialSmoke(ABTBPlayableGameMode& Mode)
{
    FTimerHandle Timer;
    Mode.GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(&Mode,
        [&Mode, Stage = 0, Ticks = 0, PauseTicks = 0, bPausedBetweenWaves = false]() mutable
        {
            ++Ticks;
            ABTBVehicle* Player = Mode.GetPlayerVehicle();
            const auto* Controller = Cast<ABTBPlayablePlayerController>(Mode.GetWorld()->GetFirstPlayerController());
            const auto* Hud = Controller ? Controller->GetHudViewModel() : nullptr;
            const auto Fail = [](const TCHAR* Reason)
            {
                UE_LOG(LogTemp, Error, TEXT("BTBTrialSmoke: %s"), Reason);
                FPlatformMisc::RequestExitWithStatus(false, 1);
            };
            const auto Restarted = [&Mode, Controller]()
            {
                return IsValid(Mode.GetPlayerVehicle()) && IsValid(Mode.GetTargetVehicle()) && Controller &&
                    Controller->GetViewTarget() == Mode.GetPlayerVehicle() &&
                    Mode.GetTargetsDestroyed() == 0 && Mode.GetFlow() == EBTBGameFlow::Playing;
            };
            if (Stage == 0 && Ticks == 1)
            {
                CaptureCheckpoint(TEXT("Gameplay"));
            }
            if (Stage == 0 && Mode.IsMenuOpen())
            {
                if (IsValid(Mode.GetTargetVehicle()))
                {
                    Fail(TEXT("a target spawned while its timer was paused"));
                }
                else if (++PauseTicks >= 5)
                {
                    Mode.ResumeMission();
                }
                return;
            }
            if (Stage == 0 && Mode.GetFlow() == EBTBGameFlow::Won)
            {
                if (!bPausedBetweenWaves || !Hud || !Hud->GetSnapshot().bMissionComplete)
                {
                    Fail(TEXT("missed the wave pause or victory HUD"));
                    return;
                }
                CaptureCheckpoint(TEXT("Victory"));
                Mode.OpenMenu();
                Mode.ResumeMission();
                if (Mode.GetFlow() != EBTBGameFlow::Won)
                {
                    Fail(TEXT("victory changed after opening the menu"));
                    return;
                }
                Stage = 1;
            }
            else if (Stage == 1)
            {
                Mode.RestartMission();
                if (!Restarted())
                {
                    Fail(TEXT("win restart did not reset the mission and camera"));
                    return;
                }
                Stage = 2;
                Ticks = 0;
            }
            else if (Stage == 2 && Mode.GetFlow() == EBTBGameFlow::Lost)
            {
                if (Player || !Hud || !Hud->GetSnapshot().bCockpitDestroyed || Hud->GetSnapshot().bHasTarget ||
                    !Controller || !Cast<ACameraActor>(Controller->GetViewTarget()))
                {
                    Fail(TEXT("defeat did not keep a result camera and clear the target HUD"));
                    return;
                }
                CaptureCheckpoint(TEXT("Defeat"));
                Mode.OpenMenu();
                Mode.ResumeMission();
                if (Mode.GetFlow() != EBTBGameFlow::Lost)
                {
                    Fail(TEXT("defeat changed after opening the menu"));
                    return;
                }
                Stage = 3;
            }
            else if (Stage == 3)
            {
                Mode.RestartMission();
                if (!Restarted())
                {
                    Fail(TEXT("loss restart did not reset the mission and camera"));
                    return;
                }
                UE_LOG(LogTemp, Display, TEXT("BTBTrialSmoke: PASS pause between waves, win, restart, loss, restart"));
                FPlatformMisc::RequestExitWithStatus(false, 0);
            }
            else if ((Stage == 0 && (!Player || Ticks > 80)) || Ticks > 240)
            {
                FHitResult Hit;
                ABTBVehicle* Target = Mode.GetTargetVehicle();
                const bool bLocked = Mode.CanFire(Player, Target, Hit);
                UE_LOG(LogTemp, Error, TEXT("BTBTrialSmoke: stage %d did not resolve, score=%d"),
                    Stage, Mode.GetTargetsDestroyed());
                UE_LOG(LogTemp, Display, TEXT("BTBTrialSmoke: lock=%d hit=%s player=%s target=%s"),
                    bLocked, *GetNameSafe(Hit.GetActor()),
                    Player ? *Player->GetActorLocation().ToCompactString() : TEXT("none"),
                    Target ? *Target->GetActorLocation().ToCompactString() : TEXT("none"));
                FPlatformMisc::RequestExitWithStatus(false, 1);
            }
            else if (Stage == 0)
            {
                Mode.FirePlayerShot();
                if (!bPausedBetweenWaves && Mode.GetTargetsDestroyed() == 1 && !Mode.GetTargetVehicle())
                {
                    Mode.OpenMenu();
                    bPausedBetweenWaves = true;
                }
            }
        }), 0.35f, true);
}
#endif
