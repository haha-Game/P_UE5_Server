#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "S1DeathComponent.generated.h"

class UAnimInstance;
class UAnimSequence;

/** Presentation of the existing health state; does not change packet or movement authority. */
UCLASS(ClassGroup = (Combat))

class S1_API US1DeathComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	US1DeathComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
							   FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY() TObjectPtr<UAnimSequence> DeathAnimation;
	UPROPERTY() TSubclassOf<UAnimInstance> PreviousAnimClass;
	bool PlayingDeath = false;
	bool PreviousPostProcessDisabled = false;
};
