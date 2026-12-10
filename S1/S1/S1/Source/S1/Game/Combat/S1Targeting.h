#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"

namespace S1Targeting
{
	inline constexpr float MaxRange = 1800.f;

	inline bool IsInRange(const AActor* InViewer, const AActor* InTarget)
	{
		if (!IsValid(InViewer) || !IsValid(InTarget))
			return false;
		const ACharacter* Character = Cast<ACharacter>(InTarget);
		const float Radius = Character ? Character->GetCapsuleComponent()->GetScaledCapsuleRadius() : 0.f;
		return FVector::DistSquared(InViewer->GetActorLocation(), InTarget->GetActorLocation()) <=
			   FMath::Square(MaxRange + Radius);
	}
}
