#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Camera/CameraShakeBase.h"
#include "BossImpactEffect.generated.h"

UCLASS()

class S1_API UBossImpactPattern : public UCameraShakePattern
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
		return Age >= .55f;
	}

	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params,
										FCameraShakePatternUpdateResult& OutResult) override;
};
UCLASS()

class S1_API UBossImpactShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UBossImpactShake(const FObjectInitializer& InInitializer);
};
UCLASS()

class S1_API ABossImpactEffect : public AActor
{
	GENERATED_BODY()
public:
	ABossImpactEffect();
	static void Emit(UWorld* InWorld, const FVector& InLocation, float InSize, float InShake);
	virtual void Tick(float DeltaSeconds) override;

private:
	float Age = 0.f;
	float Size = 1.f;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Dust;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Material;
};
