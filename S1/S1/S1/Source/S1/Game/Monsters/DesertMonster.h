#pragma once

#include "CoreMinimal.h"
#include "Game/S1Creature.h"
#include "AIController.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BehaviorTree/BTService.h"
#include "BehaviorTree/Decorators/BTDecorator_Blackboard.h"
#include "DesertMonster.generated.h"

class UWidgetComponent;
class UAnimSequence;
class UBehaviorTree;
class UBlackboardData;

UCLASS()

class S1_API ADesertMonster : public AS1Creature
{
	GENERATED_BODY()
public:
	ADesertMonster();
	uint64 NetworkId = 0;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monster|Animation") TObjectPtr<UAnimSequence> IdleAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monster|Animation") TObjectPtr<UAnimSequence> MoveAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monster|Animation")
	TObjectPtr<UAnimSequence> AttackAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monster|Animation") TObjectPtr<UAnimSequence> DeathAnimation;

	bool IsDying() const
	{
		return Dying;
	}

protected:
	virtual void BeginDeath();

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monster|AI") TObjectPtr<UBehaviorTree> BehaviorTree;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|AI") float DetectionRadius = 1800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|AI") float LoseRadius = 2600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|AI") float LeashRadius = 4500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|AI") float PatrolRadius = 900.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Combat") float AttackRange = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Combat") float AttackDamage = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Combat") float AttackCooldown = 0.65f;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Monster|AI") FVector HomeLocation;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Monster|AI") bool Attacking = false;
	void SetPopulationActive(bool InActive);
	void UpdatePresentation(float InDistanceSquared, bool InBoss);
	void StartAttack();
	void StopAttack();
	float GetAttackDuration() const;
	bool IsInAttackRange(const AActor* InTarget) const;

private:
	UPROPERTY(VisibleAnywhere, Category = "Monster|UI") TObjectPtr<UWidgetComponent> StatusDisplay;
	void SetStatusVisible(bool InVisible);
	float PreviousHealth = 200.f;
	bool PopulationActive = true;
	bool Dying = false;
	bool StatusInRange = false;
	float StatusVisibleTime = 0.f;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> CurrentAnimation;
	UFUNCTION() void HandleHealthChanged(float InHealth, float InMaxHealth);
	void SetAnimation(UAnimSequence* InAnimation, bool InLoop);
};

UCLASS()

class S1_API ADesertMonsterController : public AAIController
{
	GENERATED_BODY()
protected:
	virtual void OnPossess(APawn* InPawn) override;
};

UCLASS()

class S1_API UDesertMonsterSense : public UBTService
{
	GENERATED_BODY()
public:
	UDesertMonsterSense();

protected:
	virtual void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};

UENUM(BlueprintType)
enum class EDesertMonsterAction : uint8
{
	Patrol,
	Chase,
	Attack
};

UCLASS()

class S1_API UDesertMonsterTask : public UBTTaskNode
{
	GENERATED_BODY()
public:
	UDesertMonsterTask();
	UPROPERTY(EditAnywhere, Category = "Monster") EDesertMonsterAction Action = EDesertMonsterAction::Patrol;

protected:
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;

private:
	float Elapsed = 0.f;
	float RetryTime = 0.f;
	bool HitApplied = false;
	TWeakObjectPtr<AActor> AttackTarget;
};

UCLASS()

class S1_API UDesertMonsterCondition : public UBTDecorator_Blackboard
{
	GENERATED_BODY()
public:
	void Configure(FName InKey);
};
