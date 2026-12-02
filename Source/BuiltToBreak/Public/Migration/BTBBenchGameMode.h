
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BTBBenchGameMode.generated.h"

struct FBTBBenchRun;

/** Opt-in P0 game mode for standalone migration probes. */
UCLASS(NotBlueprintable)
class ABTBBenchGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABTBBenchGameMode();
	virtual ~ABTBBenchGameMode() override;
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void Finish(bool bSuccess, const FString& Error = FString(), int32 ExitCode = -1);

	TSharedPtr<FBTBBenchRun> Run;
};
