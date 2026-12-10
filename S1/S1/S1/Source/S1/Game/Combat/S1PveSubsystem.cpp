#include "Game/Combat/S1PveSubsystem.h"
#include "Game/Monsters/DesertMonster.h"
#include "Game/Bosses/DesertBoss.h"
#include "Game/Bosses/DesertBossPortal.h"
#include "Game/Bosses/SandSovereign.h"
#include "Game/Bosses/BossImpactEffect.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/Combat/S1SkillProjectile.h"
#include "Game/Combat/S1ProfessionAbility.h"
#include "Game/Combat/S1AreaSpell.h"
#include "Game/Combat/S1SkillComponent.h"
#include "Game/Party/S1PartyCompanion.h"
#include "Game/S1Player.h"
#include "Game/UI/DesertHUD.h"
#include "S1GameInstance.h"
#include "ClientPacketHandler.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "BrainComponent.h"

bool US1PveSubsystem::Enabled(const UWorld* InWorld)
{
	return InWorld && InWorld->IsGameWorld() && InWorld->GetMapName().Contains(TEXT("L_DesertOpenField"));
}

bool US1PveSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	auto* W = Cast<UWorld>(Outer);
	return W && (W->WorldType == EWorldType::PIE || W->WorldType == EWorldType::Game);
}

void US1PveSubsystem::Send(Protocol::C_PVE_REQUEST& InPacket)
{
	if (auto* GI = Cast<US1GameInstance>(GetWorld()->GetGameInstance()))
	{
		InPacket.set_room_id(GI->ChatRoomId);
		GI->SendPacket(ClientPacketHandler::MakeSendBuffer(InPacket));
	}
}

AActor* US1PveSubsystem::FindPlayer(uint64 InId) const
{
	for (TActorIterator<AS1Player> It(GetWorld()); It; ++It)
		if (It->GetPlayerInfo()->object_id() == InId)
			return *It;
	return nullptr;
}

ADesertMonster* US1PveSubsystem::FindMonster(uint64 InId) const
{
	return Monsters.FindRef(InId);
}

bool US1PveSubsystem::RequestCast(AActor* InActor, AActor* InTarget, int32 InSlot)
{
	auto* P = Cast<AS1Player>(InActor);
	auto* M = Cast<ADesertMonster>(InTarget);
	if (!Registered || !P || !M || !M->NetworkId)
		return false;
	Protocol::C_PVE_REQUEST Packet;
	Packet.set_action(1);
	Packet.set_actor_id(P->GetPlayerInfo()->object_id());
	Packet.set_target_id(M->NetworkId);
	Packet.set_skill(InSlot);
	Send(Packet);
	return true;
}

bool US1PveSubsystem::RequestTownRespawn()
{
	auto* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	auto* Health = Pawn ? Pawn->FindComponentByClass<US1HealthComponent>() : nullptr;
	if (!Registered || !Health || Health->IsAlive())
		return false;
	Protocol::C_PVE_REQUEST Packet;
	Packet.set_action(3);
	Send(Packet);
	return true;
}

void US1PveSubsystem::RequestCancel(AActor* InActor)
{
	auto* P = Cast<AS1Player>(InActor);
	auto* Bot = Cast<AS1PartyCompanion>(InActor);
	if (!P || (!P->IsMyPlayer() && (!Bot || !Bot->Simulate)))
		return;
	Protocol::C_PVE_REQUEST Packet;
	Packet.set_action(2);
	Packet.set_actor_id(P->GetPlayerInfo()->object_id());
	Send(Packet);
}

void US1PveSubsystem::Tick(float DeltaTime)
{
	if (!Enabled(GetWorld()))
		return;
	auto* P = Cast<AS1Player>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P)
		return;
	uint64 Id = P->GetPlayerInfo()->object_id();
	if (!Id)
		return;
	if (Id != LocalId)
	{
		LocalId = Id;
		Registered = false;
		RegistrationTimer = 0;
		LastEvent = 0;
	}
	RegistrationTimer -= DeltaTime;
	if (!Registered && RegistrationTimer <= 0)
	{
		Protocol::C_PVE_REQUEST Packet;
		Packet.set_action(0);
		Send(Packet);
		RegistrationTimer = 2.f;
	}
	PresentationTime += DeltaTime;
	const bool RefreshPresentation = PresentationTime >= .2f;
	if (RefreshPresentation)
		PresentationTime = 0.f;
	const FVector Viewer = P->GetActorLocation();
	for (auto& Pair : Monsters)
	{
		ADesertMonster* M = Pair.Value;
		if (!IsValid(M) || M->IsDying())
			continue;
		const auto* State = PendingStates.Find(Pair.Key);
		if (!State)
			continue;
		const FVector Target(State->pos().x(), State->pos().y(), State->pos().z());
		const float DistanceSquared = FVector::DistSquared(Viewer, Target);
		if (RefreshPresentation)
			M->UpdatePresentation(DistanceSquared, Cast<ADesertBoss>(M) != nullptr);
		const FVector Before = M->GetActorLocation();
		FVector After = Target;
		FRotator Rotation(0, State->pos().yaw(), 0);
		if (auto* Motion = MotionBuffers.Find(Pair.Key))
			Motion->Evaluate(GetWorld()->GetTimeSeconds() - .18, After, Rotation);
		if (!Before.Equals(After, .01f))
			M->SetActorLocation(After);
		if (!M->GetActorRotation().Equals(Rotation, .01f))
			M->SetActorRotation(Rotation);
		if (DistanceSquared < FMath::Square(9000.f))
			GroundPresentation.FindOrAdd(Pair.Key).Update(M, DeltaTime);
		M->GetCharacterMovement()->Velocity = (After - Before) / FMath::Max(DeltaTime, .001f);
		if (auto* B = Cast<ADesertBoss>(M))
			B->CastRemaining = FMath::Max(0.f, B->CastRemaining - DeltaTime);
	}
}

void US1PveSubsystem::ApplyState(const Protocol::S_PVE_STATE& InPacket)
{
	if (!Enabled(GetWorld()) || InPacket.sequence() < Sequence)
		return;
	auto* GI = Cast<US1GameInstance>(GetWorld()->GetGameInstance());
	if (!GI || InPacket.room_id() != GI->ChatRoomId)
		return;
	if (Sequence != InPacket.sequence())
		SnapshotMembers.Reset();
	Sequence = InPacket.sequence();
	Registered = true;
	for (const auto& State : InPacket.entities())
	{
		const int64 Id = State.id();
		SnapshotMembers.Add(Id);
		PendingStates.Add(Id, State);
		ADesertMonster* M = Monsters.FindRef(Id);
		const bool NewGeneration = Generations.FindRef(Id) != State.generation();
		if (NewGeneration)
		{
			if (IsValid(M))
				M->Destroy();
			M = nullptr;
			DeadUntil.Remove(Id);
			Generations.Add(Id, State.generation());
			MotionBuffers.Remove(Id);
			GroundPresentation.Remove(Id);
		}
		MotionBuffers.FindOrAdd(Id).Add(GetWorld()->GetTimeSeconds(),
										FVector(State.pos().x(), State.pos().y(), State.pos().z()),
										FRotator(0, State.pos().yaw(), 0));
		// Initial/dead AOI snapshots are not a new death event. Only an existing live
		// presentation may play the death animation and create a victory portal.
		if (!IsValid(M) && State.hp() <= 0)
		{
			DeadUntil.Add(Id, GetWorld()->GetTimeSeconds());
			continue;
		}
		if (NewGeneration)
			for (TActorIterator<ADesertBossPortal> Portal(GetWorld()); Portal; ++Portal)
				if (Portal->VictoryReward && Portal->SourceBossId == Id)
					Portal->Destroy();
		if (!IsValid(M))
		{
			UClass* Class = LoadClass<ADesertMonster>(nullptr, UTF8_TO_TCHAR(State.class_path().c_str()));
			if (!Class)
				continue;
			const FTransform Transform(FRotator(0, State.pos().yaw(), 0),
									   FVector(State.pos().x(), State.pos().y(), State.pos().z()));
			M = GetWorld()->SpawnActorDeferred<ADesertMonster>(Class, Transform, nullptr, nullptr,
															   ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!M)
				continue;
			M->NetworkId = Id;
			M->AutoPossessAI = EAutoPossessAI::Disabled;
			UGameplayStatics::FinishSpawningActor(M, Transform);
			if (auto* AI = Cast<AAIController>(M->GetController()))
			{
				AI->StopMovement();
				AI->SetActorTickEnabled(false);
				if (AI->GetBrainComponent())
					AI->GetBrainComponent()->StopLogic(TEXT("IOCP authority"));
			}
			M->GetCharacterMovement()->DisableMovement();
			M->GetCharacterMovement()->SetComponentTickEnabled(false);
			M->GetCharacterMovement()->bOrientRotationToMovement = false;
			M->PrimaryActorTick.TickInterval = .1f;
			if (auto* Boss = Cast<ADesertBoss>(M))
			{
				for (TActorIterator<ADesertBossEncounter> It(GetWorld()); It; ++It)
				{
					if (It->BossClass && M->IsA(It->BossClass))
					{
						It->BindNetworkBoss(Boss);
						break;
					}
				}
			}
			Monsters.Add(Id, M);
		}
		if (auto* B = Cast<ADesertBoss>(M))
		{
			B->Engaged = State.engaged();
			B->Enraged = State.hp() < State.max_hp() * .5f;
			B->CastDuration = State.cast_duration();
			B->CastRemaining = State.cast_remaining();
			const TCHAR* Names[] = {TEXT(""), TEXT("분쇄의 강타"), TEXT("파멸의 돌진"), TEXT("운석 / 맹독 분출"),
									TEXT("대지 붕괴")};
			const TCHAR* Sand[] = {TEXT("왕의 심판"), TEXT("모래지옥"), TEXT("사륜의 역전"), TEXT("사막의 시계"),
								   TEXT("왕릉의 모래창")};
			B->CastName = FText::FromString(State.pattern() >= 10 && State.pattern() < 15
												? Sand[State.pattern() - 10]
												: Names[FMath::Clamp(int32(State.pattern()), 0, 4)]);
		}
		if (auto* H = M->FindComponentByClass<US1HealthComponent>())
		{
			bool Changed = H->Health != State.hp() || H->MaxHealth != State.max_hp();
			H->Health = State.hp();
			H->MaxHealth = State.max_hp();
			if (Changed)
				H->OnHealthChanged.Broadcast(H->Health, H->MaxHealth);
		}
		if (State.hp() <= 0)
			DeadUntil.Add(Id, GetWorld()->GetTimeSeconds());
		else if (State.state() != 2 && State.state() != 4 && M->Attacking)
			M->StopAttack();
	}
	if (InPacket.final_chunk())
	{
		// A complete snapshot is this observer's visible set, including the empty set.
		for (auto It = Monsters.CreateIterator(); It; ++It)
			if (!SnapshotMembers.Contains(It.Key()))
			{
				if (IsValid(It.Value()))
				{
					for (TActorIterator<AActor> Effect(GetWorld()); Effect; ++Effect)
						if (Effect->GetOwner() == It.Value() &&
							(Effect->IsA<ADesertBossHazard>() || Effect->IsA<ASandSovereignHazard>()))
							Effect->Destroy();
					It.Value()->Destroy();
				}
				PendingStates.Remove(It.Key());
				Generations.Remove(It.Key());
				DeadUntil.Remove(It.Key());
				MotionBuffers.Remove(It.Key());
				GroundPresentation.Remove(It.Key());
				It.RemoveCurrent();
			}
	}
}

void US1PveSubsystem::ApplyEvent(const Protocol::S_PVE_EVENT& InPacket)
{
	auto* GI = Cast<US1GameInstance>(GetWorld()->GetGameInstance());
	if (!GI || InPacket.room_id() != GI->ChatRoomId)
		return;
	if (!Enabled(GetWorld()) || InPacket.serial() <= LastEvent)
		return;
	LastEvent = InPacket.serial();
	if (InPacket.type() <= 3)
	{
		AActor* P = FindPlayer(InPacket.actor_id());
		auto* Skills = P ? P->FindComponentByClass<US1SkillComponent>() : nullptr;
		if (!Skills)
			return;
		if (InPacket.type() == 1)
			Skills->BeginNetworkCast(InPacket.skill(), FindMonster(InPacket.target_id()));
		if (InPacket.type() == 2)
			Skills->CancelNetworkCast();
		if (InPacket.type() == 3)
		{
			Skills->NetworkProjectileId = FCString::Strtoui64(UTF8_TO_TCHAR(InPacket.notice().c_str()), nullptr, 10);
			Skills->ReleaseNetworkCast(FVector(InPacket.pos().x(), InPacket.pos().y(), InPacket.pos().z()));
			Skills->ApplyNetworkCooldown(InPacket.skill(), InPacket.skill_cooldown(), InPacket.global_cooldown());
		}
	}
	else if (InPacket.type() == 10)
	{
		US1SkillComponent::ConfirmProjectileImpact(
			GetWorld(), FCString::Strtoui64(UTF8_TO_TCHAR(InPacket.notice().c_str()), nullptr, 10),
			FVector(InPacket.pos().x(), InPacket.pos().y(), InPacket.pos().z()));
	}
	else if (InPacket.type() == 4)
	{
		auto* B = Cast<ADesertBoss>(FindMonster(InPacket.actor_id()));
		if (!B)
			return;
		B->Engaged = true;
		FActorSpawnParameters Params;
		Params.Owner = B;
		Params.Instigator = B;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		FVector Position(InPacket.pos().x(), InPacket.pos().y(), InPacket.pos().z());
		if (InPacket.shape() >= 10)
		{
			if (auto* H = GetWorld()->SpawnActor<ASandSovereignHazard>(Position, FRotator(0, InPacket.pos().yaw(), 0),
																	   Params))
				H->Initialize(static_cast<ESandHazardShape>(InPacket.shape() - 10), InPacket.radius(), InPacket.inner(),
							  InPacket.duration(), InPacket.life(), InPacket.damage(), InPacket.speed());
		}
		else
		{
			Position = B->GroundPoint(Position + FVector(0, 0, 150));
			if (auto* H = GetWorld()->SpawnActor<ADesertBossHazard>(Position, FRotator::ZeroRotator, Params))
				H->Initialize(InPacket.radius(), InPacket.duration(), InPacket.damage(), InPacket.meteor(),
							  InPacket.life() > 1 ? InPacket.life() : 0);
		}
	}
	else if (InPacket.type() == 5)
	{
		auto* M = FindMonster(InPacket.actor_id());
		if (!IsValid(M))
			return;
		M->StartAttack();
		if (auto* S = Cast<ASandSovereign>(M); S && InPacket.skill() > 10 && S->CastAnimation)
			S->GetMesh()->PlayAnimation(S->CastAnimation, false);
		if (M->AttackAnimation && InPacket.duration() > 0)
			M->GetMesh()->SetPlayRate(FMath::Max(.1f, M->AttackAnimation->GetPlayLength() * .5f / InPacket.duration()));
	}
	else if (InPacket.type() == 6)
	{
		auto* P = Cast<AS1Player>(FindPlayer(InPacket.target_id()));
		if (!P || !P->IsMyPlayer())
			return;
		if (InPacket.shape() == 10 || InPacket.shape() == 12)
			if (auto* PC = Cast<APlayerController>(P->GetController()))
				if (auto* HUD = Cast<ADesertHUD>(PC->GetHUD()); HUD && HUD->HUDWidget)
					HUD->HUDWidget->PlaySandBlindness(InPacket.shape() == 12 ? 1.f : .65f);
	}
	else if (InPacket.type() == 9)
	{
		auto* P = Cast<AS1Player>(FindPlayer(InPacket.actor_id()));
		if (!P || !P->IsMyPlayer())
			return;
		if (auto* Skills = P->FindComponentByClass<US1SkillComponent>())
		{
			Skills->ApplyNetworkCooldown(InPacket.skill(), InPacket.skill_cooldown(), InPacket.global_cooldown());
			Skills->ShowCastFailure(UTF8_TO_TCHAR(InPacket.notice().c_str()));
		}
	}
	else if (InPacket.type() == 8)
	{
		auto* P = Cast<AS1Player>(FindPlayer(InPacket.actor_id()));
		if (!P)
			return;
		P->GetCharacterMovement()->StopMovementImmediately();
		P->SetActorLocation(FVector(InPacket.pos().x(), InPacket.pos().y(), InPacket.pos().z()), false, nullptr,
							ETeleportType::TeleportPhysics);
	}
}

void US1PveSubsystem::ResetForRoom()
{
	for (TActorIterator<ADesertBossPortal> Portal(GetWorld()); Portal; ++Portal)
		if (Portal->VictoryReward)
			Portal->Destroy();
	for (auto& Entry : Monsters)
		if (IsValid(Entry.Value))
			Entry.Value->Destroy();
	Monsters.Reset();
	SnapshotMembers.Reset();
	PendingStates.Reset();
	Generations.Reset();
	DeadUntil.Reset();
	MotionBuffers.Reset();
	GroundPresentation.Reset();
	Sequence = 0;
	LastEvent = 0;
	// Cancel presentation only; the server already cancelled the old room's cast and delayed hits.
	if (auto* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
		if (auto* Skills = Pawn->FindComponentByClass<US1SkillComponent>())
			Skills->CancelNetworkCast();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		if (It->IsA<AS1SkillProjectile>() || It->IsA<AS1AreaSpell>() || It->IsA<AS1ProfessionAbility>() ||
			It->IsA<ADesertBossHazard>() || It->IsA<ASandSovereignHazard>())
			It->Destroy();
}
