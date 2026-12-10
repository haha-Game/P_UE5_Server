#include "Game/Combat/S1DeathComponent.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/Combat/S1SkillComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "UObject/ConstructorHelpers.h"

US1DeathComponent::US1DeathComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Animation(
		TEXT("/Game/Asset/PlayerSkins/Shared/MixamoDeath/MixamoDeathAnimation"));
	DeathAnimation = Animation.Object;
}

void US1DeathComponent::TickComponent(float DeltaTime, ELevelTick TickType,
									  FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	US1HealthComponent* Health = GetOwner()->FindComponentByClass<US1HealthComponent>();
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Health || !Mesh || !Mesh->GetSkeletalMeshAsset() || !DeathAnimation)
		return;
	if (!Health->IsAlive() && !PlayingDeath)
	{
		PreviousAnimClass = Mesh->GetAnimClass();
		PreviousPostProcessDisabled = Mesh->GetDisablePostProcessBlueprint();
		if (US1SkillComponent* Skills = GetOwner()->FindComponentByClass<US1SkillComponent>())
			Skills->CancelCast();
		Mesh->SetDisablePostProcessBlueprint(true);
		Mesh->PlayAnimation(DeathAnimation, false);
		Mesh->SetPlayRate(1.f);
		PlayingDeath = true;
	}
	else if (Health->IsAlive() && PlayingDeath)
	{
		Mesh->SetAnimInstanceClass(PreviousAnimClass);
		Mesh->SetDisablePostProcessBlueprint(PreviousPostProcessDisabled);
		PlayingDeath = false;
	}
}
