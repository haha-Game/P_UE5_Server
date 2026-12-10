#include "Game/Party/S1PartyCompanion.h"
#include "Game/Combat/S1PveSubsystem.h"
#include "Game/Party/S1PartySubsystem.h"
#include "Game/Combat/S1SkillComponent.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/Monsters/DesertMonster.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/Composites/BTComposite_Selector.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "UObject/ConstructorHelpers.h"

AS1PartyCompanion::AS1PartyCompanion()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	AIControllerClass = AS1PartyAIController::StaticClass();
	Skills = CreateDefaultSubobject<US1SkillComponent>(TEXT("SkillComponent"));
	ConstructorHelpers::FClassFinder<UAnimInstance> SharedLocomotion(
		TEXT("/Game/Blueprints/Player/Animation/ABP_CompanionStaff"));
	LocomotionClass = SharedLocomotion.Class;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	GetCapsuleComponent()->SetCanEverAffectNavigation(false);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetRelativeLocation(FVector(0, 0, -98));
	GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
	GetMesh()->SetRelativeScale3D(FVector(.8f));
	GetMesh()->SetCanEverAffectNavigation(false);
	GetCharacterMovement()->MaxWalkSpeed = 420.f;
	GetCharacterMovement()->bUseRVOAvoidance = true;
	GetCharacterMovement()->AvoidanceConsiderationRadius = 350.f;
	for (const TCHAR* Name : {TEXT("Apple"), TEXT("Rabbit"), TEXT("Banana"), TEXT("Tree")})
	{
		const FString Base = FString::Printf(TEXT("/Game/Asset/PlayerSkins/%s/Combined/model"), Name);
		ConstructorHelpers::FObjectFinder<USkeletalMesh> SkinMesh(*Base);
		ConstructorHelpers::FObjectFinder<UAnimSequence> Idle(*(Base + TEXT("IDLE")));
		ConstructorHelpers::FObjectFinder<UAnimSequence> Move(*(Base + TEXT("MOVE")));
		SkinMeshes.Add(SkinMesh.Object);
		Idles.Add(Idle.Object);
		Moves.Add(Move.Object);
	}
	Nameplate = CreateDefaultSubobject<UTextRenderComponent>(TEXT("PartyName"));
	Nameplate->SetupAttachment(GetRootComponent());
	Nameplate->SetRelativeLocation(FVector(0, 0, 145));
	Nameplate->SetHorizontalAlignment(EHTA_Center);
	Nameplate->SetWorldSize(22.f);
	Nameplate->SetTextRenderColor(FColor(255, 224, 130));
	Nameplate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AS1PartyCompanion::Configure(const FS1PartyMember& InMember, bool InSimulate)
{
	const bool WasSimulating = Simulate;
	if (LeaderId && !InMember.LeaderId)
		Home = GetActorLocation();
	PartyActorId = InMember.Id;
	LeaderId = InMember.LeaderId;
	Skin = FMath::Clamp(InMember.Skin, 0, 3);
	Simulate = false; // AIServer owns decisions and locomotion.
	if (!ActorHasTag(TEXT("ArenaParticipant")))
	{
		if (FVector::DistSquared(RemoteLocation, InMember.Location) > FMath::Square(1500.f))
		{
			FieldMotion.Samples.Reset();
			LastLocation = InMember.Location;
			SetActorLocation(InMember.Location, false, nullptr, ETeleportType::TeleportPhysics);
		}
		RemoteLocation = InMember.Location;
		RemoteYaw = InMember.Yaw;
		FieldMotion.Add(GetWorld()->GetTimeSeconds(), RemoteLocation, FRotator(0, RemoteYaw, 0));
	}
	PlayerInfo->set_object_id(PartyActorId);
	if (!GetMesh()->GetSkeletalMeshAsset())
	{
		GetMesh()->SetSkeletalMesh(SkinMeshes[Skin]);
		if (LocomotionClass)
			GetMesh()->SetAnimInstanceClass(LocomotionClass);
		Skills->ConfigureProfession(Skin);
		if (Skills->CastLayerClass)
			GetMesh()->SetOverridePostProcessAnimBP(Skills->CastLayerClass);
		Home = GetActorLocation();
		LastLocation = Home;
		CastTimer = 2.f + Skin * .7f;
	}
	Nameplate->SetText(FText::FromString(InMember.Name + (LeaderId ? TEXT(" [Party]") : TEXT(" [AI]"))));
	Skills->Mana = InMember.Mana;
	if (US1PveSubsystem::Enabled(GetWorld()) && !ActorHasTag(TEXT("ArenaParticipant")))
		if (auto* H = FindComponentByClass<US1HealthComponent>())
		{
			bool Changed = H->Health != InMember.Health;
			H->Health = InMember.Health;
			H->MaxHealth = InMember.MaxHealth;
			if (Changed)
				H->OnHealthChanged.Broadcast(H->Health, H->MaxHealth);
		}

	if (!Simulate)
	{
		if (GetController())
		{
			AController* OldController = GetController();
			OldController->UnPossess();
			OldController->Destroy();
		}
		if (US1HealthComponent* Health = FindComponentByClass<US1HealthComponent>())
		{
			Health->Health = InMember.Health;
			Health->OnHealthChanged.Broadcast(Health->Health, Health->MaxHealth);
		}
		GetCharacterMovement()->DisableMovement();
		GetCharacterMovement()->SetComponentTickEnabled(false);
	}
	else if (HasActorBegunPlay() && !GetController() && !ActorHasTag(TEXT("ArenaParticipant")))
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Home = GetActorLocation();
		SpawnDefaultController();
	}
}

void AS1PartyCompanion::ApplyArenaMotion(const FVector& InPosition, float InYaw, bool InTeleport, bool InActive)
{
	if (InActive)
	{
		if (GetCharacterMovement()->MovementMode != MOVE_None)
			if (auto* AI = Cast<AAIController>(GetController()))
			{
				AI->StopMovement();
				AI->ClearFocus(EAIFocusPriority::Gameplay);
			}
		// Server snapshots are the sole movement driver during the duel.
		GetCharacterMovement()->DisableMovement();
		GetCharacterMovement()->SetComponentTickEnabled(false);
		const double Now = GetWorld()->GetTimeSeconds();
		if (InTeleport)
			ArenaSamples.Reset();
		if (!ArenaSamples.IsEmpty() && Now <= ArenaSamples.Last().Time)
			ArenaSamples.Last() = {Now, InPosition, InYaw};
		else
			ArenaSamples.Add({Now, InPosition, InYaw});
		if (ArenaSamples.Num() > 32)
			ArenaSamples.RemoveAt(0);
		RemoteLocation = InPosition;
		RemoteYaw = InYaw;
		if (InTeleport)
		{
			SetActorLocation(InPosition, false, nullptr, ETeleportType::TeleportPhysics);
			LastLocation = InPosition;
			GetCharacterMovement()->StopMovementImmediately();
		}
	}
	else
	{
		ArenaSamples.Reset();
		FieldMotion.Samples.Reset();
		RemoteLocation = InPosition;
		RemoteYaw = InYaw;
		LastLocation = InPosition;
		GetCharacterMovement()->StopMovementImmediately();
		if (Simulate)
			GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
}

void AS1PartyCompanion::Tick(float DeltaSeconds)
{
	// AI locomotion belongs to its controller; do not run the remote-player forward prediction.
	ACharacter::Tick(DeltaSeconds);
	if (ActorHasTag(TEXT("ArenaParticipant")))
	{
		// Render slightly behind the newest snapshot so packet gaps never restart each step.
		const double RenderTime = GetWorld()->GetTimeSeconds() - .16;
		while (ArenaSamples.Num() > 2 && ArenaSamples[1].Time <= RenderTime)
			ArenaSamples.RemoveAt(0);
		if (!ArenaSamples.IsEmpty())
		{
			FVector Desired = ArenaSamples[0].Position;
			float Yaw = ArenaSamples[0].Yaw;
			if (ArenaSamples.Num() > 1)
			{
				const auto& A = ArenaSamples[0];
				const auto& B = ArenaSamples[1];
				const float Alpha =
					FMath::Clamp(float((RenderTime - A.Time) / FMath::Max(.001, B.Time - A.Time)), 0.f, 1.f);
				Desired = FMath::Lerp(A.Position, B.Position, Alpha);
				Yaw = FMath::Lerp(FRotator(0, A.Yaw, 0), FRotator(0, B.Yaw, 0), Alpha).Yaw;
			}
			SetActorLocation(Desired);
			SetActorRotation(FRotator(0, Yaw, 0));
		}
	}
	else if (!Simulate)
	{
		FVector Position = RemoteLocation;
		FRotator Rotation(0, RemoteYaw, 0);
		FieldMotion.Evaluate(GetWorld()->GetTimeSeconds() - .26, Position, Rotation);
		SetActorLocation(Position);
		SetActorRotation(Rotation);
	}
	const float Speed = Simulate && !ActorHasTag(TEXT("ArenaParticipant"))
							? GetVelocity().Size2D()
							: FVector::Dist2D(LastLocation, GetActorLocation()) / FMath::Max(DeltaSeconds, .001f);
	if (!Simulate || ActorHasTag(TEXT("ArenaParticipant")))
		GetCharacterMovement()->Velocity = (GetActorLocation() - LastLocation) / FMath::Max(DeltaSeconds, .001f);
	LastLocation = GetActorLocation();
	US1HealthComponent* Health = FindComponentByClass<US1HealthComponent>();
	const bool Alive = Health && Health->IsAlive();
	SetMoveState(Speed > 20.f && Alive ? Protocol::MOVE_STATE_RUN : Protocol::MOVE_STATE_IDLE);
	if (!Alive && GetController())
		Cast<AAIController>(GetController())->StopMovement();
	if (APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const float ViewDistance = FVector::DistSquared(Camera->GetCameraLocation(), GetActorLocation());
		if (Alive && !ActorHasTag(TEXT("ArenaParticipant")) && ViewDistance < FMath::Square(9000.f))
			FieldGround.Update(this, DeltaSeconds);
		GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		GetMesh()->SetComponentTickInterval(ViewDistance < FMath::Square(3000.f)   ? 0.f
											: ViewDistance < FMath::Square(6000.f) ? 1.f / 30.f
																				   : .1f);
		Nameplate->SetWorldRotation((Camera->GetCameraLocation() - Nameplate->GetComponentLocation()).Rotation());
		Nameplate->SetVisibility(FVector::DistSquared(Camera->GetCameraLocation(), GetActorLocation()) <
								 FMath::Square(2500.f));
	}
}

void AS1PartyCompanion::Think(float DeltaSeconds)
{
	if (!Simulate || ActorHasTag(TEXT("ArenaParticipant")))
		return;
	US1HealthComponent* Health = FindComponentByClass<US1HealthComponent>();
	AAIController* AI = Cast<AAIController>(GetController());
	US1PartySubsystem* Party = GetWorld()->GetSubsystem<US1PartySubsystem>();
	if (!AI || !Party || !Health || !Health->IsAlive())
		return;
	DecisionTimer -= DeltaSeconds;
	CastTimer -= DeltaSeconds;
	if (DecisionTimer > 0)
		return;
	DecisionTimer = .35f;
	APawn* Leader = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Leader)
		return;
	const FVector Anchor = LeaderId ? Leader->GetActorLocation() : Home;
	const float Distance = FVector::Dist2D(GetActorLocation(), Anchor);
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!LeaderId)
	{
		Target.Reset();
		AI->ClearFocus(EAIFocusPriority::Gameplay);
		if (AI->GetMoveStatus() != EPathFollowingStatus::Moving)
		{
			FNavLocation Destination;
			if (Nav && Nav->GetRandomReachablePointInRadius(Home, 3000.f, Destination))
				AI->MoveToLocation(Destination.Location, 100.f);
			DecisionTimer = FMath::FRandRange(2.f, 5.f);
		}
		return;
	}
	if (Distance > Party->FollowRadius)
	{
		Skills->CancelCast();
		Target.Reset();
		AI->ClearFocus(EAIFocusPriority::Gameplay);
		AI->MoveToLocation(Anchor, 250.f, true, true, false, true, nullptr, false);
		return;
	}
	if (Skills->IsCasting())
	{
		AI->StopMovement();
		return;
	}
	AActor* Enemy = nullptr;
	float Best = FLT_MAX;
	if (LeaderId)
	{
		for (TActorIterator<ADesertMonster> It(GetWorld()); It; ++It)
		{
			US1HealthComponent* EnemyHealth = It->FindComponentByClass<US1HealthComponent>();
			if (!EnemyHealth || !EnemyHealth->IsAlive() ||
				FVector::Dist2D(Anchor, It->GetActorLocation()) > Party->CombatRadius)
				continue;
			const float Score =
				FVector::Dist2D(GetActorLocation(), It->GetActorLocation()) + ((It->GetUniqueID() + Skin) % 3) * 180.f;
			if (Score < Best && AI->LineOfSightTo(*It))
			{
				Best = Score;
				Enemy = *It;
			}
		}
	}
	Target = Enemy;
	if (Enemy)
	{
		AI->SetFocus(Enemy);
		if (CastTimer <= 0 && Skills->IsTargetInSkillRange(Enemy, 1))
		{
			int32 Slot = 0;
			for (int32 Attempt = 0; Attempt < 8; ++Attempt)
			{
				const int32 Candidate = (NextSkill + Attempt) % 8 + 1;
				if (Skills->GetCooldownRemaining(Candidate) <= 0 &&
					Skills->Mana >= Skills->Skills[Candidate - 1].ManaCost)
				{
					Slot = Candidate;
					NextSkill = Candidate % 8;
					break;
				}
			}
			if (!Slot)
				return;
			AI->StopMovement();
			GetCharacterMovement()->StopMovementImmediately();
			Party->RequestCast(this, Slot, Enemy->GetActorLocation());
			CastTimer = Party->SkillInterval + FMath::FRandRange(0.f, 1.7f);
			return;
		}
	}
	else
		AI->ClearFocus(EAIFocusPriority::Gameplay);
	// Each companion chooses a different sector, with small changes between destinations.
	if (AI->GetMoveStatus() != EPathFollowingStatus::Moving || Distance > 800.f)
	{
		const float Phase = Skin * 2.094395f + FMath::FRandRange(-.5f, .5f);
		const FVector Center = Enemy ? Enemy->GetActorLocation() : Anchor;
		const float Radius = Enemy ? Skills->GetCombatRange() * .75f : (LeaderId ? 330.f : 180.f);
		FVector Goal = Center + FVector(FMath::Cos(Phase), FMath::Sin(Phase), 0) * Radius;
		FVector Offset = Goal - Anchor;
		if (Offset.Size2D() > Party->FollowRadius * .8f)
			Goal = Anchor + Offset.GetClampedToMaxSize2D(Party->FollowRadius * .8f);
		FNavLocation Projected;
		if (Nav && Nav->ProjectPointToNavigation(Goal, Projected, FVector(200, 200, 600)))
			AI->MoveToLocation(Projected.Location, 90.f, true, true, false, true, nullptr, false);
	}
}

void AS1PartyCompanion::CastApproved(int32 InSlot, const FVector& InTarget)
{
	if (InSlot == 0)
	{
		if (Skills)
			Skills->CancelCast();
		return;
	}
	if (Simulate)
	{
		if (auto* AI = Cast<AAIController>(GetController()))
			AI->StopMovement();
		GetCharacterMovement()->StopMovementImmediately();
	}
	if (Skills)
		Skills->CastApprovedAtTarget(InSlot, InTarget, Simulate);
}

void AS1PartyAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (auto* Companion = Cast<AS1PartyCompanion>(InPawn); Companion && !Companion->Simulate)
		return;
	UBehaviorTree* Tree = NewObject<UBehaviorTree>(this, TEXT("BT_PartyCompanion"));
	Tree->BlackboardAsset = NewObject<UBlackboardData>(Tree);
	Tree->RootNode = NewObject<UBTComposite_Selector>(Tree);
	FBTCompositeChild Child;
	Child.ChildTask = NewObject<US1PartyBehaviorTask>(Tree);
	Tree->RootNode->Children.Add(Child);
	RunBehaviorTree(Tree);
}

US1PartyBehaviorTask::US1PartyBehaviorTask()
{
	NodeName = TEXT("Party: leash / spread / acquire / periodic spell");
	bNotifyTick = true;
	bCreateNodeInstance = true;
}

EBTNodeResult::Type US1PartyBehaviorTask::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	return OwnerComp.GetAIOwner() ? EBTNodeResult::InProgress : EBTNodeResult::Failed;
}

void US1PartyBehaviorTask::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	if (AAIController* AI = OwnerComp.GetAIOwner())
		if (AS1PartyCompanion* Companion = Cast<AS1PartyCompanion>(AI->GetPawn()))
			Companion->Think(DeltaSeconds);
}
