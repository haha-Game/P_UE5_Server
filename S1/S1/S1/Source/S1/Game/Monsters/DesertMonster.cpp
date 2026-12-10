#include "Game/Monsters/DesertMonster.h"
#include "Game/Combat/S1PveSubsystem.h"
#include "Game/Town/DesertTown.h"
#include "Game/S1Player.h"
#include "Animation/AnimSequence.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Bool.h"
#include "BehaviorTree/Composites/BTComposite_Selector.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Game/Combat/S1HealthComponent.h"
#include "BrainComponent.h"
#include "Components/WidgetComponent.h"
#include "Game/UI/MonsterStatusWidget.h"
#include "GameFramework/PlayerController.h"

namespace DesertMonsterKeys
{
	const FName Target(TEXT("TargetActor"));
	const FName InRange(TEXT("InAttackRange"));
}

ADesertMonster::ADesertMonster()
{
	US1HealthComponent* Health = GetHealthComponent();
	Health->MaxHealth = 200.f;
	StatusDisplay = CreateDefaultSubobject<UWidgetComponent>(TEXT("MonsterStatusDisplay"));
	StatusDisplay->SetupAttachment(GetRootComponent());
	StatusDisplay->SetWidgetSpace(EWidgetSpace::Screen);
	StatusDisplay->SetWidgetClass(UMonsterStatusWidget::StaticClass());
	StatusDisplay->SetDrawSize(FVector2D(280, 180));
	StatusDisplay->SetPivot(FVector2D(100.f / 280.f, 64.f / 180.f));
	StatusDisplay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StatusDisplay->SetGenerateOverlapEvents(false);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = ADesertMonsterController::StaticClass();
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(55.f, 95.f);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCanEverAffectNavigation(false);
	GetMesh()->SetCullDistance(12000.f);
	GetMesh()->bEnableUpdateRateOptimizations = true;
	GetCapsuleComponent()->SetCanEverAffectNavigation(false);
	GetCharacterMovement()->MaxWalkSpeed = 180.f;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 360.f, 0.f);
	GetCharacterMovement()->bUseRVOAvoidance = true;
	GetCharacterMovement()->AvoidanceConsiderationRadius = 450.f;
}

void ADesertMonster::BeginPlay()
{
	Super::BeginPlay();
	if (US1PveSubsystem::Enabled(GetWorld()) && !NetworkId)
	{
		Destroy();
		return;
	}
	HomeLocation = GetActorLocation();
	if (US1HealthComponent* Health = FindComponentByClass<US1HealthComponent>())
		Health->OnHealthChanged.AddUniqueDynamic(this, &ADesertMonster::HandleHealthChanged);
	SetAnimation(IdleAnimation, true);
	StatusDisplay->SetRelativeLocation(FVector(0, 0, GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() + 55.f));
	SetStatusVisible(false);
	StatusDisplay->InitWidget();
	SetStatusVisible(false);
	if (US1HealthComponent* Health = FindComponentByClass<US1HealthComponent>())
	{
		PreviousHealth = Health->Health;
		if (UMonsterStatusWidget* Status = Cast<UMonsterStatusWidget>(StatusDisplay->GetUserWidgetObject()))
			Status->SetHealth(Health->Health, Health->MaxHealth);
	}
}

void ADesertMonster::SetStatusVisible(bool InVisible)
{
	StatusDisplay->SetVisibility(InVisible);
	StatusDisplay->SetComponentTickEnabled(InVisible);
	if (UMonsterStatusWidget* Status = Cast<UMonsterStatusWidget>(StatusDisplay->GetUserWidgetObject()))
	{
		Status->SetVisibility(InVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (!InVisible)
			Status->ClearDamage();
	}
}

void ADesertMonster::UpdatePresentation(float InDistanceSquared, bool InBoss)
{
	if (Dying)
		return;
	SetPopulationActive(InDistanceSquared < FMath::Square(9000.f));
	const float Interval = InBoss || InDistanceSquared < FMath::Square(3000.f)
							   ? 0.f
							   : (InDistanceSquared < FMath::Square(6000.f) ? 1.f / 30.f : .1f);
	GetMesh()->SetComponentTickInterval(Interval);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
}

void ADesertMonster::HandleHealthChanged(float InHealth, float InMaxHealth)
{
	if (UMonsterStatusWidget* Status = Cast<UMonsterStatusWidget>(StatusDisplay->GetUserWidgetObject()))
	{
		Status->SetHealth(InHealth, InMaxHealth);
		if (StatusDisplay->IsVisible())
			Status->ShowDamage(FMath::Max(0.f, PreviousHealth - InHealth));
	}
	PreviousHealth = InHealth;
	if (InHealth > 0 || Dying)
		return;
	Dying = true;
	BeginDeath();
}

void ADesertMonster::BeginDeath()
{
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		if (AI->GetBrainComponent())
			AI->GetBrainComponent()->StopLogic(TEXT("Monster defeated"));
		AI->StopMovement();
	}
	Attacking = false;
	GetCharacterMovement()->StopMovementImmediately();
	SetActorEnableCollision(false);
	SetStatusVisible(false);
	GetCharacterMovement()->DisableMovement();
	GetMesh()->SetComponentTickEnabled(true);
	GetMesh()->SetComponentTickInterval(0.f);
	SetActorTickEnabled(true);
	CurrentAnimation = nullptr;
	SetAnimation(DeathAnimation, false);
	SetLifeSpan(DeathAnimation ? DeathAnimation->GetPlayLength() + 1.5f : 4.f);
}

void ADesertMonster::SetPopulationActive(bool InActive)
{
	if (Dying || PopulationActive == InActive)
		return;
	PopulationActive = InActive;
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		if (!InActive)
		{
			AI->StopMovement();
			if (AI->GetBrainComponent())
				AI->GetBrainComponent()->StopLogic(TEXT("Distant population"));
		}
		else if (US1HealthComponent* Health = FindComponentByClass<US1HealthComponent>();
				 !NetworkId && Health && Health->IsAlive())
		{
			if (AI->GetBrainComponent())
				AI->GetBrainComponent()->RestartLogic();
		}
	}
	if (!InActive)
	{
		GetCharacterMovement()->StopMovementImmediately();
		GetMesh()->TickAnimation(0.f, false);
		GetMesh()->RefreshBoneTransforms();
	}
	GetCharacterMovement()->SetComponentTickEnabled(InActive && !NetworkId);
	GetMesh()->SetComponentTickEnabled(InActive);
	SetActorTickEnabled(InActive);
	if (!InActive)
	{
		SetStatusVisible(false);
		StatusInRange = false;
		StatusVisibleTime = 0.f;
	}
}

void ADesertMonster::SetAnimation(UAnimSequence* InAnimation, bool InLoop)
{
	if (InAnimation == nullptr || CurrentAnimation == InAnimation)
		return;
	CurrentAnimation = InAnimation;
	GetMesh()->PlayAnimation(InAnimation, InLoop);
}

void ADesertMonster::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Dying)
		return;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	const float Range = StatusInRange ? 2800.f : 2400.f;
	StatusInRange =
		Viewer && FVector::DistSquared(Viewer->GetActorLocation(), GetActorLocation()) < FMath::Square(Range);
	bool CanShow = false;
	if (StatusInRange && PC)
	{
		FVector CameraLocation;
		FRotator CameraRotation;
		PC->GetPlayerViewPoint(CameraLocation, CameraRotation);
		const FVector Anchor = StatusDisplay->GetComponentLocation();
		if (FVector::DotProduct(CameraRotation.Vector(), Anchor - CameraLocation) > 0.f)
		{
			FCollisionQueryParams Query(SCENE_QUERY_STAT(MonsterStatusVisibility), false, this);
			Query.AddIgnoredActor(Viewer);
			FHitResult Hit;
			CanShow = !GetWorld()->LineTraceSingleByObjectType(Hit, CameraLocation, Anchor,
															   FCollisionObjectQueryParams(ECC_WorldStatic), Query);
		}
	}
	// Require stable visibility before showing a screen-space label; never draw it through terrain.
	StatusVisibleTime = CanShow ? StatusVisibleTime + DeltaSeconds : 0.f;
	SetStatusVisible(CanShow && StatusVisibleTime >= .25f);
	if (!Attacking)
		SetAnimation(GetVelocity().SizeSquared2D() > 100.f ? MoveAnimation : IdleAnimation, true);
}

float ADesertMonster::GetAttackDuration() const
{
	return AttackAnimation ? AttackAnimation->GetPlayLength() : 1.4f;
}

bool ADesertMonster::IsInAttackRange(const AActor* InTarget) const
{
	return IsValid(InTarget) && !ADesertTown::IsProtected(GetWorld(), InTarget->GetActorLocation()) &&
		   FVector::DistSquared(GetActorLocation(), InTarget->GetActorLocation()) <= FMath::Square(AttackRange);
}

void ADesertMonster::StartAttack()
{
	if (Dying)
		return;
	Attacking = true;
	GetCharacterMovement()->StopMovementImmediately();
	CurrentAnimation = nullptr;
	SetAnimation(AttackAnimation, false);
}

void ADesertMonster::StopAttack()
{
	if (Dying)
		return;
	Attacking = false;
	CurrentAnimation = nullptr;
	SetAnimation(IdleAnimation, true);
}

void ADesertMonsterController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	ADesertMonster* Monster = Cast<ADesertMonster>(InPawn);
	if (Monster && !Monster->NetworkId && Monster->BehaviorTree)
		RunBehaviorTree(Monster->BehaviorTree);
}

UDesertMonsterSense::UDesertMonsterSense()
{
	NodeName = TEXT("Detect S1 players / range / line of sight / home leash");
	Interval = 0.35f;
	RandomDeviation = 0.08f;
	bNotifyTick = true;
	bCallTickOnSearchStart = true;
}

void UDesertMonsterSense::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);
	AAIController* Controller = OwnerComp.GetAIOwner();
	ADesertMonster* Monster = Controller ? Cast<ADesertMonster>(Controller->GetPawn()) : nullptr;
	UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	if (!Monster || !Blackboard)
		return;
	AS1Player* Target = Cast<AS1Player>(Blackboard->GetValueAsObject(DesertMonsterKeys::Target));
	const bool OutsideLeash = FVector::DistSquared2D(Monster->GetActorLocation(), Monster->HomeLocation) >
							  FMath::Square(Monster->LeashRadius);
	if (Target && (!IsValid(Target) ||
				   (Target->FindComponentByClass<US1HealthComponent>() &&
					!Target->FindComponentByClass<US1HealthComponent>()->IsAlive()) ||
				   FVector::DistSquared(Monster->GetActorLocation(), Target->GetActorLocation()) >
					   FMath::Square(Monster->LoseRadius) ||
				   !Controller->LineOfSightTo(Target)))
		Target = nullptr;
	if (Target && ADesertTown::IsProtected(Monster->GetWorld(), Target->GetActorLocation()))
		Target = nullptr;
	if (OutsideLeash)
		Target = nullptr;
	if (!Target && !OutsideLeash)
	{
		float Nearest = FMath::Square(Monster->DetectionRadius);
		for (TActorIterator<AS1Player> It(Monster->GetWorld()); It; ++It)
		{
			if (US1HealthComponent* Health = It->FindComponentByClass<US1HealthComponent>();
				Health && !Health->IsAlive())
				continue;
			if (ADesertTown::IsProtected(Monster->GetWorld(), It->GetActorLocation()))
				continue;
			const float Distance = FVector::DistSquared(Monster->GetActorLocation(), It->GetActorLocation());
			if (Distance < Nearest &&
				FVector::DistSquared2D(It->GetActorLocation(), Monster->HomeLocation) <=
					FMath::Square(Monster->LeashRadius) &&
				Controller->LineOfSightTo(*It))
			{
				Target = *It;
				Nearest = Distance;
			}
		}
	}
	Blackboard->SetValueAsObject(DesertMonsterKeys::Target, Target);
	Blackboard->SetValueAsBool(DesertMonsterKeys::InRange, Monster->IsInAttackRange(Target));
}

UDesertMonsterTask::UDesertMonsterTask()
{
	bCreateNodeInstance = true;
	bNotifyTick = true;
}

EBTNodeResult::Type UDesertMonsterTask::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* Controller = OwnerComp.GetAIOwner();
	ADesertMonster* Monster = Controller ? Cast<ADesertMonster>(Controller->GetPawn()) : nullptr;
	if (!Monster)
		return EBTNodeResult::Failed;
	Elapsed = 0.f;
	RetryTime = 0.f;
	HitApplied = false;
	if (Action == EDesertMonsterAction::Attack)
	{
		AttackTarget = Cast<AActor>(OwnerComp.GetBlackboardComponent()->GetValueAsObject(DesertMonsterKeys::Target));
		if (!Monster->IsInAttackRange(AttackTarget.Get()))
			return EBTNodeResult::Failed;
		Controller->StopMovement();
		Controller->SetFocus(AttackTarget.Get());
		FRotator Facing = (AttackTarget->GetActorLocation() - Monster->GetActorLocation()).Rotation();
		Monster->SetActorRotation(FRotator(0.f, Facing.Yaw, 0.f));
		Monster->StartAttack();
	}
	else if (Action == EDesertMonsterAction::Patrol)
	{
		Controller->ClearFocus(EAIFocusPriority::Gameplay);
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Monster->GetWorld());
		FNavLocation Destination;
		const FVector Origin = FVector::DistSquared2D(Monster->GetActorLocation(), Monster->HomeLocation) >
									   FMath::Square(Monster->PatrolRadius * 1.5f)
								   ? Monster->HomeLocation
								   : Monster->GetActorLocation();
		if (Navigation && Navigation->GetRandomReachablePointInRadius(Origin, Monster->PatrolRadius, Destination))
			Controller->MoveToLocation(Destination.Location, 65.f);
		else
			Controller->MoveToLocation(Monster->HomeLocation, 65.f);
	}
	return EBTNodeResult::InProgress;
}

void UDesertMonsterTask::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	AAIController* Controller = OwnerComp.GetAIOwner();
	ADesertMonster* Monster = Controller ? Cast<ADesertMonster>(Controller->GetPawn()) : nullptr;
	if (!Monster)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}
	Elapsed += DeltaSeconds;
	if (Action == EDesertMonsterAction::Attack)
	{
		if (!HitApplied && Elapsed >= Monster->GetAttackDuration() * 0.46f)
		{
			HitApplied = true;
			if (Monster->IsInAttackRange(AttackTarget.Get()) && Controller->LineOfSightTo(AttackTarget.Get()))
				UGameplayStatics::ApplyDamage(AttackTarget.Get(), Monster->AttackDamage, Controller, Monster, nullptr);
		}
		if (Elapsed >= Monster->GetAttackDuration() + Monster->AttackCooldown)
		{
			Monster->StopAttack();
			FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
		}
	}
	else if (Action == EDesertMonsterAction::Chase)
	{
		AActor* Target = Cast<AActor>(OwnerComp.GetBlackboardComponent()->GetValueAsObject(DesertMonsterKeys::Target));
		if (!IsValid(Target))
		{
			FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
			return;
		}
		RetryTime -= DeltaSeconds;
		if (RetryTime <= 0.f)
		{
			Controller->SetFocus(Target);
			Controller->MoveToActor(Target, FMath::Max(20.f, Monster->AttackRange - 140.f), true, true, true, nullptr,
									false);
			RetryTime = 0.5f;
		}
		if (Elapsed > 8.f)
			FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
	else if (Elapsed > 12.f || (Elapsed > 2.f && Controller->GetMoveStatus() != EPathFollowingStatus::Moving))
	{
		Controller->StopMovement();
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}

EBTNodeResult::Type UDesertMonsterTask::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* Controller = OwnerComp.GetAIOwner();
	if (Controller)
	{
		Controller->StopMovement();
		Controller->ClearFocus(EAIFocusPriority::Gameplay);
		if (ADesertMonster* Monster = Cast<ADesertMonster>(Controller->GetPawn()))
			Monster->StopAttack();
	}
	AttackTarget.Reset();
	return EBTNodeResult::Aborted;
}

void UDesertMonsterCondition::Configure(FName InKey)
{
	BlackboardKey.SelectedKeyName = InKey;
	FlowAbortMode = EBTFlowAbortMode::Both;
	NodeName = InKey.ToString() + TEXT(" is set (abort both)");
}
