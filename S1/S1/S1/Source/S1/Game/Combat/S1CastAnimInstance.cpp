#include "Game/Combat/S1CastAnimInstance.h"
#include "Game/Combat/S1SkillComponent.h"
#include "Game/Combat/S1BasicAttackComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"

void US1CastAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const AActor* Owner = GetOwningActor();
	const US1SkillComponent* Skills = Owner ? Owner->FindComponentByClass<US1SkillComponent>() : nullptr;
	CastWeight = 0.f;
	if (!Skills || !GetWorld())
		return;
	const US1BasicAttackComponent* Attack = Owner->FindComponentByClass<US1BasicAttackComponent>();
	if (Attack && Attack->Attacking)
		return;
	const float Age = GetWorld()->GetTimeSeconds() - Skills->LastCastStart;
	const ES1Profession Profession = Skills->GetProfessionType();
	const float Duration = Skills->GetCastDuration() >= 3.f ? (S1IsMeleeProfession(Profession)		 ? 4.f
															   : Profession == ES1Profession::Archer ? 3.7f
																									 : 3.4f)
															: (Profession == ES1Profession::Warrior	 ? 1.75f
															   : Profession == ES1Profession::Rogue	 ? 1.45f
															   : Profession == ES1Profession::Archer ? 1.2f
																									 : 1.1f);
	if (Profession == ES1Profession::Warrior)
	{
		// Keep the sword raised using the source guard pose; locomotion still supplies the legs.
		const bool Active = Age >= 0.f && Age < Duration;
		const float Blend =
			Active ? FMath::SmoothStep(0.f, .15f, Age) * (1.f - FMath::SmoothStep(Duration - .28f, Duration, Age))
				   : 0.f;
		CastTime = FMath::Lerp(.27f, Skills->GetProfessionAnimationTime(Age), Blend);
		CastWeight = FMath::Lerp(.9f, 1.f, Blend);
		return;
	}
	if (Age < 0.f || Age >= Duration)
		return;
	// Both arms and their parent torso use the same source pose to avoid shoulder twisting.
	// Sample only the upright two-hand raise (source frames 38-52), excluding its crouch/twist.
	CastTime = Skills->GetProfessionType() == ES1Profession::Mage
				   ? 37.f / 30.f + FMath::Clamp(Age / Duration, 0.f, 1.f) * (14.f / 30.f)
				   : Skills->GetProfessionAnimationTime(Age);
	const float In = FMath::SmoothStep(0.f, .15f, Age);
	const float Out = 1.f - FMath::SmoothStep(Duration - .28f, Duration, Age);
	CastWeight = In * Out;
}
