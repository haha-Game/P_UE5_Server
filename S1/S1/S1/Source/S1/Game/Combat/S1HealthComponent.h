#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "S1HealthComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FS1HealthChanged, float, Health, float, MaxHealth);

/** Health presentation shared by players and monsters; online values come from the IOCP server. */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))

class S1_API US1HealthComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	US1HealthComponent();
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health", meta = (ClampMin = "1")) float MaxHealth = 1000.f;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Health") float Health = 1000.f;
	UPROPERTY(BlueprintAssignable, Category = "Health") FS1HealthChanged OnHealthChanged;

	UFUNCTION(BlueprintPure, Category = "Health") bool IsAlive() const
	{
		return Health > 0.f;
	}

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	UFUNCTION()
	void HandleDamage(AActor* InActor, float InDamage, const UDamageType* InDamageType, AController* InInstigator,
					  AActor* InCauser);
};
