#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "S1CastAnimInstance.generated.h"

// Post-process layer: the existing locomotion graph supplies the base pose.
UCLASS(Transient, Blueprintable)

class S1_API US1CastAnimInstance : public UAnimInstance
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintReadOnly, Category = "Casting") float CastTime = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Casting") float CastWeight = 0.f;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
};
