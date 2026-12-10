#include "Game/Combat/S1SkillProjectile.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/Monsters/DesertMonster.h"
#include "Components/MaterialBillboardComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Game/S1Player.h"

AS1SkillProjectile::AS1SkillProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("EffectRoot")));
	Sprite = CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("Aura"));
	Sprite->SetupAttachment(RootComponent);
	Core = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Core"));
	Core->SetupAttachment(RootComponent);
	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VelocityTrail"));
	Beam->SetupAttachment(RootComponent);
	ImpactSprite = CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("Impact"));
	ImpactSprite->SetupAttachment(RootComponent);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Game/Asset/Skills/Pack/Models/Sphere_01"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	for (const TCHAR* Name : {TEXT("M_SkillCore"), TEXT("M_SkillBeam"), TEXT("M_SkillImpact"), TEXT("M_SkillSpark")})
	{
		ConstructorHelpers::FObjectFinder<UMaterialInterface> Asset(
			*(FString(TEXT("/Game/Asset/Skills/Materials/")) + Name));
		VisualMaterials.Add(Asset.Object);
	}
	Core->SetStaticMesh(Sphere.Object);
	Beam->SetStaticMesh(Plane.Object);
	for (UPrimitiveComponent* Part :
		 {static_cast<UPrimitiveComponent*>(Core), static_cast<UPrimitiveComponent*>(Beam),
		  static_cast<UPrimitiveComponent*>(Sprite), static_cast<UPrimitiveComponent*>(ImpactSprite)})
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetReceivesDecals(false);
	}
}

void AS1SkillProjectile::Initialize(const FS1SkillDefinition& InDefinition, const FVector& InDirection, int32 InSlot,
									bool InApplyDamage, AActor* InTarget)
{
	HomingTarget = InTarget;
	HasHomingTarget = IsValid(InTarget);
	TArray<AActor*> Players;
	UGameplayStatics::GetAllActorsOfClass(this, AS1Player::StaticClass(), Players);
	// The selected duel opponent is also an AS1Player, but must remain hittable.
	for (AActor* Player : Players)
		if (Player != InTarget)
			FriendlyActors.Add(Player);
	ApplyDamage = InApplyDamage;
	Definition = InDefinition;
	Direction = InDirection.GetSafeNormal();
	Direction.FindBestAxisVectors(Side, Up);
	Slot = InSlot;
	Material = UMaterialInstanceDynamic::Create(Definition.Material, this);
	Material->SetScalarParameterValue(TEXT("Fade"), .85f);
	Sprite->AddElement(Material, nullptr, false, Definition.Radius * 2.4f, Definition.Radius * 2.4f, nullptr);
	const FLinearColor Colors[] = {FLinearColor(1, .08f, .002f), FLinearColor(.005f, .5f, 1),
								   FLinearColor(1, .5f, .002f),	 FLinearColor(.08f, 1, .002f),
								   FLinearColor(.002f, 1, .45f), FLinearColor(.45f, .002f, 1),
								   FLinearColor(1, .32f, .002f), FLinearColor(1, .018f, .002f)};
	const FLinearColor Color = Colors[FMath::Clamp(Slot - 1, 0, 7)];
	auto MakeMaterial = [this, Color](const TCHAR* Name)
	{
		UMaterialInstanceDynamic* Result =
			UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, Name), this);
		if (Result)
			Result->SetVectorParameterValue(TEXT("Tint"), Color * 2.5f);
		return Result;
	};
	CoreMaterial = MakeMaterial(TEXT("/Game/Asset/Skills/Materials/M_SkillCore"));
	BeamMaterial = MakeMaterial(TEXT("/Game/Asset/Skills/Materials/M_SkillBeam"));
	ImpactMaterial = MakeMaterial(TEXT("/Game/Asset/Skills/Materials/M_SkillImpact"));
	Core->SetMaterial(0, CoreMaterial);
	Beam->SetMaterial(0, BeamMaterial);
	Core->SetRelativeScale3D(FVector(Definition.Radius / 7.f * (Slot == 2 ? 1.8f : .85f),
									 Definition.Radius / 7.f * .65f, Definition.Radius / 7.f * .65f));
	if (Slot == 2)
	{
		Core->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone")));
		Core->SetRelativeRotation(FRotator(90, 0, 0));
		Core->SetRelativeScale3D(FVector(.35f, .35f, 1.65f));
	}
	if (Slot == 3)
	{
		Core->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube")));
		Core->SetRelativeScale3D(FVector(1.8f, .14f, .14f));
	}
	if (Slot == 5)
		Core->SetRelativeScale3D(FVector(.7f, 2.4f, 2.4f));
	ImpactSprite->AddElement(ImpactMaterial, nullptr, false, Definition.Radius * 3.1f, Definition.Radius * 3.1f,
							 nullptr);
	ImpactSprite->SetVisibility(false);
	for (int32 i = 0; i < 18; ++i)
	{
		UMaterialBillboardComponent* Part = NewObject<UMaterialBillboardComponent>(this);
		Part->SetupAttachment(RootComponent);
		Part->SetAbsolute(true, true, true);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		UMaterialInstanceDynamic* Spark = MakeMaterial(TEXT("/Game/Asset/Skills/Materials/M_SkillSpark"));
		SparkMaterials.Add(Spark);
		Part->AddElement(Spark, nullptr, false, 7.f + Definition.Radius * .2f, 7.f + Definition.Radius * .2f, nullptr);
		Part->RegisterComponent();
		Trail.Add(Part);
		TrailPositions.Add(GetActorLocation());
	}
	SetLifeSpan(HasHomingTarget ? 8.f : 4.f);
	UpdateVisuals(0.f);
}

void AS1SkillProjectile::UpdateVisuals(float DeltaSeconds)
{
	const FVector Center = GetActorLocation();
	const float Length = FMath::Min(Age * Definition.Speed, Definition.Radius * 7.f + 180.f);
	APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector ToCamera = Camera ? (Camera->GetCameraLocation() - Center).GetSafeNormal() : FVector::UpVector;
	Beam->SetWorldRotation(FRotationMatrix::MakeFromXZ(Direction, ToCamera).Rotator());
	Beam->SetWorldLocation(Center - Direction * Length * .48f);
	Beam->SetWorldScale3D(FVector(Length / 100.f,
								  Definition.Radius *
									  (Slot == 3   ? 1.1f
									   : Slot == 2 ? 1.5f
												   : 3.1f) /
									  100.f,
								  1));
	Beam->SetVisibility(!Impacted && Slot != 4 && Slot != 6);
	if (Slot == 5 || Slot == 6)
		Core->SetRelativeRotation(FRotator(0, 0, Age * (Slot == 5 ? 480.f : -180.f)));
	if (BeamMaterial)
		BeamMaterial->SetScalarParameterValue(TEXT("Age"), Age);
	if (CoreMaterial)
		CoreMaterial->SetScalarParameterValue(TEXT("Age"), Age);
	for (int32 i = 0; i < Trail.Num(); ++i)
	{
		const float Life = FMath::Fmod(Age + i * .037f, .65f);
		const float Phase = i * 2.39996f;
		const float Spread = Definition.Radius * .4f + Life * 65.f;
		const FVector Offset = Side * FMath::Cos(Phase) + Up * FMath::Sin(Phase);
		FVector Position = Impacted
							   ? Center + Offset * ImpactAge * (180.f + i * 8.f) +
									 Direction * FMath::Sin(Phase * 2.f) * ImpactAge * 100.f
							   : Center - Direction * FMath::Min(Life, Age) * Definition.Speed * .55f + Offset * Spread;
		if (!Impacted)
		{
			const float Along = FMath::Min(Life, Age) * Definition.Speed * .55f;
			if (Slot == 1)
				Position = Center - Direction * Along + Offset * (12 + Life * 95) + FVector(0, 0, Life * 50);
			else if (Slot == 2)
				Position = Center - Direction * Along + Side * ((i % 3) - 1) * 10.f;
			else if (Slot == 3)
				Position = Center - Direction * (i / 17.f) * Length +
						   Side * ((i % 2 == 0 ? 1.f : -1.f) * (15 + i % 3 * 12)) + Up * FMath::Sin(Age * 35 + i) * 14;
			else if (Slot == 4)
				Position = Center - Direction * Along * .6f +
						   (Side * FMath::Cos(Phase + Age * 7) + Up * FMath::Sin(Phase + Age * 7)) * (18 + Life * 50);
			else if (Slot == 5)
				Position = Center - Direction * Along +
						   (Side * FMath::Cos(Age * 16 + i * .7f) + Up * FMath::Sin(Age * 16 + i * .7f)) *
							   (Definition.Radius * (1.f - Life));
			else if (Slot == 6)
				Position = Center - Direction * (i % 3) * 32.f +
						   (Side * FMath::Cos(Phase + Age * 4) + Up * FMath::Sin(Phase + Age * 4)) *
							   (Definition.Radius * (.8f + i % 3 * .35f));
		}
		else if (Slot == 2)
			Position = Center + Offset * ImpactAge * 320 + Direction * (i % 3 - 1) * ImpactAge * 80;
		else if (Slot == 3)
			Position = Center + Side * (i % 2 == 0 ? -1.f : 1.f) * ImpactAge * 360 + Up * FMath::Sin(i * 2.f) * 70;
		else if (Slot == 4)
			Position = Center + Offset * (25 + ImpactAge * 120) + FVector(0, 0, ImpactAge * 100);
		else if (Slot == 5 || Slot == 6)
			Position = Center + (Side * FMath::Cos(Phase + ImpactAge * 9) + Up * FMath::Sin(Phase + ImpactAge * 9)) *
									ImpactAge * (Slot == 5 ? 300.f : 420.f);
		Trail[i]->SetWorldLocation(Position);
		SparkMaterials[i]->SetScalarParameterValue(TEXT("Fade"), Impacted ? FMath::Max(0.f, 1.f - ImpactAge / .6f)
																		  : 1.f - Life / .65f);
	}
}

void AS1SkillProjectile::DamageTarget(AActor* InTarget)
{
	if (!ApplyDamage || !IsValid(InTarget) || !InTarget->IsA<ADesertMonster>() || HitActors.Contains(InTarget))
		return;
	US1HealthComponent* Health = InTarget->FindComponentByClass<US1HealthComponent>();
	if (!Health || !Health->IsAlive())
		return;
	HitActors.Add(InTarget);
	UGameplayStatics::ApplyDamage(InTarget, Definition.Damage, GetInstigatorController(), this, nullptr);
}

void AS1SkillProjectile::Impact(AActor* InTarget)
{
	if (Impacted)
		return;
	DamageTarget(InTarget);
	if (Definition.BlastRadius > 0)
	{
		TArray<FOverlapResult> Targets;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(SkillBlast), false, GetOwner());
		GetWorld()->OverlapMultiByObjectType(Targets, GetActorLocation(), FQuat::Identity,
											 FCollisionObjectQueryParams(ECC_Pawn),
											 FCollisionShape::MakeSphere(Definition.BlastRadius), Params);
		for (const FOverlapResult& Target : Targets)
		{
			AActor* Actor = Target.GetActor();
			if (!IsValid(Actor) || !Actor->IsA<ADesertMonster>())
				continue;
			FHitResult Wall;
			FCollisionQueryParams Sight(SCENE_QUERY_STAT(SkillSight), false, GetOwner());
			Sight.AddIgnoredActor(this);
			Sight.AddIgnoredActor(Actor);
			if (!GetWorld()->LineTraceSingleByChannel(Wall, GetActorLocation(), Actor->GetActorLocation(),
													  ECC_Visibility, Sight))
				DamageTarget(Actor);
		}
	}
	Impacted = true;
	SetLifeSpan(.65f);
	Core->SetVisibility(false);
	Beam->SetVisibility(false);
	Sprite->SetVisibility(false);
	ImpactSprite->SetVisibility(true);
}

void AS1SkillProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (!Material)
		return;
	Material->SetScalarParameterValue(TEXT("Age"), Age);
	if (Impacted)
	{
		ImpactAge += DeltaSeconds;
		ImpactSprite->SetRelativeScale3D(FVector(1.f + ImpactAge * 7.f));
		ImpactMaterial->SetScalarParameterValue(TEXT("Age"), ImpactAge);
		ImpactMaterial->SetScalarParameterValue(TEXT("Fade"), FMath::Max(0.f, 1.f - ImpactAge / .65f));
		UpdateVisuals(DeltaSeconds);
		return;
	}
	if (HasHomingTarget)
	{
		AActor* Target = HomingTarget.Get();
		US1HealthComponent* Health = IsValid(Target) ? Target->FindComponentByClass<US1HealthComponent>() : nullptr;
		if (!Health || !Health->IsAlive())
		{
			if (NetworkProjectileId)
			{
				UpdateVisuals(DeltaSeconds);
				return;
			}
			ApplyDamage = false;
			Impact(nullptr);
			return;
		}
		const FVector Desired = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal();
		// Close the final segment directly instead of turning past a moving target.
		const float Distance = FVector::Dist(Target->GetActorLocation(), GetActorLocation());
		const float ArrivalDistance = FMath::Max(Definition.Radius * 2.f, Definition.Speed * DeltaSeconds * 2.f);
		Direction = Distance <= ArrivalDistance
						? Desired
						: FMath::VInterpNormalRotationTo(Direction, Desired, DeltaSeconds, 720.f);
		Direction.FindBestAxisVectors(Side, Up);
		SetActorRotation(Direction.Rotation());
	}
	if (NetworkProjectileId)
	{
		// Rendering predicts flight only. The server-confirmed AI hit triggers the burst.
		if (HomingTarget.IsValid())
			SetActorLocation(FMath::VInterpConstantTo(GetActorLocation(), HomingTarget->GetActorLocation(),
													  DeltaSeconds, Definition.Speed));
		UpdateVisuals(DeltaSeconds);
		return;
	}
	const FVector Start = GetActorLocation();
	const FVector End = Start + Direction * Definition.Speed * DeltaSeconds;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SkillProjectile), false, GetOwner());
	Params.AddIgnoredActor(this);
	for (const auto& Friend : FriendlyActors)
		if (Friend.IsValid())
			Params.AddIgnoredActor(Friend.Get());
	FHitResult Hit;
	const bool Blocked = GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility,
														  FCollisionShape::MakeSphere(Definition.Radius * .5f), Params);
	// Pawn capsules are queried separately because some monsters ignore Visibility.
	FHitResult PawnHit;
	const bool HitPawn =
		GetWorld()->SweepSingleByObjectType(PawnHit, Start, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
											FCollisionShape::MakeSphere(Definition.Radius), Params);
	if (HitPawn && (!Blocked || PawnHit.Time < Hit.Time))
		Hit = PawnHit;
	SetActorLocation((Blocked || HitPawn) ? Hit.Location : End);
	UpdateVisuals(DeltaSeconds);
	if (Blocked || HitPawn)
		Impact(Hit.GetActor());
}

void AS1SkillProjectile::ConfirmImpact(const FVector& InPoint)
{
	if (Impacted)
		return;
	SetActorLocation(InPoint);
	ApplyDamage = false;
	Impact(nullptr);
}
