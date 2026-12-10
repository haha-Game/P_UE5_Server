#include "Game/Combat/PlayerHitShake.h"

UPlayerHitShake::UPlayerHitShake(const FObjectInitializer& InInitializer) : Super(InInitializer)
{
	bSingleInstance = true;
	SetRootShakePattern(CreateDefaultSubobject<UPlayerHitShakePattern>(TEXT("HitPattern")));
}

void UPlayerHitShakePattern::UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params,
													FCameraShakePatternUpdateResult& OutResult)
{
	Age += Params.DeltaTime;
	const float Fade = FMath::Square(FMath::Max(0.f, 1.f - Age / .28f));
	OutResult.Location = FVector(-3.f, FMath::Sin(Age * 79.f) * 2.f, FMath::Sin(Age * 63.f) * 3.f) * Fade;
	OutResult.Rotation =
		FRotator(FMath::Sin(Age * 47.f) * 1.25f, FMath::Sin(Age * 61.f) * .3f, FMath::Sin(Age * 53.f) * .55f) * Fade;
}
