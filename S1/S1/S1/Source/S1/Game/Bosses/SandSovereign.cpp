#include "Game/Bosses/SandSovereign.h"
#include "Game/Bosses/DesertBossPortal.h"
#include "Game/Bosses/BossImpactEffect.h"
#include "Game/UI/DesertHUD.h"
#include "GameFramework/PlayerController.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/S1Player.h"
#include "Game/Party/S1PartyCompanion.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"

namespace SandCombat
{
	bool Eligible(AActor* InActor)
	{
		if (!IsValid(InActor) || !InActor->IsA<AS1Player>() || InActor->ActorHasTag(TEXT("TempleLightTravel")))
			return false;
		const auto* Health = InActor->FindComponentByClass<US1HealthComponent>();
		const auto* Bot = Cast<AS1PartyCompanion>(InActor);
		return Health && Health->IsAlive() && (!Bot || Bot->LeaderId != 0);
	}
}

ASandSovereign::ASandSovereign()
{
	BossName = NSLOCTEXT("Sovereign", "Name", "모래의 태양왕 · 아제라크");
	BossMaxHealth = 32000.f;
	ArenaRadius = 4650.f;
	GetCharacterMovement()->MaxWalkSpeed = 0.f;
	BodySand = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LivingSandBody"));
	BodySand->SetupAttachment(GetRootComponent());
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Dust(TEXT("/Game/Asset/SandSovereign/VFX/M_SandDust"));
	BodySand->SetStaticMesh(Plane.Object);
	BodySand->SetMaterial(0, Dust.Object);
	BodySand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodySand->SetCastShadow(false);
}

bool ASandSovereign::AcquireTarget()
{
	if (NetworkId || !IsAlive())
		return false;
	Target.Reset();
	float Best = FLT_MAX;
	for (TActorIterator<AS1Player> It(GetWorld()); It; ++It)
	{
		const float Distance = FVector::DistSquared2D(It->GetActorLocation(), HomeLocation);
		if (!SandCombat::Eligible(*It) || Distance > FMath::Square(ArenaRadius) ||
			FMath::Abs(It->GetActorLocation().Z - 100.f) > 600.f)
			continue;
		if (Distance < Best)
		{
			Best = Distance;
			Target = *It;
		}
	}
	if (!Target.IsValid())
		return false;
	if (!Engaged)
	{
		Engaged = true;
		ReadyAt = GetWorld()->GetTimeSeconds() + 4.f;
	}
	return GetWorld()->GetTimeSeconds() >= ReadyAt;
}

void ASandSovereign::Tick(float DeltaSeconds)
{
	ADesertMonster::Tick(DeltaSeconds);
	const auto* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const bool Visible =
		Camera && FVector::DistSquared(Camera->GetCameraLocation(), GetActorLocation()) < FMath::Square(10000.f);
	BodySand->SetVisibility(Visible && IsAlive());
	if (Visible && IsAlive())
	{
		if (BodySand->GetInstanceCount() == 0)
			for (int32 i = 0; i < 48; ++i)
				BodySand->AddInstance(FTransform::Identity);
		const float Time = GetWorld()->GetTimeSeconds();
		const FQuat Facing = GetActorQuat().Inverse() *
							 FQuat::FindBetweenNormals(
								 FVector::UpVector, (Camera->GetCameraLocation() - GetActorLocation()).GetSafeNormal());
		for (int32 i = 0; i < 48; ++i)
		{
			const float T = FMath::Fmod(i * .139f + Time * .3f, 1.f), Angle = Time * 2.2f + i * 2.39996f;
			const float R = 70 + T * 125;
			BodySand->UpdateInstanceTransform(
				i,
				FTransform(Facing, FVector(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, -620 + T * 500),
						   FVector(1.2f, 1.8f, 1) * (1 - T * .5f)),
				false, false, true);
		}
		BodySand->MarkRenderStateDirty();
	}
	if (auto* Bar = FindComponentByClass<UWidgetComponent>())
		Bar->SetVisibility(false);
	if (NetworkId || !IsAlive())
		return;
	if (const auto* Health = FindComponentByClass<US1HealthComponent>())
		Enraged = Health->Health <= Health->MaxHealth * .5f;
	bool Present = false;
	for (TActorIterator<AS1Player> It(GetWorld()); It; ++It)
		if (SandCombat::Eligible(*It) &&
			FVector::DistSquared2D(It->GetActorLocation(), HomeLocation) < FMath::Square(ArenaRadius))
		{
			Present = true;
			break;
		}
	EmptyTime = Present ? 0.f : EmptyTime + DeltaSeconds;
	if (Engaged && EmptyTime > 4.f)
	{
		CancelPattern();
		ClearSand();
		Engaged = false;
		Enraged = false;
		PatternStep = 0;
		Target.Reset();
		if (auto* Health = FindComponentByClass<US1HealthComponent>())
		{
			Health->Health = Health->MaxHealth;
			Health->OnHealthChanged.Broadcast(Health->Health, Health->MaxHealth);
		}
	}
}

void ASandSovereign::AddSand(const FVector& InPoint, ESandHazardShape InShape, float InRadius, float InInner,
							 float InYaw, float InDelay, float InLife, float InDamage, float InSpeed)
{
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (auto* Hazard = GetWorld()->SpawnActor<ASandSovereignHazard>(FVector(InPoint.X, InPoint.Y, 8.f),
																	FRotator(0, InYaw, 0), Params))
	{
		Hazard->Initialize(InShape, InRadius, InInner, InDelay, InLife, InDamage * (Enraged ? 1.15f : 1.f), InSpeed);
		Sand.RemoveAll(
			[](const auto& Item)
			{
				return !IsValid(Item);
			});
		Sand.Add(Hazard);
	}
}

void ASandSovereign::BeginPattern()
{
	if (!Target.IsValid() || !IsAlive())
		return;
	PatternTime = 0.f;
	PatternRunning = true;
	Attacking = true;
	if (auto* AI = Cast<AAIController>(GetController()))
		AI->StopMovement();
	const FVector Center(HomeLocation.X, HomeLocation.Y, 8);
	const FVector Aim = Target->GetActorLocation();
	const float Yaw = (Aim - Center).Rotation().Yaw;
	SetActorRotation(FRotator(0, Yaw, 0));
	const int32 Step = PatternStep++ % 5;
	CastDuration = Step == 0 ? 1.7f : 2.8f;
	PatternEnd = CastDuration + 2.4f;
	if (Step == 0)
	{
		CastName = NSLOCTEXT("Sovereign", "Slam", "왕의 심판 — 전방 부채꼴에서 벗어나세요");
		AddSand(Center, ESandHazardShape::Slam, 1800, 0, Yaw, CastDuration, .65f, 150);
	}
	else if (Step == 1)
	{
		CastName = NSLOCTEXT("Sovereign", "Pit", "모래지옥 — 소용돌이 밖으로 이동하세요");
		int32 Count = 0;
		for (TActorIterator<AS1Player> It(GetWorld()); It && Count < (Enraged ? 4 : 3); ++It)
		{
			if (!SandCombat::Eligible(*It) ||
				FVector::DistSquared2D(It->GetActorLocation(), Center) > FMath::Square(ArenaRadius))
				continue;
			AddSand(It->GetActorLocation(), ESandHazardShape::Pit, 680, 0, 0, CastDuration, 5.5f, 48);
			++Count;
		}
		if (Count < 2)
			AddSand(Center + FVector(1700, 900, 0), ESandHazardShape::Pit, 680, 0, 0, CastDuration, 5.5f, 48);
		PatternEnd = CastDuration + 6.5f;
	}
	else if (Step == 2)
	{
		CastName = NSLOCTEXT("Sovereign", "Rings", "사륜의 역전 — 안쪽으로, 다음은 바깥쪽으로!");
		AddSand(Center, ESandHazardShape::Ring, 4100, 1850, 0, CastDuration, .7f, 190);
		AddSand(Center, ESandHazardShape::Ring, 1700, 0, 0, CastDuration + 3.2f, .7f, 190);
		PatternEnd = CastDuration + 5.2f;
	}
	else if (Step == 3)
	{
		CastName = NSLOCTEXT("Sovereign", "Sweep", "사막의 시계 — 회전 장벽 사이로 이동하세요");
		for (int32 i = 0; i < 4; ++i)
			AddSand(Center, ESandHazardShape::Sweep, 4100, 700, Yaw + i * 90, CastDuration, 7.f, 80,
					Enraged ? 22.f : 17.f);
		PatternEnd = CastDuration + 8.3f;
	}
	else
	{
		CastName = NSLOCTEXT("Sovereign", "Pillars", "왕릉의 모래창 — 순서대로 터지는 원을 피하세요");
		AddSand(Aim, ESandHazardShape::Pillar, 520, 0, 0, CastDuration, .8f, 160);
		for (int32 i = 0; i < (Enraged ? 7 : 5); ++i)
		{
			const float Angle = i * 2.39996f + PatternStep;
			const FVector Point = Center + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * (1500 + (i % 2) * 1100);
			AddSand(Point, ESandHazardShape::Pillar, 520, 0, 0, CastDuration + .4f * (i + 1), .8f, 160);
		}
		PatternEnd = CastDuration + 5.f;
	}
	CastRemaining = CastDuration;
	UAnimSequence* Animation = Step == 0 ? AttackAnimation.Get() : CastAnimation.Get();
	if (Animation)
	{
		GetMesh()->PlayAnimation(Animation, false);
		GetMesh()->SetPlayRate(Animation->GetPlayLength() * .55f / CastDuration);
	}
}

bool ASandSovereign::AdvancePattern(float DeltaSeconds)
{
	if (!IsAlive() || !Engaged || !PatternRunning)
	{
		CancelPattern();
		return true;
	}
	PatternTime += DeltaSeconds;
	CastRemaining = FMath::Max(0.f, CastDuration - PatternTime);
	if (PatternTime >= PatternEnd)
	{
		CancelPattern();
		return true;
	}
	return false;
}

void ASandSovereign::CancelPattern()
{
	PatternRunning = false;
	CastRemaining = 0;
	CastName = FText::GetEmpty();
	Attacking = false;
	GetMesh()->SetPlayRate(1.f);
	if (IdleAnimation && IsAlive())
		GetMesh()->PlayAnimation(IdleAnimation, true);
}

void ASandSovereign::ClearSand()
{
	for (auto& Hazard : Sand)
		if (IsValid(Hazard))
			Hazard->Destroy();
	Sand.Empty();
}

void ASandSovereign::BeginDeath()
{
	CancelPattern();
	ClearSand();
	Engaged = false;
	ADesertMonster::BeginDeath();
	const FVector Origin = GroundPoint(GetActorLocation());
	ABossImpactEffect::Emit(GetWorld(), Origin, 3.0f, .9f);
	if (auto* Portal = GetWorld()->SpawnActor<ADesertBossPortal>(Origin + FVector(250, 0, 0), FRotator::ZeroRotator))
	{
		Portal->VictoryReward = true;
		Portal->FinalVictory = true;
		Portal->SourceBossId = NetworkId;
		Portal->Initialize(false, FVector(10400, -5750, 790));
	}
}

void ASandSovereign::EndPlay(const EEndPlayReason::Type InReason)
{
	ClearSand();
	Super::EndPlay(InReason);
}

ASandSovereignHazard::ASandSovereignHazard()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("HazardOrigin")));
	Ground = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ExactDamageTelegraph"));
	Ground->SetupAttachment(GetRootComponent());
	SandMotes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SandVortex"));
	SandMotes->SetupAttachment(GetRootComponent());
	Shards = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("StoneShards"));
	Shards->SetupAttachment(GetRootComponent());
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Warning(
		TEXT("/Game/Asset/SandSovereign/VFX/M_SandTelegraph"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Dust(TEXT("/Game/Asset/SandSovereign/VFX/M_SandDust"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Rock(
		TEXT("/Game/Asset/SunTemple/Materials/M_Temple_AgedGold"));
	Ground->SetStaticMesh(Plane.Object);
	Ground->SetMaterial(0, Warning.Object);
	SandMotes->SetStaticMesh(Plane.Object);
	SandMotes->SetMaterial(0, Dust.Object);
	Shards->SetStaticMesh(Cone.Object);
	Shards->SetMaterial(0, Rock.Object);
	for (UStaticMeshComponent* Component : {Ground.Get(), static_cast<UStaticMeshComponent*>(SandMotes.Get()),
											static_cast<UStaticMeshComponent*>(Shards.Get())})
	{
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCastShadow(false);
		Component->SetReceivesDecals(false);
	}
}

void ASandSovereignHazard::Initialize(ESandHazardShape InShape, float InRadius, float InInner, float InDelay,
									  float InLife, float InDamage, float InSpeed)
{
	Shape = InShape;
	Radius = InRadius;
	Inner = InInner;
	Delay = InDelay;
	Life = InLife;
	Damage = InDamage;
	Speed = InSpeed;
	StartYaw = GetActorRotation().Yaw;
	NextHit = Delay;
	if (Shape == ESandHazardShape::Pit)
		Shards->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere")));
	Ground->SetRelativeScale3D(FVector(Radius * .02f, Radius * .02f, 1));
	GroundMaterial = Ground->CreateDynamicMaterialInstance(0);
	if (GroundMaterial)
	{
		GroundMaterial->SetScalarParameterValue(TEXT("Pit"), Shape == ESandHazardShape::Pit ? 1.f : 0.f);
		GroundMaterial->SetScalarParameterValue(TEXT("Inner"), Inner / Radius);
		GroundMaterial->SetScalarParameterValue(
			TEXT("Shape"), Shape == ESandHazardShape::Sweep || Shape == ESandHazardShape::Slam ? 1.f : 0.f);
		GroundMaterial->SetScalarParameterValue(
			TEXT("HalfAngle"), FMath::DegreesToRadians(Shape == ESandHazardShape::Sweep ? 12.f : 55.f));
	}
	for (int32 i = 0; i < 144; ++i)
		SandMotes->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector));
	for (int32 i = 0; i < 12; ++i)
		Shards->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector));
	SetLifeSpan(Delay + Life + .65f);
}

bool ASandSovereignHazard::Contains(const FVector& InPosition) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(InPosition);
	const float Distance = Local.Size2D();
	if (Distance > Radius || Distance < Inner || FMath::Abs(Local.Z) > 500.f)
		return false;
	if (Shape == ESandHazardShape::Sweep || Shape == ESandHazardShape::Slam)
		return FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X))) <=
			   (Shape == ESandHazardShape::Sweep ? 12.f : 55.f);
	return true;
}

void ASandSovereignHazard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const auto* Boss = Cast<ASandSovereign>(GetOwner());
	if (!Boss || !Boss->IsAlive() || !Boss->Engaged)
	{
		Destroy();
		return;
	}
	const float ActiveTime = Age - Delay;
	const bool Active = ActiveTime >= 0 && ActiveTime < Life;
	const float WarningStart = FMath::Max(0.f, Delay - 2.8f);
	Ground->SetVisibility(Age >= WarningStart);
	SandMotes->SetVisibility(Age >= WarningStart);
	if (Speed != 0)
		SetActorRotation(FRotator(0, StartYaw + FMath::Max(0.f, ActiveTime) * Speed, 0));
	if (GroundMaterial)
	{
		GroundMaterial->SetScalarParameterValue(TEXT("Progress"),
												FMath::Clamp((Age - WarningStart) / (Delay - WarningStart), 0.f, 1.f));
		GroundMaterial->SetScalarParameterValue(TEXT("Active"), Active ? 1.f : 0.f);
		GroundMaterial->SetScalarParameterValue(
			TEXT("Fade"), Age > Delay + Life ? FMath::Clamp(1 - (Age - Delay - Life) / .65f, 0.f, 1.f) : 1.f);
	}
	if (Active && !Impact)
	{
		Impact = true;
		if (Shape != ESandHazardShape::Sweep && Shape != ESandHazardShape::Pit)
			ABossImpactEffect::Emit(GetWorld(), GetActorLocation(), Shape == ESandHazardShape::Pillar ? 1.3f : 2.1f,
									.4f);
	}
	if (HasAuthority() && !Boss->NetworkId && Active && Age >= NextHit)
	{
		NextHit = Age + .8f;
		for (TActorIterator<AS1Player> It(GetWorld()); It; ++It)
			if (SandCombat::Eligible(*It) && Contains(It->GetActorLocation()))
			{
				const float Applied =
					UGameplayStatics::ApplyDamage(*It, Damage, Boss->GetController(), GetOwner(), nullptr);
				if (Applied > 0.f && (Shape == ESandHazardShape::Pit || Shape == ESandHazardShape::Sweep))
				{
					if (auto* PC = Cast<APlayerController>(It->GetController()); PC && PC->IsLocalController())
						if (auto* HUD = Cast<ADesertHUD>(PC->GetHUD()); HUD && HUD->HUDWidget)
							HUD->HUDWidget->PlaySandBlindness(Shape == ESandHazardShape::Sweep ? 1.f : .65f);
				}
			}
	}
	const auto* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FQuat Facing =
		Camera ? FQuat::FindBetweenNormals(FVector::UpVector,
										   (Camera->GetCameraLocation() - GetActorLocation()).GetSafeNormal())
			   : FQuat::Identity;
	const FQuat LocalFacing = GetActorQuat().Inverse() * Facing;
	const float Power = Active ? 1.f : Age < Delay ? .08f : FMath::Max(0.f, 1 - (Age - Delay - Life) / .65f);
	for (int32 i = 0; i < 144; ++i)
	{
		const float Seed = i * .618034f;
		const float T = FMath::Frac(Seed + Age * .55f);
		float Angle = i * 2.39996f + Age * 2.5f, R = Radius * (.25f + .7f * (i % 12) / 11.f), Z = 30 + T * 260;
		FVector Scale(1.7f, 2.8f, 1);
		FQuat Rotation = LocalFacing;
		float Fade = FMath::Sin(T * PI);
		if (Shape == ESandHazardShape::Pit)
		{
			// Every stream travels inward, accelerates around the core and sinks toward the floor.
			R = Radius * .93f * FMath::Pow(1 - T, .7f);
			Angle = Seed * 2 * PI + T * 11.f;
			Z = 20 + 170 * FMath::Square(1 - T);
			if (i % 3 != 0)
			{
				Rotation = FRotator(0, FMath::RadiansToDegrees(Angle) + 100, 0).Quaternion();
				Scale = FVector(2.5f, .45f, 1) * (1 - .65f * T);
			}
			else
				Scale = FVector(2.1f, 2.1f, 1) * (1 - .6f * T);
		}
		else if (Shape == ESandHazardShape::Sweep)
		{
			R = FMath::Lerp(Inner + 110, Radius - 140, (i % 18) / 17.f);
			Angle = FMath::DegreesToRadians(FMath::Sin(Seed * 12 + Age * 3) * 4.5f);
			Z = 160 + (i / 18) * 120 + FMath::Sin(Age * 4 + Seed * 10) * 55;
			Scale = FVector(FMath::Clamp(R * .0014f, 1.1f, 4.3f), 4.2f, 1);
			Fade = .7f + .3f * FMath::Sin(Seed * 9 + Age * 2);
		}
		else if (Shape == ESandHazardShape::Slam)
		{
			Angle = FMath::DegreesToRadians((i % 9 - 4) * 11.f);
			R = Radius * (.15f + .8f * T);
			Z = 40 + FMath::Sin(T * PI) * 220;
			Scale = FVector(2.4f, 3.2f, 1);
		}
		else if (Shape == ESandHazardShape::Ring)
		{
			R = FMath::Lerp(Inner + 40, Radius - 40, (i % 12) / 11.f);
			Z = 30 + T * 350;
		}
		else if (Shape == ESandHazardShape::Pillar)
		{
			R *= .65f;
			Z = 30 + T * 1100;
			Scale = FVector(2.2f, 3.5f, 1);
		}
		const FVector Position(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, Z);
		SandMotes->UpdateInstanceTransform(i, FTransform(Rotation, Position, Scale * Power * Fade), false, false, true);
	}
	for (int32 i = 0; i < 12; ++i)
	{
		const float Fall = FMath::Frac(i * .137f + Age * .45f);
		const float Angle = i * 2.39996f + (Shape == ESandHazardShape::Pit ? Fall * 10 : Age);
		const float R =
			Shape == ESandHazardShape::Pit ? Radius * .8f * (1 - Fall) : Radius * (.1f + .55f * (i % 3) / 2.f);
		const float H = Shape == ESandHazardShape::Pillar ? 900.f : Shape == ESandHazardShape::Pit ? 35.f : 0.f;
		const float E = Active ? FMath::Clamp(ActiveTime / .22f, 0.f, 1.f) : 0.f;
		const FVector RockScale =
			Shape == ESandHazardShape::Pit ? FVector(.22f, .16f, .12f) * (1 - Fall) : FVector(.6f, .6f, H * .01f);
		Shards->UpdateInstanceTransform(i,
										FTransform(FRotator(0, FMath::RadiansToDegrees(Angle), 0),
												   FVector(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, H * E * .5f),
												   RockScale * E),
										false, false, true);
	}
	SandMotes->MarkRenderStateDirty();
	Shards->MarkRenderStateDirty();
}
