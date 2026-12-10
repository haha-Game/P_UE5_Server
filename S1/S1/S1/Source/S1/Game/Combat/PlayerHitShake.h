#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "PlayerHitShake.generated.h"

UCLASS()

class S1_API UPlayerHitShakePattern : public UCameraShakePattern
{
	GENERATED_BODY()
private:
	float Age = 0.f;

	virtual void StartShakePatternImpl(const FCameraShakePatternStartParams& Params) override
	{
		Age = 0.f;
	}

	virtual bool IsFinishedImpl() const override
	{
		return Age >= .28f;
	}

	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params,
										FCameraShakePatternUpdateResult& OutResult) override;
};

UCLASS()

class S1_API UPlayerHitShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UPlayerHitShake(const FObjectInitializer& InInitializer);
};
