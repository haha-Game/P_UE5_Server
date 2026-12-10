#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/Combat/S1SkillComponent.h"
#include "S1ProfessionAbility.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/** Weapon attacks use one explicit victim; only slots 7 and 8 enumerate an area. */
UCLASS()

class S1_API AS1ProfessionAbility : public AActor
{
	GENERATED_BODY()
public:
	AS1ProfessionAbility();
	uint64 NetworkProjectileId = 0;
	void ConfirmImpact(const FVector& InPoint);
	bool NetworkImpactConfirmed = false;
	void Initialize(ES1Profession InProfession, int32 InSlot, const FS1SkillDefinition& InSkill, AActor* InTarget,
					const FVector& InPoint, bool InApplyDamage);
	virtual void Tick(float DeltaSeconds) override;

private:
	void HitTarget(AActor* InActor, float InDamage);
	void Pulse();
	void UpdateVisuals(float InLife, float InFade);
	UPROPERTY() FS1SkillDefinition Skill;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Weapon;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Glyph;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Blades;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Sparks;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Glow;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SparkGlow;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GroundGlow;
	TWeakObjectPtr<AActor> Target;
	FVector Point = FVector::ZeroVector;
	FVector Origin = FVector::ZeroVector;
	FVector LaunchOrigin = FVector::ZeroVector;
	ES1Profession Profession = ES1Profession::Mage;
	int32 Slot = 1;
	int32 Pulses = 0;
	float Age = 0.f;
	float ImpactTime = 0.f;
	bool ApplyDamage = false;
	bool Impacted = false;
};
