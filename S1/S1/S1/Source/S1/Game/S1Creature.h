#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "S1Creature.generated.h"
class US1HealthComponent;

/** Common living actor. Input, network movement and species AI belong to subclasses. */
UCLASS(Abstract)

class S1_API AS1Creature : public ACharacter
{
	GENERATED_BODY()
public:
	AS1Creature(const FObjectInitializer& InInitializer = FObjectInitializer::Get());

	UFUNCTION(BlueprintPure, Category = "Creature") US1HealthComponent* GetHealthComponent() const
	{
		return HealthComponent;
	}

	UFUNCTION(BlueprintPure, Category = "Creature") bool IsCreatureAlive() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Creature") TObjectPtr<US1HealthComponent> HealthComponent;
};
