#include "Game/Combat/S1ProfessionAbility.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/Monsters/DesertMonster.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Math/RotationMatrix.h"
#include "Game/Combat/S1ArcherVisuals.h"

AS1ProfessionAbility::AS1ProfessionAbility()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("AbilityRoot")));
	Weapon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Arrow"));
	Glyph = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GroundRing"));
	Blades = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WeaponTrails"));
	Sparks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ImpactSparks"));
	for (UStaticMeshComponent* Part : {Weapon.Get(), Glyph.Get(), static_cast<UStaticMeshComponent*>(Blades.Get()),
									   static_cast<UStaticMeshComponent*>(Sparks.Get())})
	{
		Part->SetupAttachment(RootComponent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetReceivesDecals(false);
	}
}

void AS1ProfessionAbility::Initialize(ES1Profession InProfession, int32 InSlot, const FS1SkillDefinition& InSkill,
									  AActor* InTarget, const FVector& InPoint, bool InApplyDamage)
{
	Profession = InProfession;
	Slot = InSlot;
	Skill = InSkill;
	Target = InTarget;
	Point = InPoint;
	ApplyDamage = InApplyDamage;
	Origin = GetActorLocation();
	LaunchOrigin = Origin;
	const bool Area = Slot >= 7;
	const TCHAR* BladeMesh = TEXT("/Game/Asset/Professions/Weapons/SM_Slash");
	if (Profession == ES1Profession::Archer)
		BladeMesh = Slot == 4	? TEXT("/Engine/BasicShapes/Sphere")
					: Slot == 5 ? TEXT("/Engine/BasicShapes/Cone")
					: Slot == 6 ? TEXT("/Game/Asset/Professions/Weapons/SM_Slash")
								: TEXT("/Game/Asset/Professions/Weapons/SM_Arrow");
	if (Profession == ES1Profession::Warrior)
		BladeMesh = Slot == 2 || Slot == 6	 ? TEXT("/Game/Asset/Professions/Weapons/SM_Sword")
					: Slot == 4 || Slot == 8 ? TEXT("/Engine/BasicShapes/Cone")
											 : TEXT("/Game/Asset/Professions/Weapons/SM_Slash");
	if (Profession == ES1Profession::Rogue)
		BladeMesh = Slot == 2 || Slot == 6 ? TEXT("/Game/Asset/Professions/Weapons/SM_Slash")
					: Slot == 4			   ? TEXT("/Engine/BasicShapes/Sphere")
										   : TEXT("/Game/Asset/Professions/Weapons/SM_Dagger");
	Blades->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, BladeMesh));
	Weapon->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Asset/Professions/Weapons/SM_Arrow")));
	Glyph->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane")));
	Sparks->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone")));
	Glow = UMaterialInstanceDynamic::Create(Skill.Material, this);
	if (Glow)
	{
		Blades->SetMaterial(0, Glow);
		SparkGlow = UMaterialInstanceDynamic::Create(Skill.Material, this);
		Sparks->SetMaterial(0, SparkGlow);
		const FLinearColor Highlight = Profession == ES1Profession::Archer
										   ? (Slot == 4 ? FLinearColor(.6f, 4.f, .06f) : FLinearColor(.2f, 3.f, 4.f))
									   : Profession == ES1Profession::Rogue
										   ? (Slot == 4 ? FLinearColor(.3f, 4.f, .03f) : FLinearColor(3.f, .3f, 4.f))
										   : FLinearColor(4.f, 2.f, .3f);
		if (SparkGlow)
			SparkGlow->SetVectorParameterValue(TEXT("Tint"), Highlight);
		if (Profession == ES1Profession::Archer || Profession == ES1Profession::Rogue)
		{
			const FLinearColor ClassColor = Profession == ES1Profession::Archer
												? (Slot == 4   ? FLinearColor(.2f, 2.f, .01f)
												   : Slot == 5 ? FLinearColor(.3f, 1.5f, 3.f)
															   : FLinearColor(.03f, 1.6f, 2.5f))
											: Slot == 4 ? FLinearColor(.1f, 2.f, .01f)
											: Slot == 6 ? FLinearColor(2.5f, .02f, .3f)
														: FLinearColor(1.4f, .04f, 2.5f);
			Glow->SetVectorParameterValue(TEXT("Tint"), ClassColor);
		}
		if (Profession == ES1Profession::Warrior)
		{
			const FLinearColor Color = Slot == 6				? FLinearColor(3.f, .08f, .015f)
									   : Slot == 4 || Slot == 8 ? FLinearColor(2.5f, .45f, .025f)
																: FLinearColor(3.f, 1.4f, .12f);
			Glow->SetVectorParameterValue(TEXT("Tint"), Color);
		}
	}
	if (Profession == ES1Profession::Archer && Glow)
	{
		Glow->SetVectorParameterValue(TEXT("Tint"), S1ArcherVisuals::Color(Slot));
		Weapon->SetMaterial(0, Glow);
		Weapon->SetRelativeScale3D(FVector(S1ArcherVisuals::ArrowScale));
	}
	Weapon->SetVisibility(Profession == ES1Profession::Archer && Slot != 3);
	Glyph->SetVisibility(Area);
	if (Area)
	{
		FHitResult Ground;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(ProfessionGround), false, GetOwner());
		if (GetWorld()->LineTraceSingleByObjectType(Ground, Point + FVector(0, 0, 100), Point - FVector(0, 0, 3000),
													FCollisionObjectQueryParams(ECC_WorldStatic), Query))
			Point = Ground.ImpactPoint;
		SetActorLocation(Point);
		Origin = Point;
		GroundGlow = UMaterialInstanceDynamic::Create(
			LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Asset/Skills/Area/M_AreaGlyph")), this);
		if (GroundGlow)
		{
			GroundGlow->SetVectorParameterValue(TEXT("Tint"),
												Profession == ES1Profession::Archer	   ? FLinearColor(.02f, .7f, 1)
												: Profession == ES1Profession::Warrior ? FLinearColor(1, .4f, .025f)
																					   : FLinearColor(.65f, .05f, 1));
			GroundGlow->SetScalarParameterValue(TEXT("Mode"), Slot == 7 ? 0.f : 2.f);
			Glyph->SetMaterial(0, GroundGlow);
		}
		Glyph->SetRelativeLocation(FVector(0, 0, 5));
		Glyph->SetRelativeScale3D(FVector(Skill.BlastRadius * .02f, Skill.BlastRadius * .02f, 1));
	}
	for (int32 i = 0; i < 24; ++i)
		Blades->AddInstance(FTransform(FVector(0, 0, -10000)));
	for (int32 i = 0; i < 20; ++i)
		Sparks->AddInstance(FTransform(FVector(0, 0, -10000)));
	ImpactTime = Area ? .4f
				 : Profession == ES1Profession::Archer
					 ? FMath::Clamp(FVector::Distance(Origin, Point) / Skill.Speed, .1f, 1.2f)
					 : .08f;
	SetLifeSpan(NetworkProjectileId ? 8.f : ImpactTime + (Skill.HitCount - 1) * Skill.HitInterval + 1.2f);
}

void AS1ProfessionAbility::HitTarget(AActor* InActor, float InDamage)
{
	if (!ApplyDamage || !IsValid(InActor) || !InActor->IsA<ADesertMonster>())
		return;
	const auto* Health = InActor->FindComponentByClass<US1HealthComponent>();
	if (!Health || !Health->IsAlive())
		return;
	FHitResult Wall;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ProfessionSight), false, GetOwner());
	Query.AddIgnoredActor(this);
	Query.AddIgnoredActor(InActor);
	const FVector Start = Slot >= 7 ? Point + FVector(0, 0, 90) : GetOwner()->GetActorLocation();
	if (GetWorld()->LineTraceSingleByChannel(Wall, Start, InActor->GetActorLocation(), ECC_Visibility, Query))
		return;
	if (Slot == 6 && Profession != ES1Profession::Archer && Health->Health < Health->MaxHealth * .35f)
		InDamage *= 1.6f;
	UGameplayStatics::ApplyDamage(InActor, InDamage, GetInstigatorController(), this, nullptr);
}

void AS1ProfessionAbility::Pulse()
{
	const float Damage = Skill.Damage / FMath::Max(1, Skill.HitCount);
	if (Slot < 7)
	{
		if (Target.IsValid())
		{
			// Arrows home; sword/dagger follow-up hits still require melee reach.
			const auto* Skills = GetOwner()->FindComponentByClass<US1SkillComponent>();
			if (Profession == ES1Profession::Archer || (Skills && Skills->IsTargetInSkillRange(Target.Get(), Slot)))
				HitTarget(Target.Get(), Damage);
		}
	}
	else
	{
		for (TActorIterator<ADesertMonster> It(GetWorld()); It; ++It)
			if (FVector::Dist2D(Point, It->GetActorLocation()) <= Skill.BlastRadius &&
				FMath::Abs(Point.Z - It->GetActorLocation().Z) < 550.f)
				HitTarget(*It, Damage);
	}
}

void AS1ProfessionAbility::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (!IsValid(GetOwner()))
	{
		Destroy();
		return;
	}
	const bool Area = Slot >= 7;
	if (!Area && Target.IsValid())
		Point = Target->GetActorLocation();
	if (!Area && Profession == ES1Profession::Archer && !Impacted)
	{
		const FVector Position = FMath::Lerp(Origin, Point, FMath::Clamp(Age / ImpactTime, 0.f, 1.f));
		FHitResult Wall;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(ArrowWall), false, GetOwner());
		Query.AddIgnoredActor(this);
		if (!NetworkProjectileId &&
			GetWorld()->LineTraceSingleByObjectType(Wall, GetActorLocation(), Position,
													FCollisionObjectQueryParams(ECC_WorldStatic), Query))
		{
			Destroy();
			return;
		}
		SetActorRotation((Point - GetActorLocation()).Rotation());
		SetActorLocation(Position);
		Weapon->SetRelativeRotation(FRotator(0, 0, 0));
	}
	while ((!NetworkProjectileId || NetworkImpactConfirmed) && Pulses < Skill.HitCount &&
		   Age >= ImpactTime + Pulses * Skill.HitInterval)
	{
		Pulse();
		++Pulses;
		Impacted = true;
	}
	const float Life = NetworkProjectileId && !NetworkImpactConfirmed ? 0.f : FMath::Max(0.f, Age - ImpactTime);
	const float Duration = (Skill.HitCount - 1) * Skill.HitInterval + .65f;
	const float Fade = 1.f - FMath::Clamp((Life - Duration + .5f) / .5f, 0.f, 1.f);
	Weapon->SetVisibility(Profession == ES1Profession::Archer && Slot != 3 && !Impacted);
	if (Profession == ES1Profession::Archer && Area && !Impacted)
	{
		const float Travel = FMath::Clamp(Age / ImpactTime, 0.f, 1.f);
		const FVector Arc =
			FMath::Lerp(LaunchOrigin, Point, Travel) + FVector::UpVector * FMath::Sin(Travel * PI) * 250.f;
		const FVector Tangent = (Point - LaunchOrigin) + FVector::UpVector * (FMath::Cos(Travel * PI) * PI * 250.f);
		Weapon->SetWorldLocation(Arc);
		Weapon->SetWorldRotation(Tangent.Rotation());
	}
	if (GroundGlow)
	{
		GroundGlow->SetScalarParameterValue(TEXT("Age"), Age);
		GroundGlow->SetScalarParameterValue(TEXT("Fade"), Fade);
	}
	if (Glow)
		Glow->SetScalarParameterValue(TEXT("Fade"), Fade);
	if (SparkGlow)
		SparkGlow->SetScalarParameterValue(TEXT("Fade"), Fade);
	UpdateVisuals(Life, Fade);
}

void AS1ProfessionAbility::UpdateVisuals(float InLife, float InFade)
{
	const bool Area = Slot >= 7;
	FVector Forward = (Point - Origin).GetSafeNormal2D();
	if (Forward.IsNearlyZero())
		Forward = GetOwner()->GetActorForwardVector();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const float Yaw = Forward.Rotation().Yaw;
	const float Strike = FMath::Clamp(InLife / .32f, 0.f, 1.f);
	const float Burst = 1.f - FMath::Clamp(InLife / 1.f, 0.f, 1.f);
	for (int32 i = 0; i < 24; ++i)
	{
		const float Phase = i * 2.399963f;
		FVector Position = Point, Scale = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		if (Profession == ES1Profession::Archer && !Area)
		{
			const FVector Flight = GetActorLocation();
			if (Slot == 1 && i < 5)
			{
				Position = Flight - Forward * i * 22.f;
				Rotation = Forward.Rotation();
				Scale = FVector(.8f - i * .1f, .3f, .3f) * (Impacted ? Burst : 1.f);
			}
			if (Slot == 2 && i < 3)
			{
				Position = Flight - Forward * i * 42.f;
				Rotation = Forward.Rotation();
				Scale = FVector(2.4f, .65f, .65f) * (Impacted ? Burst : 1.f);
			}
			if (Slot == 3 && i < 3 && !Impacted)
			{
				const float Travel = FMath::Clamp(Age / ImpactTime, 0.f, 1.f), Fan = i - 1.f;
				const FVector Path = Point - Origin;
				const float Spread = FMath::Tan(FMath::DegreesToRadians(S1ArcherVisuals::SpreadDegrees)) * Path.Size();
				Position = FMath::Lerp(Origin, Point, Travel) +
						   FVector::UpVector * Fan *
							   (S1ArcherVisuals::NockSpacing * (1 - Travel) + Spread * Travel * (1 - Travel));
				Rotation =
					(Path + FVector::UpVector * Fan * (-S1ArcherVisuals::NockSpacing + Spread * (1 - 2 * Travel)))
						.Rotation();
				Scale = FVector(S1ArcherVisuals::ArrowScale);
			}
			if (Slot == 4 && i < 12)
			{
				Position = (Impacted ? Point : Flight) + Right * FMath::Cos(Phase + Age * 5) * 35 +
						   FVector::UpVector * FMath::Sin(Phase + Age * 5) * 35 - Forward * (Impacted ? 0.f : i * 10.f);
				Scale = FVector(.13f + .06f * FMath::Sin(Age * 8 + Phase));
			}
			if (Slot == 5 && Impacted && i < 9)
			{
				Position = Point + Right * FMath::Cos(Phase) * 55 + Forward * FMath::Sin(Phase) * 55 +
						   FVector(0, 0, -30 + Strike * 25);
				Rotation = FRotator(25 * FMath::Sin(Phase), Phase * 57.3f, 20);
				Scale = FVector(.16f, .16f, .8f) * Burst;
			}
			if (Slot == 6 && i < 2)
			{
				Position = Flight + Right * (i == 0 ? -45.f : 45.f);
				Rotation = FRotator(0, Yaw + (i == 0 ? -30.f : 210.f), FMath::Sin(Age * 14) * 25);
				Scale = FVector(.8f, 1.5f, .55f) * (Impacted ? Burst : 1.f);
			}
		}
		else if (Profession == ES1Profession::Warrior && !Area)
		{
			if (Slot == 1 && i < 3)
			{
				Position = Point + FVector(0, 0, 10 + i * 15);
				Rotation = FRotator(25, Yaw - 100 + Strike * 180 - i * 18, 0);
				Scale = FVector(2.5f - i * .3f, 1.f, 1.3f) * Burst;
			}
			if (Slot == 2 && i == 0)
			{
				Position = Point - Forward * (80 - Strike * 100);
				Rotation = FRotationMatrix::MakeFromZ(Forward).Rotator();
				Scale = FVector(.6f, .6f, 1.6f) * Burst;
			}
			if (Slot == 3 && i < 2)
			{
				const float Cut = FMath::Clamp((InLife - i * .16f) / .26f, 0.f, 1.f);
				Position = Point + FVector(0, 0, i * 18);
				Rotation = FRotator(i == 0 ? 40.f : -40.f, Yaw + (i == 0 ? -110 + Cut * 210 : 110 - Cut * 210), 0);
				Scale = FVector(1.6f, .4f, 1) * (InLife >= i * .16f ? 1 - Cut : 0.f);
			}
			if (Slot == 4 && i < 7)
			{
				Position = Point + Forward * (i - 3) * 24.f + FVector(0, 0, -70 + Strike * 25);
				Rotation = FRotator(0, Yaw, 0);
				Scale = FVector(.22f, .22f, .9f) * (i % 2 == 0 ? 1.f : .7f) * Burst;
			}
			if (Slot == 5 && i < 3)
			{
				Position = Point + FVector(0, 0, -65 + Strike * 210 - i * 20);
				Rotation = FRotator(90, Yaw, Strike * 180 - i * 16);
				Scale = FVector(2.7f - i * .3f, .85f, 1.3f) * Burst;
			}
			if (Slot == 6 && i == 0)
			{
				Position = Point + FVector(0, 0, 190 - Strike * 230);
				Rotation = FRotator(180, Yaw, 0);
				Scale = FVector(1.3f, 1.3f, 2.f) * Burst;
			}
		}
		else if (Profession == ES1Profession::Rogue && !Area)
		{
			if (Slot == 1 && i < 2)
			{
				Position = Point + Right * (i == 0 ? -22.f : 22.f) - Forward * (60 - Strike * 90);
				Rotation = FRotationMatrix::MakeFromZ(Forward).Rotator();
				Scale = FVector(1.1f) * Burst;
			}
			if (Slot == 2 && i < 2)
			{
				Position = Point + FVector(0, 0, 10);
				Rotation = FRotator(90, Yaw, (i == 0 ? 45.f : -45.f) + Strike * (i == 0 ? 100.f : -100.f));
				Scale = FVector(1.3f, .65f, 1) * Burst;
			}
			if (Slot == 3 && i < 6)
			{
				const float Beat = FMath::Clamp((InLife - i * .055f) / .22f, 0.f, 1.f);
				Position = Point + Right * FMath::Sin(Phase) * 65 + FVector(0, 0, FMath::Cos(Phase) * 50) -
						   Forward * (85 - Beat * 110);
				Rotation = FRotationMatrix::MakeFromZ(Forward).Rotator();
				Scale = FVector(.85f) * (InLife >= i * .055f ? 1 - Beat : 0.f);
			}
			if (Slot == 4 && i < 12)
			{
				Position = Point + Right * FMath::Cos(Phase + Age * 4) * 45 +
						   Forward * FMath::Sin(Phase + Age * 4) * 45 +
						   FVector(0, 0, -55 + FMath::Fmod(Age * 70 + i * 17, 130.f));
				Scale = FVector(.12f, .12f, .22f);
			}
			if (Slot == 5 && i == 0)
			{
				Position = Point - Forward * (100 - Strike * 130);
				Rotation = FRotationMatrix::MakeFromZ(Forward).Rotator();
				Scale = FVector(1.8f, 1.8f, 2.1f) * Burst;
			}
			if (Slot == 6 && i < 3)
			{
				Position = Point + FVector(0, 0, 35 - i * 25);
				Rotation = FRotator(65, Yaw - 130 + Strike * 260, i * 60);
				Scale = FVector(1.6f, .5f, 1) * Burst;
			}
		}
		else if (Profession == ES1Profession::Archer && Slot == 7)
		{
			const float Fall = FMath::Fmod(Age * 1.5f + i * .137f, 1.f),
						Radius = Skill.BlastRadius * FMath::Sqrt((i + .5f) / 24.f);
			Position = Point + FVector(FMath::Cos(Phase) * Radius, FMath::Sin(Phase) * Radius, (1 - Fall) * 850 + 15);
			Rotation = FRotator(-90, Phase * 57.3f, 0);
			Scale = FVector(1.5f);
		}
		else if (Profession == ES1Profession::Archer && Slot == 8)
		{
			const float Spin = Phase + Age * 5,
						Radius = Skill.BlastRadius * (.25f + .65f * FMath::Fmod(Age * .6f + i * .09f, 1.f));
			Position = Point + FVector(FMath::Cos(Spin) * Radius, FMath::Sin(Spin) * Radius, 40 + i % 6 * 48);
			Rotation = FRotator(-10, Spin * 57.3f + 90, 0);
			Scale = FVector(2.f, .8f, .8f);
		}
		else if (Profession == ES1Profession::Warrior && Slot == 7)
		{
			const float Spin = Age * 7 + Phase, Radius = Skill.BlastRadius * (.25f + i % 3 * .3f);
			Position = Point + FVector(FMath::Cos(Spin) * Radius, FMath::Sin(Spin) * Radius, 30 + i % 4 * 35);
			Rotation = FRotator(i % 2 * 20, Spin * 57.3f + 90, 0);
			Scale = FVector(2.1f, .75f, 1.2f);
		}
		else if (Profession == ES1Profession::Warrior && Slot == 8)
		{
			const float Rise = FMath::Clamp((Age - .15f - i * .025f) * 5, 0.f, 1.f),
						Radius = Skill.BlastRadius * (.2f + i % 4 * .22f);
			Position = Point + FVector(FMath::Cos(Phase) * Radius, FMath::Sin(Phase) * Radius, -65 + Rise * 90);
			Rotation = FRotator(20, Phase * 57.3f, 0);
			Scale = FVector(.85f, .65f, 2.8f) * Rise;
		}
		else if (Profession == ES1Profession::Rogue && Slot == 7)
		{
			const float Radius = Skill.BlastRadius * FMath::Fmod(Age * 1.4f + i % 3 * .2f, 1.f);
			const FVector Direction = FVector(FMath::Cos(Phase), FMath::Sin(Phase), 0);
			Position = Point + Direction * Radius + FVector(0, 0, 55);
			Rotation = FRotationMatrix::MakeFromZ(Direction).Rotator();
			Scale = FVector(1.5f);
		}
		else if (Profession == ES1Profession::Rogue && Slot == 8)
		{
			const float Spin = Phase + Age * 4, Radius = Skill.BlastRadius * (.2f + i % 3 * .25f);
			Position = Point + FVector(FMath::Cos(Spin) * Radius, FMath::Sin(Spin) * Radius,
									   100 + FMath::Sin(Age * 8 + Phase) * 75);
			Rotation = FRotator(Age * 500, Spin * 57.3f, 0);
			Scale = FVector(1.7f);
		}
		if (!Area && Profession != ES1Profession::Archer && !Impacted)
			Scale = FVector::ZeroVector;
		if (Profession == ES1Profession::Warrior && !Area)
			Scale *= 1.35f;
		if (Profession == ES1Profession::Archer && Slot != 3)
			Scale *= Area ? 1.65f : 1.8f;
		if (Profession == ES1Profession::Rogue)
			Scale *= Area ? 1.45f : 1.8f;
		Blades->UpdateInstanceTransform(i, FTransform(Rotation, Position, Scale * InFade), true, i == 23, true);
	}
	for (int32 i = 0; i < 20; ++i)
	{
		const float Phase = i * 2.399963f, Speed = 80 + (i % 5) * 55;
		FVector Offset = Right * FMath::Cos(Phase) * Speed * InLife + Forward * FMath::Sin(Phase) * Speed * InLife;
		Offset.Z = InLife * (200 + i % 3 * 70) - 170 * InLife * InLife;
		if (!Area && (Slot == 2 || Slot == 5))
			Offset = Forward * Speed * InLife + Right * FMath::Sin(Phase) * 12 + FVector(0, 0, FMath::Cos(Phase) * 12);
		if (!Area && Slot == 4)
			Offset = Right * FMath::Cos(Phase) * 45 + Forward * FMath::Sin(Phase) * 45 +
					 FVector(0, 0, InLife * 70 + i % 3 * 12);
		const float Size = Impacted && Offset.Z > -40 ? .12f * InFade : 0.f;
		Sparks->UpdateInstanceTransform(i,
										FTransform(FRotator(i * 37, Age * 90, 0), Point + Offset,
												   FVector(Size, Size, Size * (Slot == 2 ? 7.f : 3.f))),
										true, i == 19, true);
	}
}

void AS1ProfessionAbility::ConfirmImpact(const FVector& InPoint)
{
	if (NetworkImpactConfirmed)
		return;
	NetworkImpactConfirmed = true;
	Point = InPoint;
	SetActorLocation(InPoint);
	ImpactTime = Age;
	SetLifeSpan((Skill.HitCount - 1) * Skill.HitInterval + 1.2f);
}
