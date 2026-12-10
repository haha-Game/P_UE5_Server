#pragma once
#include "CoreMinimal.h"
#include "Game/Monsters/DesertMonster.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DesertBoss.generated.h"

class UDecalComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ADesertBossEncounter;

UENUM()
enum class EDesertBossPattern : uint8
{
	Melee,
	Charge,
	Meteors,
	Slam,
	Poison
};

UCLASS()

class S1_API ADesertBoss : public ADesertMonster
{
	GENERATED_BODY()
public:
	ADesertBoss();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") bool WorldBoss = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") FText BossName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") float BossMaxHealth = 18000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") float ArenaRadius = 4300.f;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss") bool Enraged = false;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss") bool Engaged = false;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss") FText CastName;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss") float CastRemaining = 0.f;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss") float CastDuration = 1.f;
	virtual bool AcquireTarget();
	virtual void BeginPattern();
	virtual bool AdvancePattern(float DeltaSeconds);
	virtual void CancelPattern();
	bool IsAlive() const;
	FVector GroundPoint(const FVector& InPosition) const;

protected:
	virtual void BeginDeath() override;

private:
	void Warn(const FVector& InCenter, float InRadius, float InDelay, float InDamage, bool InMeteor = false,
			  float InPoolTime = 0.f, float InVisualDelay = -1.f);
	void ClearHazards();
	void ResetEncounter();
	void FaceTarget(const FVector& InPosition);
	TWeakObjectPtr<AActor> CombatTarget;
	UPROPERTY(Transient) TArray<TObjectPtr<class ADesertBossHazard>> Hazards;
	EDesertBossPattern Pattern = EDesertBossPattern::Melee;
	FVector ChargeStart = FVector::ZeroVector;
	FVector ChargeEnd = FVector::ZeroVector;
	TSet<TWeakObjectPtr<AActor>> ChargeVictims;
	float PatternAge = 0.f;
	float Recovery = 1.f;
	float ChaseAge = 0.f;
	float DustTimer = 0.f;
	float EmptyArenaTime = 0.f;
	int32 PatternIndex = 0;
	bool WindingUp = false;
	bool ChargeStarted = false;
};

UCLASS()

class S1_API ADesertBossController : public AAIController
{
	GENERATED_BODY()
protected:
	virtual void OnPossess(APawn* InPawn) override;
};

UCLASS()

class S1_API UDesertBossAcquireTask : public UBTTaskNode
{
	GENERATED_BODY()
public:
	UDesertBossAcquireTask();
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
};

UCLASS()

class S1_API UDesertBossPatternTask : public UBTTaskNode
{
	GENERATED_BODY()
public:
	UDesertBossPatternTask();
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
};

UCLASS()

class S1_API UDesertBossBehaviorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category = "Boss") static void ConfigureTree(UBehaviorTree* InTree);
};

UCLASS()

class S1_API ADesertBossHazard : public AActor
{
	GENERATED_BODY()
public:
	ADesertBossHazard();
	void Initialize(float InRadius, float InDelay, float InDamage, bool InMeteor, float InPoolTime,
					float InVisualDelay = -1.f);
	virtual void Tick(float DeltaSeconds) override;

private:
	void ApplyHit(float InDamage);
	void UpdateEffects(float DeltaSeconds);
	void UpdateVenomEffects(float InLife, const FQuat& InFacing);
	UPROPERTY() TObjectPtr<class UStaticMesh> VenomSpikeMesh;
	UPROPERTY() TObjectPtr<class UStaticMesh> VenomBubbleMesh;
	UPROPERTY() TObjectPtr<class UMaterialInterface> VenomSlashMaterial;
	UPROPERTY() TObjectPtr<class UMaterialInterface> VenomPoolMaterial;
	UPROPERTY() TObjectPtr<class UMaterialInterface> VenomChitinMaterial;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Embers;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Debris;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Wisps;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Shockwaves;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> CometTail;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> EffectMaterials;
	UPROPERTY() TObjectPtr<class UPointLightComponent> ImpactLight;
	float VisualDelay = 0.f;
	bool Venom = false;
	bool ChargeEffect = false;
	UPROPERTY() TObjectPtr<UDecalComponent> Warning;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Meteor;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ImpactRing;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WarningMaterial;
	float Radius = 500.f;
	float Delay = 2.f;
	float Damage = 100.f;
	float PoolTime = 0.f;
	float Age = 0.f;
	float NextPulse = 0.f;
	bool HasImpacted = false;
	bool MeteorEnabled = false;
};

UCLASS()

class S1_API ADesertBossEncounter : public AActor
{
	GENERATED_BODY()
public:
	ADesertBossEncounter();
	void BindNetworkBoss(ADesertBoss* InBoss);
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	UPROPERTY(EditAnywhere, Category = "Boss") TSubclassOf<ADesertBoss> BossClass;
	UPROPERTY(EditAnywhere, Category = "Boss") float ZoneRadius = 4300.f;
	UPROPERTY(EditAnywhere, Category = "Boss") float RespawnDelay = 180.f;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss") TObjectPtr<ADesertBoss> Boss;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss") float RespawnRemaining = 0.f;
	UPROPERTY() TObjectPtr<class ADesertBossPortal> VictoryPortal;

private:
	void SpawnBoss();
	UFUNCTION() void OnBossDestroyed(AActor* InActor);
};
