#pragma once
#include "CoreMinimal.h"
#include "Game/Bosses/DesertBoss.h"
#include "SandSovereign.generated.h"

UENUM()
enum class ESandHazardShape : uint8
{
	Pit,
	Ring,
	Sweep,
	Pillar,
	Slam
};

UCLASS()

class S1_API ASandSovereign : public ADesertBoss
{
	GENERATED_BODY()
public:
	ASandSovereign();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type InReason) override;
	virtual bool AcquireTarget() override;
	virtual void BeginPattern() override;
	virtual bool AdvancePattern(float DeltaSeconds) override;
	virtual void CancelPattern() override;
	UPROPERTY(EditAnywhere, Category = "Sovereign|Animation") TObjectPtr<UAnimSequence> CastAnimation;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Sovereign") int32 PatternStep = 0;

protected:
	virtual void BeginDeath() override;

private:
	void ClearSand();
	void AddSand(const FVector& InPoint, ESandHazardShape InShape, float InRadius, float InInner, float InYaw,
				 float InDelay, float InLife, float InDamage, float InSpeed = 0.f);
	TWeakObjectPtr<AActor> Target;
	UPROPERTY() TArray<TObjectPtr<class ASandSovereignHazard>> Sand;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> BodySand;
	float PatternTime = 0.f;
	float PatternEnd = 0.f;
	float ReadyAt = 0.f;
	float EmptyTime = 0.f;
	bool PatternRunning = false;
};

UCLASS()

class S1_API ASandSovereignHazard : public AActor
{
	GENERATED_BODY()
public:
	ASandSovereignHazard();
	void Initialize(ESandHazardShape InShape, float InRadius, float InInner, float InDelay, float InLife,
					float InDamage, float InSpeed);
	virtual void Tick(float DeltaSeconds) override;

private:
	bool Contains(const FVector& InPosition) const;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Ground;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> SandMotes;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Shards;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> GroundMaterial;
	ESandHazardShape Shape = ESandHazardShape::Pit;
	float Radius = 500.f;
	float Inner = 0.f;
	float Delay = 2.5f;
	float Life = 1.f;
	float Damage = 100.f;
	float Speed = 0.f;
	float Age = 0.f;
	float NextHit = 0.f;
	float StartYaw = 0.f;
	bool Impact = false;
};
