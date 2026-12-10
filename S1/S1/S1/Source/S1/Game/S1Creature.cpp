#include "Game/S1Creature.h"
#include "Game/Combat/S1HealthComponent.h"

AS1Creature::AS1Creature(const FObjectInitializer& InInitializer) : Super(InInitializer)
{
	HealthComponent = CreateDefaultSubobject<US1HealthComponent>(TEXT("HealthComponent"));
}

bool AS1Creature::IsCreatureAlive() const
{
	return HealthComponent && HealthComponent->IsAlive();
}
