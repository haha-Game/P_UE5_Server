#include "Game/Combat/S1SkillComponent.h"
#include "Game/Combat/S1ProfessionAbility.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/Monsters/DesertMonster.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "EngineUtils.h"
#include "Animation/AnimInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Game/Combat/S1ArcherVisuals.h"

void US1SkillComponent::ConfigureProfession(int32 InSkin)
{
	InSkin = FMath::Clamp(InSkin, 0, 3);
	if (Profession == S1ProfessionFromId(InSkin) && !MageSkills.IsEmpty())
		return;
	if (MageSkills.IsEmpty())
		MageSkills = Skills;
	if (HasBegunPlay())
		CancelCast();
	Profession = S1ProfessionFromId(InSkin);
	if (Profession == ES1Profession::Mage)
		Skills = MageSkills;
	else
	{
		const TCHAR* Names[3][8] = {{TEXT("속사"), TEXT("강철 화살"), TEXT("삼연사"), TEXT("맹독 화살"),
									 TEXT("서리 화살"), TEXT("매의 일격"), TEXT("화살비"), TEXT("폭풍 사격")},
									{TEXT("베어내기"), TEXT("급소 찌르기"), TEXT("이연참"), TEXT("내려찍기"),
									 TEXT("올려베기"), TEXT("처형"), TEXT("회오리 베기"), TEXT("대지 분쇄")},
									{TEXT("단검 찌르기"), TEXT("교차 베기"), TEXT("그림자 난타"), TEXT("맹독 칼날"),
									 TEXT("심장 찌르기"), TEXT("마무리 일격"), TEXT("칼날 부채"), TEXT("그림자 춤")}};
		const float Damages[3][8] = {{55, 95, 114, 135, 85, 145, 210, 285},
									 {70, 95, 130, 140, 100, 155, 230, 310},
									 {60, 105, 150, 150, 115, 160, 220, 290}};
		const float Cooldowns[] = {2, 4, 5, 6, 3, 7, 9, 14};
		const TCHAR* ClassName = Profession == ES1Profession::Archer	? TEXT("Archer")
								 : Profession == ES1Profession::Warrior ? TEXT("Warrior")
																		: TEXT("Rogue");
		Skills.Reset();
		for (int32 i = 0; i < 8; ++i)
		{
			FS1SkillDefinition Skill;
			Skill.Name = Names[S1ProfessionIndex(Profession) - 1][i];
			Skill.Damage = Damages[S1ProfessionIndex(Profession) - 1][i];
			Skill.Cooldown = Cooldowns[i];
			Skill.ManaCost = 12 + i * 6;
			Skill.Range = Profession == ES1Profession::Archer	 ? 1500.f
						  : Profession == ES1Profession::Warrior ? 270.f
																 : 230.f;
			if (i >= 6)
				Skill.Range = Profession == ES1Profession::Archer ? 1500.f : 650.f;
			Skill.BlastRadius = i >= 6 ? (Profession == ES1Profession::Archer ? 600.f : 480.f) : 0.f;
			Skill.HitCount = i == 2 ? (Profession == ES1Profession::Warrior ? 2 : 3)
							 : i == 3 && Profession != ES1Profession::Warrior ? 5
							 : i == 6										  ? 4
							 : i == 7										  ? 6
																			  : 1;
			Skill.HitInterval = i == 3 && Profession != ES1Profession::Warrior ? .65f : i >= 6 ? .3f : .16f;
			Skill.Speed = i == 1 ? 2800.f : 1900.f;
			Skill.Icon = LoadObject<UTexture2D>(
				nullptr, *FString::Printf(TEXT("/Game/Asset/Professions/Icons/T_%s_%d"), ClassName, i + 1));
			Skill.Material = LoadObject<UMaterialInterface>(
				nullptr, *FString::Printf(TEXT("/Game/Asset/Professions/Effects/MI_%s_%d"), ClassName, i + 1));
			Skills.Add(Skill);
		}
	}
	ReadyTimes.Init(0, 8);
	GlobalReadyTime = 0;
	if (HasBegunPlay())
		EquipProfession();
}

float US1SkillComponent::GetCombatRange() const
{
	return Profession == ES1Profession::Archer	  ? 1100.f
		   : Profession == ES1Profession::Warrior ? 240.f
		   : Profession == ES1Profession::Rogue	  ? 205.f
												  : 1000.f;
}

bool US1SkillComponent::IsTargetInSkillRange(AActor* InTarget, int32 InSlot) const
{
	if (!IsValid(InTarget) || !Skills.IsValidIndex(InSlot - 1))
		return false;
	if (GetOwner()->ActorHasTag(TEXT("ArenaParticipant")))
	{
		const float Range = Profession == ES1Profession::Mage	   ? 1800.f
							: Profession == ES1Profession::Archer  ? 1500.f
							: InSlot >= 7						   ? 650.f
							: Profession == ES1Profession::Warrior ? 270.f
																   : 230.f;
		return FVector::DistSquared(GetOwner()->GetActorLocation(), InTarget->GetActorLocation()) <=
			   FMath::Square(Range);
	}
	const auto* Capsule = InTarget->FindComponentByClass<UCapsuleComponent>();
	// Match IOCP Room::ApplyPveRequest / TickPve: horizontal range plus exported capsule half-height allowance.
	// Center-to-center 3D distance made tall bosses unreachable even when standing at their feet.
	const float BodyAllowance = Capsule ? Capsule->GetScaledCapsuleHalfHeight() * .6f : 0.f;
	const FVector From = GetOwner()->GetActorLocation(), To = InTarget->GetActorLocation();
	return FMath::Abs(From.Z - To.Z) <= 2500.f &&
		   FVector::DistSquared2D(From, To) <= FMath::Square(Skills[InSlot - 1].Range + BodyAllowance);
}

void US1SkillComponent::EquipProfession()
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character)
		return;
	if (Staff)
	{
		Staff->DestroyComponent();
		Staff = nullptr;
	}
	if (Offhand)
	{
		Offhand->DestroyComponent();
		Offhand = nullptr;
	}
	if (Quiver)
	{
		Quiver->DestroyComponent();
		Quiver = nullptr;
	}
	for (UStaticMeshComponent* Arrow : NockedArrows)
		if (Arrow)
			Arrow->DestroyComponent();
	NockedArrows.Reset();
	NockedArrowMaterial = nullptr;
	const TCHAR* ClassName = Profession == ES1Profession::Archer	? TEXT("Archer")
							 : Profession == ES1Profession::Warrior ? TEXT("Warrior")
																	: TEXT("Rogue");
	UStaticMesh* Mesh = Profession == ES1Profession::Mage
							? StaffMesh.Get()
							: LoadObject<UStaticMesh>(
								  nullptr, *FString::Printf(TEXT("/Game/Asset/Professions/Weapons/SM_%s"),
															Profession == ES1Profession::Archer	   ? TEXT("Bow")
															: Profession == ES1Profession::Warrior ? TEXT("Sword")
																								   : TEXT("Dagger")));
	if (Profession == ES1Profession::Mage)
		CastLayerClass = LoadClass<UAnimInstance>(
			nullptr, TEXT("/Game/Blueprints/Player/Animation/ABP_StaffCastLayer.ABP_StaffCastLayer_C"));
	else
		CastLayerClass = LoadClass<UAnimInstance>(
			nullptr, *FString::Printf(TEXT("/Game/Blueprints/Player/Animation/ABP_%s.ABP_%s_C"), ClassName, ClassName));
	auto Attach = [this, Character, Mesh](FName InName, FName InBone, bool Left)
	{
		auto* Part = NewObject<UStaticMeshComponent>(GetOwner(), InName);
		Part->SetStaticMesh(Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetupAttachment(Character->GetMesh(), InBone);
		Part->SetAbsolute(false, false, true);
		// Reverse dagger grip: blade trails behind the hand while preserving the handle contact.
		const FRotator Grip = Profession == ES1Profession::Rogue
								  ? (Left ? FRotator(4.297f, -79.698f, -78.598f) : FRotator(6.317f, 89.905f, -88.016f))
							  : Profession == ES1Profession::Archer
								  ? FRotator(70.905f, 141.801f, -66.196f)
								  : FRotator(12.165f, Left ? -68.616f : 68.616f, Left ? -27.661f : 27.661f);
		Part->SetRelativeRotation(Profession == ES1Profession::Mage ? StaffGripRotation : Grip);
		Part->RegisterComponent();
		return Part;
	};
	Staff = Attach(TEXT("ProfessionWeapon"), Profession == ES1Profession::Archer ? TEXT("hand_l") : TEXT("hand_r"),
				   Profession == ES1Profession::Archer);
	if (Profession == ES1Profession::Rogue)
		Offhand = Attach(TEXT("OffhandDagger"), TEXT("hand_l"), true);
	if (Profession == ES1Profession::Archer && Character->GetMesh()->DoesSocketExist(TEXT("spine_03_x")))
	{
		Quiver = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("ArcherQuiver"));
		Quiver->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Asset/Professions/Weapons/SM_Quiver")));
		Quiver->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Quiver->SetCanEverAffectNavigation(false);
		Quiver->SetupAttachment(Character->GetMesh(), TEXT("spine_03_x"));
		Quiver->SetAbsolute(false, false, true);
		// Imported spine has a .01 bone scale; offset uses bone-local units.
		Quiver->SetRelativeLocation(FVector(0.f, -2932.879f, -140.384f));
		Quiver->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
		Quiver->SetWorldScale3D(FVector(.75f));
		Quiver->RegisterComponent();
	}
	if (Profession == ES1Profession::Archer)
	{
		NockedArrowMaterial = UMaterialInstanceDynamic::Create(Skills[0].Material, this);
		for (int32 i = 0; i < 3; ++i)
		{
			auto* Arrow = NewObject<UStaticMeshComponent>(GetOwner(), *FString::Printf(TEXT("NockedArrow%d"), i));
			Arrow->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Asset/Professions/Weapons/SM_Arrow")));
			Arrow->SetupAttachment(Character->GetMesh());
			Arrow->SetAbsolute(true, true, true);
			Arrow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Arrow->SetCanEverAffectNavigation(false);
			Arrow->SetCastShadow(false);
			Arrow->SetMaterial(0, NockedArrowMaterial);
			Arrow->SetVisibility(false);
			Arrow->RegisterComponent();
			NockedArrows.Add(Arrow);
		}
	}
	Character->GetMesh()->SetOverridePostProcessAnimBP(CastLayerClass);
}

void US1SkillComponent::CastApprovedAtTarget(int32 InSlot, const FVector& InTarget, bool InApplyDamage)
{
	if (IsCasting() || !Skills.IsValidIndex(InSlot - 1))
		return;
	AActor* Closest = nullptr;
	float Best = FMath::Square(250.f);
	for (TActorIterator<ADesertMonster> It(GetWorld()); It; ++It)
	{
		const auto* Health = It->FindComponentByClass<US1HealthComponent>();
		const float Distance = FVector::DistSquared(InTarget, It->GetActorLocation());
		if (Health && Health->IsAlive() && Distance < Best)
		{
			Best = Distance;
			Closest = *It;
		}
	}
	if (!Closest || !IsTargetInSkillRange(Closest, InSlot))
		return;
	CastAtTarget(InSlot, InTarget, InApplyDamage);
	PendingActor = Closest;
	RequiresTarget = true;
	ApprovedAICast = InApplyDamage && InSlot >= 7;
	ReadyTimes[InSlot - 1] = GetWorld()->GetTimeSeconds() + Skills[InSlot - 1].Cooldown;
}

void US1SkillComponent::ReleaseProfessionSkill()
{
	if (!PendingActor.IsValid())
		return;
	const auto& Skill = Skills[PendingSlot - 1];
	FActorSpawnParameters Params;
	Params.Owner = GetOwner();
	Params.Instigator = Cast<APawn>(GetOwner());
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Start = Profession == ES1Profession::Archer ? GetArrowLaunchOrigin()
						  : Staff							  ? Staff->GetComponentLocation()
															  : GetOwner()->GetActorLocation();
	for (UStaticMeshComponent* Arrow : NockedArrows)
		if (Arrow)
			Arrow->SetVisibility(false);
	const FVector Point = NetworkRelease											? PendingTarget
						  : PendingSlot >= 7 && Profession != ES1Profession::Archer ? GetOwner()->GetActorLocation()
																					: PendingActor->GetActorLocation();
	if (auto* Ability = GetWorld()->SpawnActor<AS1ProfessionAbility>(Start, FRotator::ZeroRotator, Params))
	{
		Ability->NetworkProjectileId = PendingSlot < 7 && Profession == ES1Profession::Archer ? NetworkProjectileId : 0;
		Ability->Initialize(Profession, PendingSlot, Skill, PendingActor.Get(), Point, PendingApplyDamage);
		if (PendingCastCost)
		{
			Mana = FMath::Max(0.f, Mana - Skill.ManaCost);
			ReadyTimes[PendingSlot - 1] = GetWorld()->GetTimeSeconds() + Skill.Cooldown;
			GlobalReadyTime = GetWorld()->GetTimeSeconds() + .25f;
			PendingCastCost = false;
		}
	}
}

float US1SkillComponent::GetProfessionAnimationTime(float InAge) const
{
	// Hold the anticipation during a three-second cast, then play the weapon release.
	if (Profession == ES1Profession::Archer)
	{
		// Mixamo's recoil clip starts at the release pose; hold the drawn bow until the projectile launches.
		return FMath::Clamp(InAge - CastDuration, 0.f, .7f);
	}
	if (Profession == ES1Profession::Warrior)
	{
		// Preserve the downloaded sword arc and recovery instead of the staff-specific IK correction.
		return CastDuration >= 3.f
				   ? FMath::Min(InAge < 2.75f ? FMath::Min(InAge, .4f) : .4f + (InAge - 2.75f) * .85f, 1.5f)
				   : FMath::Min(InAge * .85f, 1.5f);
	}
	// Use the anticipation/first stab/recovery section, avoiding a three-times-speed double stab.
	return CastDuration >= 3.f
			   ? FMath::Min(InAge < 2.75f ? .7f + FMath::Min(InAge, .25f) : .95f + (InAge - 2.75f) * 1.1f, 2.3f)
			   : FMath::Min(.7f + InAge * 1.1f, 2.3f);
}

FVector US1SkillComponent::GetArrowLaunchOrigin() const
{
	const FVector Bow = Staff ? Staff->GetComponentLocation() : GetOwner()->GetActorLocation();
	const FVector Aim = Staff ? Staff->GetForwardVector() : GetOwner()->GetActorForwardVector();
	return Bow - Aim * 30.f;
}

void US1SkillComponent::UpdateNockedArrows()
{
	if (Profession != ES1Profession::Archer)
		return;
	const bool Drawing = IsCasting() && Skills.IsValidIndex(PendingSlot - 1);
	const int32 Count = Drawing ? (PendingSlot == 3 ? 3 : 1) : 0;
	if (Drawing && NockedArrowMaterial)
		NockedArrowMaterial->SetVectorParameterValue(TEXT("Tint"), S1ArcherVisuals::Color(PendingSlot));
	const FVector Origin = GetArrowLaunchOrigin();
	// Nocked arrows follow the bow frame, never the target position.
	const FVector Aim = Staff ? Staff->GetForwardVector() : GetOwner()->GetActorForwardVector();
	const FVector Up = Staff ? Staff->GetUpVector() : FVector::UpVector;
	const FVector Right = Staff ? Staff->GetRightVector() : GetOwner()->GetActorRightVector();
	for (int32 i = 0; i < NockedArrows.Num(); ++i)
	{
		UStaticMeshComponent* Arrow = NockedArrows[i];
		if (!Arrow)
			continue;
		Arrow->SetVisibility(i < Count);
		if (i >= Count)
			continue;
		const float Fan = Count == 3 ? i - 1.f : 0.f;
		const FVector Direction = Aim.RotateAngleAxis(-Fan * S1ArcherVisuals::SpreadDegrees, Right);
		Arrow->SetWorldLocation(Origin + Up * Fan * S1ArcherVisuals::NockSpacing);
		Arrow->SetWorldRotation(Direction.Rotation());
		Arrow->SetWorldScale3D(FVector(S1ArcherVisuals::ArrowScale));
	}
}
