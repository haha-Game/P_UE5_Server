#include "Game/Combat/S1HealthComponent.h"
#include "GameFramework/Actor.h"
#include "Game/Combat/S1PveSubsystem.h"

US1HealthComponent::US1HealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void US1HealthComponent::BeginPlay()
{
	Super::BeginPlay();
	MaxHealth = FMath::Max(1.f, MaxHealth);
	Health = MaxHealth;
	GetOwner()->OnTakeAnyDamage.AddUniqueDynamic(this, &US1HealthComponent::HandleDamage);
}

void US1HealthComponent::HandleDamage(AActor* InActor, float InDamage, const UDamageType* InDamageType,
									  AController* InInstigator, AActor* InCauser)
{
	if (GetOwner()->ActorHasTag(TEXT("ArenaParticipant")) || US1PveSubsystem::Enabled(GetWorld()))
		return;
	if (!GetOwner()->HasAuthority() || !FMath::IsFinite(InDamage) || InDamage <= 0 || !IsAlive())
		return;
	Health = FMath::Clamp(Health - InDamage, 0.f, MaxHealth);
	OnHealthChanged.Broadcast(Health, MaxHealth);
}

void US1HealthComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetOwner()->OnTakeAnyDamage.RemoveDynamic(this, &US1HealthComponent::HandleDamage);
	Super::EndPlay(EndPlayReason);
}
