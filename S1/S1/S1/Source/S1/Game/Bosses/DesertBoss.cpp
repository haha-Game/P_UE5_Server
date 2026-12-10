#include "Game/Bosses/DesertBoss.h"
#include "Game/Combat/S1PveSubsystem.h"
#include "Game/Bosses/BossImpactEffect.h"
#include "Game/Bosses/DesertBossPortal.h"
#include "GameFramework/PlayerStart.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/S1Player.h"
#include "Game/Party/S1PartyCompanion.h"
#include "Animation/AnimSequence.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/Composites/BTComposite_Selector.h"
#include "BehaviorTree/Composites/BTComposite_Sequence.h"
#include "BehaviorTree/Tasks/BTTask_Wait.h"
#include "BrainComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#if WITH_EDITOR
#include "BehaviorTreeGraph.h"
#include "EdGraphSchema_BehaviorTree.h"
#endif

namespace DesertBossCombat
{
	bool Eligible(AActor* InActor)
	{
		if (!IsValid(InActor) || !InActor->IsA<AS1Player>())
			return false;
		const US1HealthComponent* Health = InActor->FindComponentByClass<US1HealthComponent>();
		if (!Health || !Health->IsAlive())
			return false;
		const AS1PartyCompanion* Bot = Cast<AS1PartyCompanion>(InActor);
		return !Bot || Bot->LeaderId != 0;
	}
}

ADesertBoss::ADesertBoss()
{
	AIControllerClass = ADesertBossController::StaticClass();
	PrimaryActorTick.TickInterval = 0.f;
	GetCharacterMovement()->bUseRVOAvoidance = false;
	GetCharacterMovement()->SetUpdateNavAgentWithOwnersCollisions(false);
	GetCharacterMovement()->GetNavAgentPropertiesRef().AgentRadius = 55.f;
	GetCharacterMovement()->GetNavAgentPropertiesRef().AgentHeight = 190.f;
	GetMesh()->SetCullDistance(25000.f);
	GetMesh()->SetReceivesDecals(false);
	GetMesh()->bEnableUpdateRateOptimizations = false;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

void ADesertBoss::BeginPlay()
{
	Super::BeginPlay();
	if (US1HealthComponent* Health = FindComponentByClass<US1HealthComponent>())
	{
		Health->MaxHealth = BossMaxHealth;
		Health->Health = BossMaxHealth;
		Health->OnHealthChanged.Broadcast(Health->Health, Health->MaxHealth);
	}
	GetCharacterMovement()->MaxWalkSpeed = WorldBoss ? 340.f : 390.f;
}

void ADesertBoss::BeginDeath()
{
	Super::BeginDeath();
	ClearHazards();
	CastRemaining = 0.f;
	Engaged = false;
	if (!HasAuthority())
		return;
	FVector Destination(250, 250, 100);
	if (WorldBoss)
	{
		for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
		{
			Destination = It->GetActorLocation();
			break;
		}
	}
	else
	{
		for (TActorIterator<ADesertBossEncounter> It(GetWorld()); It; ++It)
		{
			if (It->BossClass && It->BossClass->GetDefaultObject<ADesertBoss>()->WorldBoss)
			{
				Destination = It->GetActorLocation() + It->GetActorForwardVector() * (It->ZoneRadius + 300.f);
				break;
			}
		}
	}
	const FVector Origin = GroundPoint(GetActorLocation());
	ADesertBossPortal* Portal = GetWorld()->SpawnActor<ADesertBossPortal>(Origin, FRotator::ZeroRotator);
	if (Portal)
	{
		Portal->VictoryReward = true;
		Portal->SourceBossId = NetworkId;
		Portal->Initialize(WorldBoss, Destination);
		if (auto* Encounter = Cast<ADesertBossEncounter>(GetOwner()))
			Encounter->VictoryPortal = Portal;
	}
}

bool ADesertBoss::IsAlive() const
{
	const US1HealthComponent* Health = FindComponentByClass<US1HealthComponent>();
	return Health && Health->IsAlive();
}

FVector ADesertBoss::GroundPoint(const FVector& InPosition) const
{
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BossGround), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, InPosition + FVector(0, 0, 100), InPosition - FVector(0, 0, 4000),
												FCollisionObjectQueryParams(ECC_WorldStatic), Query))
		return Hit.ImpactPoint;
	return FVector(InPosition.X, InPosition.Y, HomeLocation.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

void ADesertBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (UWidgetComponent* SmallBar = FindComponentByClass<UWidgetComponent>())
		SmallBar->SetVisibility(false);
	if (!IsAlive())
	{
		ClearHazards();
		Engaged = false;
		CastRemaining = 0.f;
		return;
	}
	if (NetworkId)
		return;
	if (const US1HealthComponent* Health = FindComponentByClass<US1HealthComponent>())
		Enraged = Health->Health <= Health->MaxHealth * .5f;
	bool HasPlayers = false;
	for (TActorIterator<AS1Player> It(GetWorld()); It; ++It)
	{
		if (DesertBossCombat::Eligible(*It) &&
			FVector::DistSquared2D(It->GetActorLocation(), HomeLocation) < FMath::Square(ArenaRadius))
		{
			HasPlayers = true;
			break;
		}
	}
	EmptyArenaTime = HasPlayers ? 0.f : EmptyArenaTime + DeltaSeconds;
	if (Engaged && (EmptyArenaTime > 4.f ||
					FVector::DistSquared2D(GetActorLocation(), HomeLocation) > FMath::Square(ArenaRadius + 200.f)))
		ResetEncounter();
}

bool ADesertBoss::AcquireTarget()
{
	if (NetworkId || !IsAlive())
		return false;
	float Best = FLT_MAX;
	CombatTarget.Reset();
	for (TActorIterator<AS1Player> It(GetWorld()); It; ++It)
	{
		if (!DesertBossCombat::Eligible(*It) ||
			FVector::DistSquared2D(It->GetActorLocation(), HomeLocation) > FMath::Square(ArenaRadius))
			continue;
		const float Distance = FVector::DistSquared2D(It->GetActorLocation(), GetActorLocation());
		if (Distance < Best)
		{
			Best = Distance;
			CombatTarget = *It;
		}
	}
	if (CombatTarget.IsValid())
		Engaged = true;
	return CombatTarget.IsValid();
}

void ADesertBoss::FaceTarget(const FVector& InPosition)
{
	FRotator Facing = (InPosition - GetActorLocation()).Rotation();
	SetActorRotation(FRotator(0, Facing.Yaw, 0));
}

void ADesertBoss::Warn(const FVector& InCenter, float InRadius, float InDelay, float InDamage, bool InMeteor,
					   float InPoolTime, float InVisualDelay)
{
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADesertBossHazard* Hazard =
			GetWorld()->SpawnActor<ADesertBossHazard>(GroundPoint(InCenter), FRotator::ZeroRotator, Params))
	{
		Hazard->Initialize(InRadius, InDelay, InDamage, InMeteor, InPoolTime, InVisualDelay);
		Hazards.RemoveAll(
			[](const TObjectPtr<ADesertBossHazard>& Item)
			{
				return !IsValid(Item);
			});
		Hazards.Add(Hazard);
	}
}

void ADesertBoss::BeginPattern()
{
	if (!CombatTarget.IsValid())
		return;
	PatternAge = 0.f;
	ChaseAge = 0.f;
	WindingUp = false;
	ChargeStarted = false;
	DustTimer = 0.f;
	ChargeVictims.Empty();
	CastRemaining = 0.f;
	Recovery = Enraged ? .9f : 1.5f;
	const int32 Step = PatternIndex++ % 6;
	Pattern = Step % 2 == 0 ? EDesertBossPattern::Melee
			  : Step == 1	? EDesertBossPattern::Charge
			  : Step == 3	? (WorldBoss ? EDesertBossPattern::Meteors : EDesertBossPattern::Poison)
							: EDesertBossPattern::Slam;
	if (AAIController* AI = Cast<AAIController>(GetController()))
		AI->StopMovement();
}

bool ADesertBoss::AdvancePattern(float DeltaSeconds)
{
	if (!IsAlive() || !Engaged)
	{
		CancelPattern();
		return true;
	}
	if (!WindingUp)
	{
		AActor* Target = CombatTarget.Get();
		if (!DesertBossCombat::Eligible(Target) ||
			FVector::DistSquared2D(Target->GetActorLocation(), HomeLocation) > FMath::Square(ArenaRadius))
		{
			CancelPattern();
			return true;
		}
		const float Reach = WorldBoss ? 900.f : 580.f;
		if (Pattern == EDesertBossPattern::Melee &&
			FVector::DistSquared2D(Target->GetActorLocation(), GetActorLocation()) > FMath::Square(Reach))
		{
			ChaseAge += DeltaSeconds;
			if (AAIController* AI = Cast<AAIController>(GetController()))
			{
				if (FMath::Fmod(ChaseAge, .5f) < DeltaSeconds)
					AI->MoveToActor(Target, Reach * .65f, true, true, false, nullptr, true);
			}
			if (ChaseAge > 5.f)
			{
				CancelPattern();
				return true;
			}
			return false;
		}
		if (AAIController* AI = Cast<AAIController>(GetController()))
			AI->StopMovement();
		FaceTarget(Target->GetActorLocation());
		WindingUp = true;
		Attacking = true;
		const float Power = Enraged ? 1.2f : 1.f;
		const FVector Feet = GroundPoint(GetActorLocation());
		if (Pattern == EDesertBossPattern::Melee)
		{
			CastName = NSLOCTEXT("DesertBoss", "Smash", "분쇄의 강타");
			CastDuration = 1.f;
			Warn(Feet + GetActorForwardVector() * (WorldBoss ? 480.f : 300.f), WorldBoss ? 580.f : 360.f, CastDuration,
				 (WorldBoss ? 75.f : 30.f) * Power);
		}
		else if (Pattern == EDesertBossPattern::Charge)
		{
			CastName = NSLOCTEXT("DesertBoss", "Charge", "파멸의 돌진 — 옆으로 피하세요");
			CastDuration = 1.8f;
			ChargeStart = GetActorLocation();
			const FVector Direction = (Target->GetActorLocation() - ChargeStart).GetSafeNormal2D();
			ChargeEnd = ChargeStart + Direction * (WorldBoss ? 2600.f : 1800.f);
			FVector Offset = ChargeEnd - HomeLocation;
			ChargeEnd = HomeLocation + Offset.GetClampedToMaxSize2D(ArenaRadius - 350.f);
			ChargeEnd.Z = ChargeStart.Z;
			for (int32 i = 0; i < 7; ++i)
				Warn(FMath::Lerp(ChargeStart, ChargeEnd, i / 6.f), WorldBoss ? 350.f : 240.f, CastDuration + .85f, 0.f,
					 false, 0.f, CastDuration + i * .85f / 6.f);
		}
		else if (Pattern == EDesertBossPattern::Meteors || Pattern == EDesertBossPattern::Poison)
		{
			const bool MeteorAttack = Pattern == EDesertBossPattern::Meteors;
			CastName = MeteorAttack ? NSLOCTEXT("DesertBoss", "Meteor", "천벌의 운석 — 붉은 원에서 벗어나세요")
									: NSLOCTEXT("DesertBoss", "Poison", "맹독 분출 — 독 장판에서 벗어나세요");
			CastDuration = MeteorAttack ? 2.4f : 2.f;
			int32 Count = 0;
			for (TActorIterator<AS1Player> It(GetWorld()); It && Count < (Enraged ? 5 : 3); ++It)
			{
				if (!DesertBossCombat::Eligible(*It) ||
					FVector::DistSquared2D(It->GetActorLocation(), HomeLocation) > FMath::Square(ArenaRadius))
					continue;
				Warn(It->GetActorLocation(), MeteorAttack ? 560.f : 460.f, CastDuration + Count * .2f,
					 (MeteorAttack ? 180.f : 55.f) * Power, MeteorAttack, MeteorAttack ? 0.f : 5.f);
				++Count;
			}
			for (int32 i = 0; i < (Enraged ? 4 : 2); ++i)
			{
				const float Angle = i * 2.39996f + PatternIndex;
				const FVector Point =
					HomeLocation + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * (ArenaRadius * .42f);
				Warn(Point, MeteorAttack ? 560.f : 460.f, CastDuration + i * .3f, (MeteorAttack ? 180.f : 55.f) * Power,
					 MeteorAttack, MeteorAttack ? 0.f : 5.f);
			}
			Recovery += 1.f;
		}
		else
		{
			CastName = NSLOCTEXT("DesertBoss", "Slam", "대지 붕괴 — 보스에게서 멀어지세요");
			CastDuration = 2.2f;
			Warn(Feet, WorldBoss ? 1650.f : 1000.f, CastDuration, (WorldBoss ? 160.f : 70.f) * Power);
		}
		CastRemaining = CastDuration;
		if (AttackAnimation)
		{
			GetMesh()->PlayAnimation(AttackAnimation, false);
			GetMesh()->SetPlayRate(FMath::Max(.1f, AttackAnimation->GetPlayLength() * .46f / CastDuration));
		}
	}
	PatternAge += DeltaSeconds;
	CastRemaining = FMath::Max(0.f, CastDuration - PatternAge);
	if (Pattern == EDesertBossPattern::Charge && PatternAge >= CastDuration && PatternAge < CastDuration + .85f)
	{
		if (!ChargeStarted)
		{
			ChargeStarted = true;
			ABossImpactEffect::Emit(GetWorld(), GroundPoint(GetActorLocation()), WorldBoss ? 2.4f : 1.4f,
									WorldBoss ? 1.2f : .7f);
			GetMesh()->PlayAnimation(MoveAnimation, true);
			GetMesh()->SetPlayRate(1.8f);
		}
		DustTimer -= DeltaSeconds;
		if (DustTimer <= 0.f)
		{
			DustTimer = .1f;
			ABossImpactEffect::Emit(GetWorld(), GroundPoint(GetActorLocation()) - GetActorForwardVector() * 150.f,
									WorldBoss ? 1.8f : 1.1f, 0.f);
		}
		const FVector Before = GetActorLocation();
		const float Alpha = FMath::Clamp((PatternAge - CastDuration) / .85f, 0.f, 1.f);
		FVector Destination = FMath::Lerp(ChargeStart, ChargeEnd, Alpha);
		Destination.Z = GroundPoint(Destination).Z + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 3.f;
		FHitResult Block;
		SetActorLocation(Destination, true, &Block);
		for (TActorIterator<AS1Player> It(GetWorld()); It; ++It)
		{
			if (!DesertBossCombat::Eligible(*It) || ChargeVictims.Contains(*It))
				continue;
			const FVector P = It->GetActorLocation();
			const FVector A(Before.X, Before.Y, P.Z), B(GetActorLocation().X, GetActorLocation().Y, P.Z);
			if (FMath::PointDistToSegment(P, A, B) <= (WorldBoss ? 400.f : 280.f))
			{
				ChargeVictims.Add(*It);
				UGameplayStatics::ApplyDamage(*It, (WorldBoss ? 140.f : 60.f) * (Enraged ? 1.2f : 1.f), GetController(),
											  this, nullptr);
			}
		}
		if (Block.bBlockingHit)
			PatternAge = CastDuration + .85f;
	}
	if (PatternAge >= CastDuration + Recovery + (Pattern == EDesertBossPattern::Charge ? .85f : 0.f))
	{
		CancelPattern();
		return true;
	}
	return false;
}

void ADesertBoss::CancelPattern()
{
	CastRemaining = 0.f;
	CastName = FText::GetEmpty();
	Attacking = false;
	WindingUp = false;
	GetMesh()->SetPlayRate(1.f);
	StopAttack();
	if (AAIController* AI = Cast<AAIController>(GetController()))
		AI->StopMovement();
}

void ADesertBoss::ClearHazards()
{
	for (ADesertBossHazard* Hazard : Hazards)
		if (IsValid(Hazard))
			Hazard->Destroy();
	Hazards.Empty();
}

void ADesertBoss::ResetEncounter()
{
	Engaged = false;
	CancelPattern();
	ClearHazards();
	CombatTarget.Reset();
	PatternIndex = 0;
	SetActorLocation(HomeLocation, false, nullptr, ETeleportType::TeleportPhysics);
	if (US1HealthComponent* Health = FindComponentByClass<US1HealthComponent>())
	{
		Health->Health = Health->MaxHealth;
		Health->OnHealthChanged.Broadcast(Health->Health, Health->MaxHealth);
	}
}

void ADesertBoss::EndPlay(const EEndPlayReason::Type Reason)
{
	ClearHazards();
	Super::EndPlay(Reason);
}

void UDesertBossBehaviorLibrary::ConfigureTree(UBehaviorTree* InTree)
{
	if (!InTree)
		return;
	InTree->BlackboardAsset = NewObject<UBlackboardData>(InTree);
	InTree->RootNode = NewObject<UBTComposite_Selector>(InTree);
	UBTComposite_Sequence* Sequence = NewObject<UBTComposite_Sequence>(InTree);
	FBTCompositeChild Acquire;
	Acquire.ChildTask = NewObject<UDesertBossAcquireTask>(InTree);
	Sequence->Children.Add(Acquire);
	FBTCompositeChild Pattern;
	Pattern.ChildTask = NewObject<UDesertBossPatternTask>(InTree);
	Sequence->Children.Add(Pattern);
	FBTCompositeChild Combat;
	Combat.ChildComposite = Sequence;
	InTree->RootNode->Children.Add(Combat);
	FBTCompositeChild Rest;
	Rest.ChildTask = NewObject<UBTTask_Wait>(InTree);
	InTree->RootNode->Children.Add(Rest);
#if WITH_EDITOR
	if (InTree->HasAnyFlags(RF_Public))
	{
		UBehaviorTreeGraph* Graph = NewObject<UBehaviorTreeGraph>(InTree, NAME_None, RF_Transactional);
		Graph->Schema = UEdGraphSchema_BehaviorTree::StaticClass();
		InTree->BTGraph = Graph;
		Graph->GetSchema()->CreateDefaultNodesForGraph(*Graph);
		Graph->OnCreated();
		Graph->UpdateAsset();

		InTree->MarkPackageDirty();
	}
#endif
}

void ADesertBossController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	ADesertBoss* Boss = Cast<ADesertBoss>(InPawn);
	if (!Boss)
		return;
	UBehaviorTree* Tree = Boss->BehaviorTree;
	if (!Tree)
	{
		Tree = NewObject<UBehaviorTree>(this);
		UDesertBossBehaviorLibrary::ConfigureTree(Tree);
	}
	RunBehaviorTree(Tree);
}

UDesertBossAcquireTask::UDesertBossAcquireTask()
{
	NodeName = TEXT("Arena: acquire living player / party ally");
}

EBTNodeResult::Type UDesertBossAcquireTask::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	ADesertBoss* Boss = OwnerComp.GetAIOwner() ? Cast<ADesertBoss>(OwnerComp.GetAIOwner()->GetPawn()) : nullptr;
	return Boss && Boss->AcquireTarget() ? EBTNodeResult::Succeeded : EBTNodeResult::Failed;
}

UDesertBossPatternTask::UDesertBossPatternTask()
{
	NodeName = TEXT("Boss: windup > locked telegraph > attack > recovery");
	bNotifyTick = true;
	bCreateNodeInstance = true;
}

EBTNodeResult::Type UDesertBossPatternTask::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	ADesertBoss* Boss = OwnerComp.GetAIOwner() ? Cast<ADesertBoss>(OwnerComp.GetAIOwner()->GetPawn()) : nullptr;
	if (!Boss)
		return EBTNodeResult::Failed;
	Boss->BeginPattern();
	return EBTNodeResult::InProgress;
}

void UDesertBossPatternTask::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	ADesertBoss* Boss = OwnerComp.GetAIOwner() ? Cast<ADesertBoss>(OwnerComp.GetAIOwner()->GetPawn()) : nullptr;
	if (!Boss || Boss->AdvancePattern(DeltaSeconds))
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
}

EBTNodeResult::Type UDesertBossPatternTask::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	if (ADesertBoss* Boss = OwnerComp.GetAIOwner() ? Cast<ADesertBoss>(OwnerComp.GetAIOwner()->GetPawn()) : nullptr)
		Boss->CancelPattern();
	return EBTNodeResult::Aborted;
}

ADesertBossHazard::ADesertBossHazard()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("HazardRoot")));
	Warning = CreateDefaultSubobject<UDecalComponent>(TEXT("GroundWarning"));
	Warning->SetupAttachment(RootComponent);
	Warning->SetRelativeRotation(FRotator(-90, 0, 0));
	Warning->SetFadeScreenSize(0.f);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> WarningAsset(
		TEXT("/Game/Asset/DesertBosses/Materials/M_BossWarning"));
	Warning->SetDecalMaterial(WarningAsset.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fire(TEXT("/Game/Asset/Skills/Area/M_AreaFlame"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ring(TEXT("/Game/Asset/Skills/Area/M_AreaGlyph"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> WispAsset(
		TEXT("/Game/Asset/DesertBosses/VFX/M_BossWisp"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShockAsset(
		TEXT("/Game/Asset/DesertBosses/VFX/M_BossShock"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> RockMaterial(
		TEXT("/Game/Asset/Skills/Area/M_AreaRock"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RockMesh(
		TEXT("/Game/Asset/DesertPack/Meshes/Rocks/SM_Rock_3"));
	auto Configure = [this](UStaticMeshComponent* Part, UStaticMesh* Mesh, UMaterialInterface* Material)
	{
		Part->SetupAttachment(RootComponent);
		Part->SetStaticMesh(Mesh);
		Part->SetMaterial(0, Material);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetReceivesDecals(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCullDistance(16000.f);
	};
	Embers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BurstSparks"));
	Configure(Embers, Plane.Object, WispAsset.Object);
	Wisps = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FlameOrVenomWisps"));
	Configure(Wisps, Plane.Object, WispAsset.Object);
	Debris = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("VolcanicShards"));
	Configure(Debris, RockMesh.Object, RockMaterial.Object);
	for (int32 i = 0; i < 3; ++i)
	{
		auto* Wave = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("LayeredShockwave%d"), i));
		Configure(Wave, Plane.Object, ShockAsset.Object);
		Wave->SetVisibility(false);
		Shockwaves.Add(Wave);
	}
	for (int32 i = 0; i < 7; ++i)
	{
		auto* Tail = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("CometFlame%d"), i));
		Configure(Tail, Plane.Object, WispAsset.Object);
		Tail->SetVisibility(false);
		CometTail.Add(Tail);
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SpikeAsset(TEXT("/Engine/BasicShapes/Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SlashAsset(
		TEXT("/Game/Asset/DesertBosses/VFX/M_VenomSlash"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> PoolAsset(
		TEXT("/Game/Asset/DesertBosses/VFX/M_VenomPool"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ChitinAsset(
		TEXT("/Game/Asset/DesertBosses/VFX/M_VenomChitin"));
	VenomSpikeMesh = SpikeAsset.Object;
	VenomBubbleMesh = Sphere.Object;
	VenomSlashMaterial = SlashAsset.Object;
	VenomPoolMaterial = PoolAsset.Object;
	VenomChitinMaterial = ChitinAsset.Object;
	ImpactLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BossImpactLight"));
	ImpactLight->SetupAttachment(RootComponent);
	ImpactLight->SetCastShadows(false);
	ImpactLight->SetIntensity(0);
	Meteor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FallingMeteor"));
	Meteor->SetupAttachment(RootComponent);
	Meteor->SetStaticMesh(Sphere.Object);
	Meteor->SetMaterial(0, RockMaterial.Object);
	ImpactRing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ImpactShockwave"));
	ImpactRing->SetupAttachment(RootComponent);
	ImpactRing->SetStaticMesh(Plane.Object);
	ImpactRing->SetMaterial(0, Ring.Object);
	for (UStaticMeshComponent* Part : {Meteor.Get(), ImpactRing.Get()})
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetReceivesDecals(false);
		Part->SetVisibility(false);
	}
}

void ADesertBossHazard::Initialize(float InRadius, float InDelay, float InDamage, bool InMeteor, float InPoolTime,
								   float InVisualDelay)
{
	Radius = InRadius;
	Delay = InDelay;
	Damage = InDamage;
	MeteorEnabled = InMeteor;
	PoolTime = InPoolTime;
	const ADesertBoss* OwnerBoss = Cast<ADesertBoss>(GetOwner());
	Venom = OwnerBoss && !OwnerBoss->WorldBoss;
	ChargeEffect = InDamage <= 0;
	VisualDelay = InVisualDelay >= 0 ? InVisualDelay : Delay;
	const FLinearColor Primary = Venom ? FLinearColor(.4f, 4.f, .035f) : FLinearColor(6.f, .65f, .025f);
	auto Assign = [this](UStaticMeshComponent* Part, FLinearColor Color)
	{
		if (auto* MID = Part->CreateDynamicMaterialInstance(0))
		{
			MID->SetVectorParameterValue(TEXT("Tint"), Color);
			EffectMaterials.Add(MID);
		}
	};
	if (Venom)
	{
		Embers->SetStaticMesh(VenomBubbleMesh);
		Embers->SetMaterial(0, VenomChitinMaterial);
		Debris->SetStaticMesh(VenomSpikeMesh);
		Debris->SetMaterial(0, VenomChitinMaterial);
		for (int32 i = 0; i < Shockwaves.Num(); ++i)
			Shockwaves[i]->SetMaterial(0, i == 2 ? VenomPoolMaterial : VenomSlashMaterial);
	}
	Assign(Embers, Venom ? FLinearColor(.12f, .38f, .018f) : Primary * 2.f);
	Assign(Wisps,
		   Venom ? (ChargeEffect ? FLinearColor(.3f, .19f, .09f) : FLinearColor(.12f, .2f, .035f)) : Primary * .25f);
	Assign(Debris, Venom ? FLinearColor(.16f, .035f, .24f) : FLinearColor(.25f, .065f, .018f));
	for (UStaticMeshComponent* Wave : Shockwaves)
		Assign(Wave, Primary * .55f);
	for (UStaticMeshComponent* Tail : CometTail)
		Assign(Tail, Primary * 1.5f);
	for (int32 i = 0; i < (ChargeEffect ? 16 : 64); ++i)
		Embers->AddInstance(FTransform(FVector::ZeroVector));
	for (int32 i = 0; i < (ChargeEffect ? 4 : 18); ++i)
		Debris->AddInstance(FTransform(FVector::ZeroVector));
	for (int32 i = 0; i < (ChargeEffect ? 5 : 16); ++i)
		Wisps->AddInstance(FTransform(FVector::ZeroVector));
	Embers->SetVisibility(false);
	Debris->SetVisibility(false);
	Wisps->SetVisibility(false);
	ImpactLight->SetLightColor(Primary.GetClamped());
	ImpactLight->SetAttenuationRadius(FMath::Min(1800.f, Radius * 2.f));
	ImpactLight->SetRelativeLocation(FVector(0, 0, 250));
	Warning->DecalSize = FVector(90.f, Radius, Radius);
	WarningMaterial = Warning->CreateDynamicMaterialInstance();
	if (WarningMaterial)
		WarningMaterial->SetVectorParameterValue(TEXT("Tint"), Venom ? FLinearColor(.3f, .85f, .015f)
																	 : FLinearColor(1.f, .09f, .015f));
	if (UMaterialInstanceDynamic* MID = Meteor->CreateAndSetMaterialInstanceDynamic(0))
		MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, .16f, .01f));
	if (UMaterialInstanceDynamic* MID = ImpactRing->CreateAndSetMaterialInstanceDynamic(0))
	{
		MID->SetVectorParameterValue(TEXT("Tint"),
									 PoolTime > 0 ? FLinearColor(.3f, .9f, .01f) : FLinearColor(1.f, .22f, .025f));
		MID->SetScalarParameterValue(TEXT("Mode"), 1.f);
	}
	SetLifeSpan(Delay + PoolTime + 2.4f);
}

void ADesertBossHazard::ApplyHit(float InDamage)
{
	if (InDamage <= 0.f)
		return;
	ADesertBoss* Boss = Cast<ADesertBoss>(GetOwner());
	if (!Boss || !Boss->IsAlive() || !Boss->Engaged)
		return;
	for (TActorIterator<AS1Player> It(GetWorld()); It; ++It)
	{
		if (!DesertBossCombat::Eligible(*It))
			continue;
		const FVector Position = It->GetActorLocation();
		if (FMath::Abs(Position.Z - GetActorLocation().Z) > 500.f ||
			FVector::DistSquared2D(Position, GetActorLocation()) > FMath::Square(Radius))
			continue;
		FHitResult Block;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(BossHazardLOS), false, Boss);
		if (GetWorld()->LineTraceSingleByObjectType(Block, GetActorLocation() + FVector(0, 0, 80), Position,
													FCollisionObjectQueryParams(ECC_WorldStatic), Query))
			continue;
		UGameplayStatics::ApplyDamage(*It, InDamage, Boss->GetController(), Boss, nullptr);
	}
}

void ADesertBossHazard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ADesertBoss* Boss = Cast<ADesertBoss>(GetOwner());
	if (!Boss || !Boss->IsAlive() || !Boss->Engaged)
	{
		Destroy();
		return;
	}
	Age += DeltaSeconds;
	UpdateEffects(DeltaSeconds);
	if (WarningMaterial)
		WarningMaterial->SetScalarParameterValue(TEXT("Progress"), FMath::Clamp(Age / Delay, 0.f, 1.f));
	if (MeteorEnabled && Age >= Delay - .8f && Age < Delay)
	{
		Meteor->SetVisibility(true);
		const float Alpha = FMath::Clamp((Delay - Age) / .8f, 0.f, 1.f);
		Meteor->SetRelativeLocation(FVector(-650.f * Alpha, 0, 2600.f * Alpha + 100));
		Meteor->SetRelativeScale3D(FVector(4.5f, 4.f, 5.5f));
		Meteor->AddLocalRotation(FRotator(DeltaSeconds * 120, DeltaSeconds * 80, 0));
	}
	if (!HasImpacted && Age >= Delay)
	{
		HasImpacted = true;
		if (Damage > 0 && PoolTime <= 0)
			ABossImpactEffect::Emit(GetWorld(), GetActorLocation(),
									Radius > 900.f	? 3.5f
									: MeteorEnabled ? 2.5f
													: 1.f,
									Radius > 900.f	? 1.8f
									: MeteorEnabled ? 1.5f
													: .35f);
		Meteor->SetVisibility(false);
		ApplyHit(Damage);
		NextPulse = Age + 1.f;
		if (PoolTime <= 0)
			Warning->SetVisibility(false);
	}
	if (HasImpacted)
	{
		const float Life = Age - Delay;
		ImpactRing->SetVisibility(false);
		ImpactRing->SetRelativeLocation(FVector(0, 0, 12));
		ImpactRing->SetRelativeScale3D(FVector(Radius * 2.f / 100.f * FMath::Clamp(Life * 2.f, .05f, 1.15f)));
		if (PoolTime > 0 && Age >= NextPulse && Life < PoolTime)
		{
			ApplyHit(Damage * .25f);
			NextPulse = Age + 1.f;
		}
		if (PoolTime > 0 && Life >= PoolTime)
			Warning->SetVisibility(false);
	}
}

ADesertBossEncounter::ADesertBossEncounter()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = .25f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("EncounterOrigin")));
}

void ADesertBossEncounter::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority() && !US1PveSubsystem::Enabled(GetWorld()))
		SpawnBoss();
}

void ADesertBossEncounter::SpawnBoss()
{
	if (US1PveSubsystem::Enabled(GetWorld()) || !BossClass || IsValid(Boss))
		return;
	if (IsValid(VictoryPortal))
	{
		VictoryPortal->Destroy();
		VictoryPortal = nullptr;
	}
	FVector Ground = GetActorLocation();
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Ground + FVector(0, 0, 500), Ground - FVector(0, 0, 4000),
												FCollisionObjectQueryParams(ECC_WorldStatic)))
		Ground = Hit.ImpactPoint;
	const ADesertBoss* Defaults = BossClass->GetDefaultObject<ADesertBoss>();
	const FVector Location =
		Ground + FVector(0, 0, Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.f);
	const FTransform Transform(GetActorRotation(), Location);
	Boss = GetWorld()->SpawnActorDeferred<ADesertBoss>(BossClass, Transform, this, nullptr,
													   ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Boss)
	{
		Boss->ArenaRadius = ZoneRadius;
		UGameplayStatics::FinishSpawningActor(Boss, Transform);
		Boss->OnDestroyed.AddUniqueDynamic(this, &ADesertBossEncounter::OnBossDestroyed);
	}
}

void ADesertBossEncounter::OnBossDestroyed(AActor* InActor)
{
	Boss = nullptr;
	RespawnRemaining = RespawnDelay;
}

void ADesertBossEncounter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (US1PveSubsystem::Enabled(GetWorld()) && !IsValid(Boss) && BossClass)
	{
		for (TActorIterator<ADesertBoss> It(GetWorld()); It; ++It)
			if (It->NetworkId && !It->IsDying() && It->IsA(BossClass))
			{
				BindNetworkBoss(*It);
				break;
			}
	}
	if (!HasAuthority() || IsValid(Boss))
		return;
	RespawnRemaining = FMath::Max(0.f, RespawnRemaining - DeltaSeconds);
	if (RespawnRemaining <= 0)
		SpawnBoss();
}

void ADesertBossHazard::UpdateEffects(float DeltaSeconds)
{
	const float Life = Age - VisualDelay;
	const bool PoolActive = PoolTime > 0 && Life >= 0 && Life < PoolTime;
	const bool BurstActive = Life >= 0 && Life < 1.8f;
	const float Fade = FMath::Clamp(1.f - FMath::Max(0.f, Life) / 1.8f, 0.f, 1.f);
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FQuat Facing =
		Camera ? FQuat::FindBetweenNormals(FVector::UpVector,
										   (Camera->GetCameraLocation() - GetActorLocation()).GetSafeNormal())
			   : FQuat::Identity;
	for (UMaterialInstanceDynamic* MID : EffectMaterials)
		MID->SetScalarParameterValue(TEXT("Age"), Age);

	if (Venom)
	{
		UpdateVenomEffects(Life, Facing);
		return;
	}

	// Only small orbiting motes run during windup; the ground warning remains unobscured.
	const bool Preparing = Life < 0 && !ChargeEffect;
	Embers->SetVisibility(Preparing || BurstActive || PoolActive);
	if (Preparing || BurstActive || PoolActive)
	{
		const int32 Count = Embers->GetInstanceCount();
		for (int32 i = 0; i < Count; ++i)
		{
			const float Angle = i * 2.399963f;
			const FVector Radial(FMath::Cos(Angle), FMath::Sin(Angle), 0);
			FVector Position;
			float Size;
			if (Preparing)
			{
				const float Orbit = Angle + Age * .8f;
				Position = FVector(FMath::Cos(Orbit), FMath::Sin(Orbit), 0) * Radius * .72f;
				Position.Z = 35.f + FMath::Frac(i * .137f + Age * .5f) * 100.f;
				Size = i < 16 ? .15f : 0.f;
			}
			else if (PoolActive && Life > .8f)
			{
				const float Cycle = FMath::Frac(Life * .7f + i * .17f);
				Position = Radial * Radius * (.15f + (i % 9) * .075f);
				Position.Z = 25.f + Cycle * 220.f;
				Size = .3f * FMath::Sin(Cycle * PI) * FMath::Clamp(PoolTime - Life, 0.f, 1.f);
			}
			else
			{
				const float Speed = Radius * (.3f + (i % 7) * .12f);
				Position = Radial * Speed * Life;
				Position.Z = 35.f + (380.f + (i % 6) * 95.f) * Life - 460.f * Life * Life;
				Size = Position.Z > 15.f ? (.18f + i % 4 * .07f) * Fade : 0.f;
			}
			Embers->UpdateInstanceTransform(i,
											FTransform(Facing, Position, FVector(Size, Size * (Venom ? 1.f : 3.f), 1)),
											false, i == Count - 1, true);
		}
	}

	// Solid ballistic fragments add weight to melee, the charge wake and meteor impacts.
	Debris->SetVisibility(BurstActive);
	if (BurstActive)
	{
		const int32 Count = Debris->GetInstanceCount();
		for (int32 i = 0; i < Count; ++i)
		{
			const float Angle = i * 2.399963f;
			const float Speed = Radius * (.22f + (i % 5) * .12f);
			FVector Position(FMath::Cos(Angle) * Speed * Life, FMath::Sin(Angle) * Speed * Life,
							 40.f + Life * (400.f + i % 4 * 150.f) - 650.f * Life * Life);
			const float Size = Position.Z > 5.f ? (.12f + (i % 4) * .07f) * Fade * (Radius > 900.f ? 2.f : 1.f) : 0.f;
			Debris->UpdateInstanceTransform(
				i, FTransform(FRotator(i * 24.f + Life * 210.f, i * 51.f, Life * 170.f), Position, FVector(Size)),
				false, i == Count - 1, true);
		}
	}

	Wisps->SetVisibility(BurstActive || PoolActive);
	if (BurstActive || PoolActive)
	{
		const int32 Count = Wisps->GetInstanceCount();
		for (int32 i = 0; i < Count; ++i)
		{
			const float Angle = i * 2.399963f + Life * (Venom ? .3f : .08f);
			const float Cycle = PoolActive ? FMath::Frac(Life * .42f + i * .19f) : FMath::Clamp(Life / 1.6f, 0.f, 1.f);
			const float Spread = Radius * (PoolActive ? .65f : .18f + Cycle * .6f);
			FVector Position(FMath::Cos(Angle) * Spread, FMath::Sin(Angle) * Spread,
							 60.f + Cycle * (Venom ? 220.f : 550.f));
			const float Envelope =
				PoolActive ? FMath::Sin(Cycle * PI) * FMath::Clamp(PoolTime - Life, 0.f, 1.f) : FMath::Sin(Cycle * PI);
			const float Size = Radius / 100.f * .65f * Envelope;
			Wisps->UpdateInstanceTransform(i,
										   FTransform(Facing, Position, FVector(Size, Size * (Venom ? .7f : 1.9f), 1)),
										   false, i == Count - 1, true);
		}
	}

	for (int32 i = 0; i < Shockwaves.Num(); ++i)
	{
		const float WaveLife = Life - i * .14f;
		const bool Visible = WaveLife >= 0 && WaveLife < 1.15f;
		UStaticMeshComponent* Wave = Shockwaves[i];
		Wave->SetVisibility(Visible);
		if (!Visible)
			continue;
		const float WaveSize = Radius * 2.f / 78.f * FMath::Clamp(WaveLife * 1.9f, .08f, 1.2f);
		Wave->SetRelativeLocation(FVector(0, 0, 20.f + i * 8.f));
		Wave->SetRelativeRotation(FRotator(0, i * 18.f + Life * 30.f, 0));
		Wave->SetRelativeScale3D(FVector(WaveSize, WaveSize, 1));
		if (auto* MID = Cast<UMaterialInstanceDynamic>(Wave->GetMaterial(0)))
			MID->SetScalarParameterValue(TEXT("Fade"), FMath::Clamp((1.15f - WaveLife) * 1.8f, 0.f, 1.f));
	}

	for (int32 i = 0; i < CometTail.Num(); ++i)
	{
		UStaticMeshComponent* Tail = CometTail[i];
		const bool Visible = MeteorEnabled && Age >= Delay - 1.f && Age < Delay;
		Tail->SetVisibility(Visible);
		if (!Visible)
			continue;
		const float Alpha = FMath::Clamp((Delay - Age) / .8f, 0.f, 1.f);
		const FVector Direction = FVector(-650, 0, 2600).GetSafeNormal();
		const FVector Position = FVector(-650 * Alpha, 0, 2600 * Alpha + 100) + Direction * (i * 130.f);
		Tail->SetRelativeLocation(Position);
		Tail->SetRelativeRotation(Facing);
		Tail->SetRelativeScale3D(FVector(6.5f - i * .65f, 9.f - i * .8f, 1));
		if (auto* MID = Cast<UMaterialInstanceDynamic>(Tail->GetMaterial(0)))
			MID->SetScalarParameterValue(TEXT("Fade"), 1.f - i * .11f);
	}
	// Charge segments deliberately have no individual lights to bound overlapping light cost.
	const float Flash = !ChargeEffect && Life >= 0 ? FMath::Max(0.f, 1.f - Life / .45f) : 0.f;
	ImpactLight->SetIntensity(Flash * (MeteorEnabled || Radius > 900 ? 1200.f : 400.f));
}

void ADesertBossHazard::UpdateVenomEffects(float InLife, const FQuat& InFacing)
{
	const bool Pool = PoolTime > 0;
	const bool Spikes = !Pool && !ChargeEffect && Radius > 900.f;
	const bool Claw = !Pool && !ChargeEffect && !Spikes;
	const bool Active = InLife >= 0;
	const float Lifetime = Pool ? PoolTime : ChargeEffect ? 1.15f : Spikes ? 1.65f : .65f;
	const bool Visible = Active && InLife < Lifetime;
	const float Fade = FMath::Clamp((Lifetime - InLife) / .45f, 0.f, 1.f);
	const FVector Forward = GetOwner() ? GetOwner()->GetActorForwardVector() : FVector::ForwardVector;
	const FVector Side(-Forward.Y, Forward.X, 0);
	ImpactLight->SetIntensity(0);
	for (UStaticMeshComponent* Tail : CometTail)
		Tail->SetVisibility(false);
	for (UStaticMeshComponent* Wave : Shockwaves)
		Wave->SetVisibility(false);

	// Two brief curved blades close across one another, rather than a circular explosion.
	if (Claw && Visible)
	{
		const float Travel = FMath::Clamp(InLife / .45f, 0.f, 1.f);
		for (int32 i = 0; i < 2; ++i)
		{
			const float Sign = i == 0 ? -1.f : 1.f;
			UStaticMeshComponent* Blade = Shockwaves[i];
			Blade->SetVisibility(true);
			Blade->SetRelativeLocation(Side * Sign * Radius * (.6f - Travel * .8f) + FVector(0, 0, 160.f));
			Blade->SetRelativeRotation(
				InFacing * FQuat(FVector::UpVector, FMath::DegreesToRadians(Sign * (70.f - Travel * 100.f))));
			Blade->SetRelativeScale3D(FVector(Radius * 1.9f / 100.f, Radius * 1.5f / 100.f, 1));
			if (auto* MID = Cast<UMaterialInstanceDynamic>(Blade->GetMaterial(0)))
				MID->SetScalarParameterValue(TEXT("Fade"), Fade);
		}
	}

	// A still, irregular liquid surface stays inside the warning boundary; it never expands as a shockwave.
	if (Pool && Visible)
	{
		UStaticMeshComponent* Surface = Shockwaves[2];
		Surface->SetVisibility(true);
		Surface->SetRelativeLocation(FVector(0, 0, 9));
		Surface->SetRelativeRotation(FRotator::ZeroRotator);
		const float Scale = Radius * 2.f / 90.f * FMath::Clamp(InLife * 3.f, .1f, 1.f);
		Surface->SetRelativeScale3D(FVector(Scale, Scale, 1));
		if (auto* MID = Cast<UMaterialInstanceDynamic>(Surface->GetMaterial(0)))
			MID->SetScalarParameterValue(TEXT("Fade"), Fade * .92f);
	}

	// The area attack erupts in three rows of fixed chitin stingers, then retracts into the sand.
	Debris->SetVisibility(Spikes && Visible);
	if (Spikes && Visible)
	{
		const int32 Count = Debris->GetInstanceCount();
		for (int32 i = 0; i < Count; ++i)
		{
			const int32 Row = i / 6;
			const float T = InLife - Row * .12f;
			const float Rise =
				T < 0 ? 0.f : FMath::Min(FMath::Clamp(T / .18f, 0.f, 1.f), FMath::Clamp((1.5f - T) / .4f, 0.f, 1.f));
			const float Angle = i * 2.399963f;
			const float Height = (380.f + (i % 4) * 85.f) * Rise;
			const FVector Position = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Radius * (.25f + Row * .27f) +
									 FVector(0, 0, Height * .5f - 8.f);
			Debris->UpdateInstanceTransform(
				i, FTransform(FRotator(0, i * 47.f, 0), Position, FVector(.8f * Rise, .8f * Rise, Height / 100.f)),
				false, i == Count - 1, true);
		}
	}

	// Real spherical droplets and swelling bubbles replace the fire-like billboard spray.
	Embers->SetVisibility(Visible && !ChargeEffect);
	if (Visible && !ChargeEffect)
	{
		const int32 Count = Embers->GetInstanceCount();
		for (int32 i = 0; i < Count; ++i)
		{
			const float Angle = i * 2.399963f;
			const FVector Radial(FMath::Cos(Angle), FMath::Sin(Angle), 0);
			FVector Position;
			float Size = 0;
			if (Pool)
			{
				const float Cycle = FMath::Frac(InLife * .6f + i * .173f);
				Size = (.16f + (i % 5) * .055f) * FMath::Sin(Cycle * PI) * Fade;
				Position = Radial * Radius * (.08f + (i % 11) * .066f);
				Position.Z = 8.f + Size * 22.f + FMath::Max(0.f, Cycle - .7f) * 180.f;
			}
			else
			{
				const float T = InLife;
				Position = Radial * (Claw ? 140.f : Radius * .3f) * T;
				Position.Z = 85.f + 170.f * T - 360.f * T * T;
				Size = i < 22 && Position.Z > 5.f ? .09f * Fade : 0.f;
			}
			Embers->UpdateInstanceTransform(i, FTransform(FQuat::Identity, Position, FVector(Size)), false,
											i == Count - 1, true);
		}
	}

	// A low, widening sand wake for charge; only a faint surface vapor for poison.
	Wisps->SetVisibility(Visible && (ChargeEffect || Pool));
	if (Visible && (ChargeEffect || Pool))
	{
		const int32 Count = Wisps->GetInstanceCount();
		for (int32 i = 0; i < Count; ++i)
		{
			FVector Position;
			float Size;
			if (ChargeEffect)
			{
				const float Spread = (i % 2 ? 1.f : -1.f) * Radius * (.2f + InLife * 1.1f);
				Position = Side * Spread - Forward * InLife * 130.f + FVector(0, 0, 35.f + InLife * 35.f);
				Size = (2.f + InLife * 4.f) * Fade;
			}
			else
			{
				const float Angle = i * 2.399963f + InLife * .12f;
				Position = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Radius * .6f + FVector(0, 0, 35.f);
				Size = 1.1f * Fade;
			}
			Wisps->UpdateInstanceTransform(i, FTransform(InFacing, Position, FVector(Size, Size * .35f, 1)), false,
										   i == Count - 1, true);
		}
	}
}

void ADesertBossEncounter::BindNetworkBoss(ADesertBoss* InBoss)
{
	if (IsValid(VictoryPortal))
	{
		VictoryPortal->Destroy();
		VictoryPortal = nullptr;
	}
	Boss = InBoss;
	if (!Boss)
		return;
	Boss->SetOwner(this);
	Boss->ArenaRadius = ZoneRadius;
	Boss->OnDestroyed.AddUniqueDynamic(this, &ADesertBossEncounter::OnBossDestroyed);
}
