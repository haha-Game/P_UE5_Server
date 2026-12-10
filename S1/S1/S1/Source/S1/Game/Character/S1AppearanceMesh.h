#pragma once
#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "S1AppearanceMesh.generated.h"

/** Applies cosmetic proportions to each freshly evaluated pose, without editing animation assets. */
UCLASS()

class S1_API US1AppearanceMesh : public USkeletalMeshComponent
{
	GENERATED_BODY()
public:
	US1AppearanceMesh();
	UFUNCTION(BlueprintCallable) void SetProportions(float InHead, float InLeg, float InTorso);
	UPROPERTY(BlueprintReadOnly) float HeadScale = 1.f;
	UPROPERTY(BlueprintReadOnly) float LegScale = 1.f;
	UPROPERTY(BlueprintReadOnly) float TorsoScale = 1.f;
	virtual void FinalizeBoneTransform() override;

private:
	TWeakObjectPtr<USkeletalMesh> ContactMesh;
	bool bBananaSoles = false;
	double NextContactProbeTime = 0.0;
	float ContactTerrainOffset = 0.f;
	float ContactTerrainTarget = 0.f;
	double LastContactUpdateTime = -1.0;
};
