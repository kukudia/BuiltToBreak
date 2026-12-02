
#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "BenchCompoundBody.generated.h"

struct FKBoxElem;

/** One simulated Chaos body owning all probe shapes for one connected hull. */
UCLASS()
class UBenchCompoundBody : public UBoxComponent
{
	GENERATED_BODY()

public:
	void Initialize(TArray<FKBoxElem>&& Boxes);
	virtual UBodySetup* GetBodySetup() override;
	int32 ContactEvents = 0;

protected:
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

private:
	UFUNCTION()
	void OnProbeHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		FVector NormalImpulse, const FHitResult& Hit);
};
