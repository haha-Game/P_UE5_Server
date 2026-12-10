#include "Game/Character/S1AppearanceMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

US1AppearanceMesh::US1AppearanceMesh()
{
	bEnableUpdateRateOptimizations = false;
	BoundsScale = 1.5f;
}

void US1AppearanceMesh::SetProportions(float InHead, float InLeg, float InTorso)
{
	auto Clamp = [](float Value, float Min, float Max)
	{
		return FMath::IsFinite(Value) && Value > 0 ? FMath::Clamp(Value, Min, Max) : 1.f;
	};
	HeadScale = Clamp(InHead, .8f, 1.3f);
	LegScale = Clamp(InLeg, .9f, 1.2f);
	TorsoScale = Clamp(InTorso, .85f, 1.2f);
}

void US1AppearanceMesh::FinalizeBoneTransform()
{
	// Modify only a newly evaluated buffer, before it becomes the readable/render pose.
	if (bNeedToFlipSpaceBaseBuffers && GetSkeletalMeshAsset() &&
		(!FMath::IsNearlyEqual(HeadScale, 1.f) || !FMath::IsNearlyEqual(LegScale, 1.f) ||
		 !FMath::IsNearlyEqual(TorsoScale, 1.f)))
	{
		auto& Pose = GetEditableComponentSpaceTransforms();
		const auto& Ref = GetSkeletalMeshAsset()->GetRefSkeleton();
		const int32 Head = GetBoneIndex(TEXT("head_x")), Spine = GetBoneIndex(TEXT("spine_01_x"));
		const int32 Left = GetBoneIndex(TEXT("thigh_stretch_l")), Right = GetBoneIndex(TEXT("thigh_stretch_r"));
		const int32 FootL = GetBoneIndex(TEXT("foot_l")), FootR = GetBoneIndex(TEXT("foot_r"));
		auto Child = [&Ref](int32 Index, int32 Root)
		{
			if (Root < 0)
				return false;
			while (Index >= 0)
			{
				if (Index == Root)
					return true;
				Index = Ref.GetParentIndex(Index);
			}
			return false;
		};
		if (Pose.IsValidIndex(Head) && Pose.IsValidIndex(Spine) && Pose.IsValidIndex(FootL) &&
			Pose.IsValidIndex(FootR) && Pose.IsValidIndex(Left) && Pose.IsValidIndex(Right) &&
			Pose.Num() <= Ref.GetNum())
		{
			const FVector HipL = Pose[Left].GetTranslation(), HipR = Pose[Right].GetTranslation();
			const float Lift =
				(LegScale - 1.f) *
				((HipL.Z + HipR.Z - Pose[FootL].GetTranslation().Z - Pose[FootR].GetTranslation().Z) * .5f);
			for (int32 i = 1; i < Pose.Num(); ++i)
			{
				if (Child(i, Left) || Child(i, Right))
				{
					const FVector Hip = Child(i, Left) ? HipL : HipR;
					Pose[i].SetTranslation(Hip + (Pose[i].GetTranslation() - Hip) * LegScale);
					Pose[i].SetScale3D(Pose[i].GetScale3D() * LegScale);
				}
				Pose[i].AddToTranslation(FVector(0, 0, Lift));
			}
			const FVector TorsoOrigin = Pose[Spine].GetTranslation();
			for (int32 i = 0; i < Pose.Num(); ++i)
				if (Child(i, Spine))
				{
					Pose[i].SetTranslation(TorsoOrigin + (Pose[i].GetTranslation() - TorsoOrigin) * TorsoScale);
					Pose[i].SetScale3D(Pose[i].GetScale3D() * TorsoScale);
				}
			const FVector HeadOrigin = Pose[Head].GetTranslation();
			const float HeadCorrection = HeadScale / TorsoScale;
			for (int32 i = 0; i < Pose.Num(); ++i)
				if (Child(i, Head))
				{
					Pose[i].SetTranslation(HeadOrigin + (Pose[i].GetTranslation() - HeadOrigin) * HeadCorrection);
					Pose[i].SetScale3D(Pose[i].GetScale3D() * HeadCorrection);
				}
		}
	}
	// Curves exist only on locomotion clips and fade with their pose weight.
	// Shift the whole rendered pose equally: no joint rotation, capsule or network-position changes.
	if (bNeedToFlipSpaceBaseBuffers && GetSkeletalMeshAsset())
	{
		if (ContactMesh.Get() != GetSkeletalMeshAsset())
		{
			ContactMesh = GetSkeletalMeshAsset();
			ContactTerrainTarget = ContactTerrainOffset = 0.f;
			NextContactProbeTime = 0.0;
			LastContactUpdateTime = -1.0;
			bBananaSoles = GetSkeletalMeshAsset()->GetPathName().Contains(TEXT("/PlayerSkins/Banana/"));
		}
		if (const UAnimInstance* Animation = GetAnimInstance())
		{
			static const FName NormalCurve(TEXT("WalkSoleOffset"));
			static const FName BananaCurve(TEXT("WalkSoleOffsetBanana"));
			float Offset = Animation->GetCurveValue(bBananaSoles ? BananaCurve : NormalCurve);
			static const FName WeightCurve(TEXT("WalkContactWeight"));
			const float Weight = FMath::Clamp(Animation->GetCurveValue(WeightCurve), 0.f, 1.f);
			const ACharacter* Character = Cast<ACharacter>(GetOwner());
			const bool bFalling =
				Character && Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling();
			UWorld* World = GetWorld();
			if (Weight > .05f && !bFalling && World && World->IsGameWorld())
			{
				const double Now = World->GetTimeSeconds();
				if (Now >= NextContactProbeTime)
				{
					NextContactProbeTime = Now + 1.0 / 30.0;
					static const FName NormalX(TEXT("WalkContactX")), NormalY(TEXT("WalkContactY"));
					static const FName BananaX(TEXT("WalkContactXBanana")), BananaY(TEXT("WalkContactYBanana"));
					// The baked contact point follows the original pose. Curves fade with the locomotion blend.
					const FVector LocalContact(Animation->GetCurveValue(bBananaSoles ? BananaX : NormalX) / Weight,
											   Animation->GetCurveValue(bBananaSoles ? BananaY : NormalY) / Weight,
											   .35f);
					const FVector WorldContact = GetComponentTransform().TransformPosition(LocalContact);
					FHitResult Ground;
					FCollisionObjectQueryParams Objects;
					Objects.AddObjectTypesToQuery(ECC_WorldStatic);
					FCollisionQueryParams Query(SCENE_QUERY_STAT(WalkContact), false, GetOwner());
					if (World->LineTraceSingleByObjectType(Ground, WorldContact + FVector(0, 0, 35),
														   WorldContact - FVector(0, 0, 45), Objects, Query) &&
						Ground.ImpactNormal.Z > .65f)
					{
						const float ScaleZ = FMath::Max(GetComponentScale().Z, .01f);
						ContactTerrainTarget =
							FMath::Clamp((Ground.ImpactPoint.Z + .4f - WorldContact.Z) / ScaleZ, -6.f, 6.f);
					}
					else
						ContactTerrainTarget = 0.f;
				}
			}
			else
			{
				ContactTerrainTarget = 0.f;
				NextContactProbeTime = 0.0;
			}
			if (World && World->IsGameWorld())
			{
				// A trace produces a target, never a stepped render offset. Update once per
				// world frame even if animation evaluation/pose inspection runs more than once.
				const double Now = World->GetTimeSeconds();
				if (LastContactUpdateTime < 0.0 || Now < LastContactUpdateTime)
				{
					ContactTerrainOffset = 0.f;
					LastContactUpdateTime = Now;
				}
				const float Step = FMath::Clamp(float(Now - LastContactUpdateTime), 0.f, .05f);
				if (Step > 0.f)
				{
					const float Desired =
						FMath::Lerp(ContactTerrainOffset, ContactTerrainTarget, 1.f - FMath::Exp(-8.f * Step));
					ContactTerrainOffset += FMath::Clamp(Desired - ContactTerrainOffset, -20.f * Step, 20.f * Step);
					LastContactUpdateTime = Now;
				}
				Offset += ContactTerrainOffset * Weight;
			}
			if (FMath::IsFinite(Offset) && !FMath::IsNearlyZero(Offset))
			{
				// The editable buffer is fresh even on URO interpolation frames; never accumulate offsets.
				const FVector Translation(0.f, 0.f, FMath::Clamp(Offset, -12.f, 4.f));
				for (FTransform& Bone : GetEditableComponentSpaceTransforms())
					Bone.AddToTranslation(Translation);
			}
		}
	}
	Super::FinalizeBoneTransform();
}
