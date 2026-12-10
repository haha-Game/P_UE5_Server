#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

struct FNetworkMotionBuffer
{
	struct FSample
	{
		double Time;
		FVector Position;
		FRotator Rotation;
	};

	TArray<FSample> Samples;

	void Add(double InTime, const FVector& InPosition, const FRotator& InRotation)
	{
		if (!Samples.IsEmpty() && (InTime - Samples.Last().Time > 1. ||
								   FVector::DistSquared(Samples.Last().Position, InPosition) > FMath::Square(1800.f)))
			Samples.Reset();
		if (!Samples.IsEmpty() && InTime <= Samples.Last().Time)
			Samples.Last() = {InTime, InPosition, InRotation};
		else
			Samples.Add({InTime, InPosition, InRotation});
		if (Samples.Num() > 32)
			Samples.RemoveAt(0);
	}

	bool Evaluate(double InTime, FVector& OutPosition, FRotator& OutRotation)
	{
		while (Samples.Num() > 2 && Samples[1].Time <= InTime)
			Samples.RemoveAt(0);
		if (Samples.IsEmpty())
			return false;
		OutPosition = Samples[0].Position;
		OutRotation = Samples[0].Rotation;
		if (Samples.Num() > 1)
		{
			const auto& A = Samples[0];
			const auto& B = Samples[1];
			const float Alpha = FMath::Clamp(float((InTime - A.Time) / FMath::Max(.001, B.Time - A.Time)), 0.f, 1.f);
			OutPosition = FMath::Lerp(A.Position, B.Position, Alpha);
			OutRotation = FMath::Lerp(A.Rotation, B.Rotation, Alpha);
		}
		return true;
	}
};

// Nav samples describe gameplay positions; fit only the rendered mesh to the actual floor.
struct FNetworkGroundPresentation
{
	double NextTrace = 0;
	float BaseZ = 0, Offset = 0;
	bool Initialized = false;

	void Update(ACharacter* InActor, float InDeltaTime)
	{
		auto* Mesh = InActor->GetMesh();
		if (!Initialized)
		{
			BaseZ = Mesh->GetRelativeLocation().Z;
			Initialized = true;
		}
		const double Now = InActor->GetWorld()->GetTimeSeconds();
		if (Now >= NextTrace)
		{
			NextTrace = Now + .1;
			const FVector Foot = InActor->GetActorLocation() -
								 FVector(0, 0, InActor->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(NetworkVisualGround), true, InActor);
			FCollisionObjectQueryParams Objects;
			Objects.AddObjectTypesToQuery(ECC_WorldStatic);
			if (InActor->GetWorld()->LineTraceSingleByObjectType(Hit, Foot + FVector(0, 0, 150),
																 Foot - FVector(0, 0, 300), Objects, Params) &&
				!Hit.bStartPenetrating && Hit.ImpactNormal.Z > .65f && FMath::Abs(Hit.ImpactPoint.Z - Foot.Z) < 150.f)
				Offset = Hit.ImpactPoint.Z - Foot.Z + 2.f;
		}
		FVector Relative = Mesh->GetRelativeLocation();
		Relative.Z = FMath::FInterpTo(Relative.Z, BaseZ + Offset / FMath::Max(.01f, InActor->GetActorScale3D().Z),
									  InDeltaTime, 20.f);
		Mesh->SetRelativeLocation(Relative);
	}
};
