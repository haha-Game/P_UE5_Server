#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "S1AreaSpell.generated.h"
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;

UCLASS()

class S1_API AS1AreaSpell : public AActor
{
	GENERATED_BODY()
public:
	AS1AreaSpell();
	void Initialize(int32 InSlot, float InDamage, bool InApplyDamage);
	virtual void Tick(float DeltaSeconds) override;

private:
	void ApplyPulse(float InDamage);
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Glyph;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Rings;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Meteors;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Flames;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Sparks;
	UPROPERTY() TObjectPtr<UPointLightComponent> Flash;
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Materials;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> DynamicMaterials;
	float Age = 0.f;
	float Damage = 0.f;
	float Radius = 650.f;
	int32 Slot = 7;
	int32 Pulses = 0;
	bool ApplyDamage = false;
};
