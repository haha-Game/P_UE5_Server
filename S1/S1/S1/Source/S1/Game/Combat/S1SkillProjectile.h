#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "S1SkillComponent.h"
#include "S1SkillProjectile.generated.h"

class UMaterialBillboardComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS()

class S1_API AS1SkillProjectile : public AActor
{
	GENERATED_BODY()
public:
	AS1SkillProjectile();
	uint64 NetworkProjectileId = 0;
	void ConfirmImpact(const FVector& InPoint);
	void Initialize(const FS1SkillDefinition& InDefinition, const FVector& InDirection, int32 InSlot,
					bool InApplyDamage = true, AActor* InTarget = nullptr);
	virtual void Tick(float DeltaSeconds) override;

private:
	void Impact(AActor* InTarget);
	void DamageTarget(AActor* InTarget);
	void UpdateVisuals(float DeltaSeconds);
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> VisualMaterials;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Core;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Beam;
	UPROPERTY() TObjectPtr<UMaterialBillboardComponent> ImpactSprite;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CoreMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BeamMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ImpactMaterial;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> SparkMaterials;
	FVector Side;
	FVector Up;
	UPROPERTY() TObjectPtr<UMaterialBillboardComponent> Sprite;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
	UPROPERTY() FS1SkillDefinition Definition;
	UPROPERTY() TArray<TObjectPtr<UMaterialBillboardComponent>> Trail;
	TArray<FVector> TrailPositions;
	TSet<TWeakObjectPtr<AActor>> HitActors;
	FVector Direction;
	float Age = 0.f;
	float ImpactAge = 0.f;
	bool Impacted = false;
	int32 Slot = 0;
	bool ApplyDamage = true;
	UPROPERTY(VisibleInstanceOnly) TWeakObjectPtr<AActor> HomingTarget;
	bool HasHomingTarget = false;
	TArray<TWeakObjectPtr<AActor>> FriendlyActors;
};
