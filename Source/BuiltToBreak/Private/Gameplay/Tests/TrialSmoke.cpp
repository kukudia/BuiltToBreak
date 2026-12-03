// Standalone smoke test invoked with -BTBTrialSmoke after loading the trial map.
#include "TrialSmoke.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Gameplay/BTBPlayableGameMode.h"
#include "HAL/PlatformMisc.h"
#include "Sim/BTBVehicle.h"
#include "TimerManager.h"

void RunTrialSmoke(ABTBPlayableGameMode& Mode)
{
    FTimerHandle Timer;
    Mode.GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(&Mode,
        [&Mode, Stage = 0, Ticks = 0]() mutable
        {
            ++Ticks;
            ABTBVehicle* Player = Mode.GetPlayerVehicle();
            if (Stage == 0 && Player && Mode.IsMissionComplete())
            {
                Mode.RestartMission();
                Player = Mode.GetPlayerVehicle();
                if (!Player || !Mode.GetTargetVehicle() || Mode.GetTargetsDestroyed() != 0)
                {
                    UE_LOG(LogTemp, Error, TEXT("BTBTrialSmoke: win restart did not reset the mission"));
                    FPlatformMisc::RequestExitWithStatus(false, 1);
                }
                Stage = 1;
                Ticks = 0;
            }
            else if (Stage == 1 && !Player)
            {
                Mode.RestartMission();
                const bool bRestarted = Mode.GetPlayerVehicle() && Mode.GetTargetVehicle()
                    && Mode.GetTargetsDestroyed() == 0;
                if (bRestarted)
                {
                    UE_LOG(LogTemp, Display, TEXT("BTBTrialSmoke: PASS win, restart, loss, restart"));
                }
                else
                {
                    UE_LOG(LogTemp, Error, TEXT("BTBTrialSmoke: loss restart did not reset the mission"));
                }
                FPlatformMisc::RequestExitWithStatus(false, bRestarted ? 0 : 1);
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
            }
        }), 0.35f, true);
}
#endif
