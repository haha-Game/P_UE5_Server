#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "S1BasicAttackComponent.generated.h"

class UAnimSequence;
class UAnimInstance;

UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))

class S1_API US1BasicAttackComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	US1BasicAttackComponent();
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack") TObjectPtr<UAnimSequence> AttackAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack") float AttackDamage = 35.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack") float AttackReach = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack") float AttackRadius = 90.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack") float AttackPlayRate = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.01", ClampMax = "0.99"))
	float ImpactFraction = 0.42f;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Attack") bool Attacking = false;
	UFUNCTION(BlueprintCallable, Category = "Attack") void TryAttack();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void ApplyHit();
	void FinishAttack();
	FTimerHandle ImpactTimer;
	FTimerHandle FinishTimer;
	UPROPERTY(Transient) TSubclassOf<UAnimInstance> PreviousAnimClass;
	TEnumAsByte<EAnimationMode::Type> PreviousMode;
};
