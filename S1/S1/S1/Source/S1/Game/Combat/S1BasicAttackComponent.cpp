#include "Game/Combat/S1BasicAttackComponent.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/Monsters/DesertMonster.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"
#include "Game/Party/S1PartySubsystem.h"

US1BasicAttackComponent::US1BasicAttackComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	static ConstructorHelpers::FObjectFinder<UAnimSequence> DefaultAttack(
		TEXT("/Game/Asset/PlayerSkins/Apple/Combat/VerticalStrike/apple_verticalstrikeAnimation"));
	AttackAnimation = DefaultAttack.Object;
	PreviousMode = EAnimationMode::AnimationBlueprint;
}

void US1BasicAttackComponent::TryAttack()
{
	// Skill-only combat. Keep this Blueprint-compatible entry point inert.
}

void US1BasicAttackComponent::ApplyHit()
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	US1HealthComponent* Health = GetOwner()->FindComponentByClass<US1HealthComponent>();
	if (!Attacking || !Character || !Character->HasAuthority() || !Health || !Health->IsAlive())
		return;
	const FVector Start = Character->GetActorLocation();
	const FVector Forward = Character->GetActorForwardVector();
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(S1BasicAttack), false, Character);
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, Start, Start + Forward * AttackReach, FQuat::Identity, Objects,
									   FCollisionShape::MakeSphere(AttackRadius), Query);
	ADesertMonster* Nearest = nullptr;
	float NearestDistance = TNumericLimits<float>::Max();
	for (const FHitResult& Hit : Hits)
	{
		ADesertMonster* Monster = Cast<ADesertMonster>(Hit.GetActor());
		if (!Monster)
			continue;
		US1HealthComponent* TargetHealth = Monster->FindComponentByClass<US1HealthComponent>();
		if (!TargetHealth || !TargetHealth->IsAlive())
			continue;
		const FVector Delta = Monster->GetActorLocation() - Start;
		if (FVector::DotProduct(Forward, Delta.GetSafeNormal2D()) < .25f)
			continue;
		FCollisionQueryParams Sight(SCENE_QUERY_STAT(S1AttackSight), false, Character);
		Sight.AddIgnoredActor(Monster);
		FHitResult Block;
		if (GetWorld()->LineTraceSingleByChannel(Block, Start, Monster->GetActorLocation(), ECC_Visibility, Sight))
			continue;
		if (Delta.SizeSquared() < NearestDistance)
		{
			Nearest = Monster;
			NearestDistance = Delta.SizeSquared();
		}
	}
	if (Nearest)
		UGameplayStatics::ApplyDamage(Nearest, AttackDamage, Character->GetController(), Character, nullptr);
}

void US1BasicAttackComponent::FinishAttack()
{
	Attacking = false;
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		USkeletalMeshComponent* Mesh = Character->GetMesh();
		if (PreviousMode == EAnimationMode::AnimationBlueprint && PreviousAnimClass)
			Mesh->SetAnimInstanceClass(PreviousAnimClass);
		else
			Mesh->SetAnimationMode(PreviousMode);
	}
}

void US1BasicAttackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorld()->GetTimerManager().ClearTimer(ImpactTimer);
	GetWorld()->GetTimerManager().ClearTimer(FinishTimer);
	Super::EndPlay(EndPlayReason);
}
