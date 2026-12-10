#include "Game/Party/S1PartySubsystem.h"
#include "Game/Combat/S1PveSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Game/World/SunTempleSubsystem.h"
#include "Game/Party/S1PartyCompanion.h"
#include "Game/Party/S1PartyMenu.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/Combat/S1SkillComponent.h"
#include "Game/Combat/S1Targeting.h"
#include "Game/UI/DesertHUD.h"
#include "S1GameInstance.h"
#include "Network/PacketSession.h"
#include "ClientPacketHandler.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "Game/Monsters/DesertMonster.h"
#include "Components/DecalComponent.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInterface.h"
#include "Camera/PlayerCameraManager.h"
#include "Game/Bosses/DesertBossPortal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AIController.h"

bool US1PartySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

US1PartySubsystem* US1PartySubsystem::ForSession(const PacketSession* InSession)
{
	if (!GEngine)
		return nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		UWorld* World = Context.World();
		US1GameInstance* GI = World ? Cast<US1GameInstance>(World->GetGameInstance()) : nullptr;
		if (GI && GI->GameServerSession.Get() == InSession)
			return World->GetSubsystem<US1PartySubsystem>();
	}
	return nullptr;
}

void US1PartySubsystem::Send(Protocol::C_PARTY_REQUEST& InPacket)
{
	if (US1GameInstance* GI = Cast<US1GameInstance>(GetWorld()->GetGameInstance()))
		GI->SendPacket(ClientPacketHandler::MakeSendBuffer(InPacket));
}

void US1PartySubsystem::SendAction(int32 InAction, int64 InTarget)
{
	if (!LocalId)
		return;
	if (InAction == 1)
	{
		APawn* Viewer = UGameplayStatics::GetPlayerPawn(this, 0);
		AS1Player* Target = Companions.FindRef(InTarget);
		if (!Target)
		{
			for (TActorIterator<AS1Player> It(GetWorld()); It; ++It)
			{
				if (static_cast<int64>(It->GetPlayerInfo()->object_id()) == InTarget)
				{
					Target = *It;
					break;
				}
			}
		}
		if (!Viewer || !IsValid(Target) ||
			FVector::DistSquared(Viewer->GetActorLocation(), Target->GetActorLocation()) > FMath::Square(2000.f))
		{
			CloseMenu();
			return;
		}
	}
	Protocol::C_PARTY_REQUEST Packet;
	Packet.set_action(InAction);
	Packet.set_target_id(InTarget);
	Send(Packet);
}

void US1PartySubsystem::Tick(float DeltaTime)
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	AS1Player* Player = PC ? Cast<AS1Player>(PC->GetPawn()) : nullptr;
	US1GameInstance* GI = Cast<US1GameInstance>(GetWorld()->GetGameInstance());
	if (!PC || !Player || !GI)
		return;
	if (BoundInput.Get() != PC->InputComponent && PC->InputComponent)
	{
		PC->InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &US1PartySubsystem::ToggleCursor);
		PC->InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &US1PartySubsystem::BeginCameraLook);
		PC->InputComponent->BindKey(EKeys::RightMouseButton, IE_Released, this, &US1PartySubsystem::EndCameraLook);
		BoundInput = PC->InputComponent;
		CursorMode = true;
		PC->bShowMouseCursor = true;
		PC->SetIgnoreLookInput(true);
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
	}
	if (!CursorMode && !PC->IsInputKeyDown(EKeys::RightMouseButton))
		EndCameraLook();
	if (CursorMode && !PC->bShowMouseCursor)
	{
		PC->bShowMouseCursor = true;
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
	}
	if (ADesertMonster* Target = Cast<ADesertMonster>(GetSelectedTarget()))
	{
		if (!IsValid(TargetMarker))
		{
			TargetMarker = NewObject<UDecalComponent>(Player);
			TargetMarker->SetDecalMaterial(LoadObject<UMaterialInterface>(
				nullptr, TEXT("/Game/Asset/UI/DesertHUD/Materials/M_MonsterTargetRing.M_MonsterTargetRing")));
			TargetMarker->SetFadeScreenSize(0.f);
			TargetMarker->SetVisibility(false);
			TargetMarker->RegisterComponent();
			LastMarkerPosition = FVector(UE_BIG_NUMBER);
		}
		const FVector Position = Target->GetActorLocation();
		if (!Position.Equals(LastMarkerPosition, 1.f))
		{
			FHitResult Ground;
			FCollisionQueryParams Query(SCENE_QUERY_STAT(TargetRingGround), false, Target);
			const float HalfHeight = Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const FVector Feet = Position - FVector(0, 0, HalfHeight);
			if (GetWorld()->LineTraceSingleByObjectType(Ground, Feet + FVector(0, 0, 80), Feet - FVector(0, 0, 250),
														FCollisionObjectQueryParams(ECC_WorldStatic), Query))
			{
				LastMarkerPosition = Position;
				if (UPrimitiveComponent* Surface = Ground.GetComponent())
					Surface->SetReceivesDecals(true);
				const float Radius = FMath::Max(90.f, Target->GetCapsuleComponent()->GetScaledCapsuleRadius() * 1.5f);
				TargetMarker->DecalSize = FVector(45.f, Radius, Radius);
				TargetMarker->SetWorldLocationAndRotation(Ground.ImpactPoint + Ground.ImpactNormal * 2.f,
														  (-Ground.ImpactNormal).Rotation());
				TargetMarker->SetVisibility(true);
			}
			else
				TargetMarker->SetVisibility(false);
		}
	}
	else
	{
		if (TargetMarker)
			TargetMarker->SetVisibility(false);
		SelectedTarget.Reset();
		LastMarkerPosition = FVector(UE_BIG_NUMBER);
	}
	if (!GetWorld()->GetMapName().Contains(TEXT("L_DesertOpenField")))
		return;
	ConnectTimer -= DeltaTime;
	if (!GI->GameServerSession.IsValid())
	{
		if (ConnectTimer <= 0)
		{
			ConnectTimer = 8.f;
			GI->ConnectToGameServer();
		}
		return;
	}
	GI->HandleRecvPackets();
	const int64 Id = static_cast<int64>(Player->GetPlayerInfo()->object_id());
	if (Id <= 0)
		return;
	if (LocalId != Id)
	{
		LocalId = Id;
		Registered = false;
	}
	if (!Registered)
	{
		SendAction(0);
		Registered = true;
	}
	SyncTimer -= DeltaTime;
	if (SyncTimer > 0)
		return;
	SyncTimer = .2f;
	Protocol::C_PARTY_REQUEST Vitals;
	Vitals.set_action(5);
	if (US1HealthComponent* Health = Player->FindComponentByClass<US1HealthComponent>())
		Vitals.mutable_actor()->set_hp(Health->Health);
	if (US1SkillComponent* Skills = Player->FindComponentByClass<US1SkillComponent>())
	{
		Vitals.mutable_actor()->set_mp(Skills->Mana);
		Vitals.mutable_actor()->set_skin(Skills->GetProfession());
	}
	Send(Vitals);
	for (auto& Entry : Companions)
	{
		AS1PartyCompanion* Bot = Entry.Value;
		if (!IsValid(Bot) || !Bot->Simulate)
			continue;
		Protocol::C_PARTY_REQUEST State;
		State.set_action(3);
		auto* Actor = State.mutable_actor();
		Actor->set_actor_id(Entry.Key);
		const FVector Position = Bot->GetActorLocation();
		auto* Pos = Actor->mutable_pos();
		Pos->set_x(Position.X);
		Pos->set_y(Position.Y);
		Pos->set_z(Position.Z);
		Pos->set_yaw(Bot->GetActorRotation().Yaw);
		if (US1HealthComponent* Health = Bot->FindComponentByClass<US1HealthComponent>())
			Actor->set_hp(Health->Health);
		Send(State);
	}
	RefreshHUD();
}

void US1PartySubsystem::ApplySnapshot(const Protocol::S_PARTY_SNAPSHOT& InPacket)
{
	auto* GI = Cast<US1GameInstance>(GetWorld()->GetGameInstance());
	if (!GI || InPacket.room_id() != GI->ChatRoomId)
		return;
	TSet<int64> Present;
	auto ReadMember = [](const Protocol::PartyActor& Actor)
	{
		FS1PartyMember Member;
		Member.Id = Actor.actor_id();
		Member.OwnerId = Actor.owner_id();
		Member.LeaderId = Actor.leader_id();
		Member.Name = UTF8_TO_TCHAR(Actor.name().c_str());
		Member.IsAI = Actor.ai();
		Member.Skin = Actor.skin();
		Member.Health = Actor.hp();
		Member.MaxHealth = Actor.max_hp();
		Member.Mana = Actor.mp();
		Member.MaxMana = Actor.max_mp();
		Member.Location = FVector(Actor.pos().x(), Actor.pos().y(), Actor.pos().z());
		Member.Yaw = Actor.pos().yaw();
		return Member;
	};
	Members.Reset();
	for (const Protocol::PartyActor& Actor : InPacket.actors())
	{
		FS1PartyMember Member = ReadMember(Actor);
		Members.Add(Member.Id, Member);
		if (!Member.IsAI)
		{
			if (auto* Pve = GetWorld()->GetSubsystem<US1PveSubsystem>())
				if (auto* Human = Cast<AS1Player>(Pve->FindPlayer(Member.Id)))
				{
					if (auto* H = Human->FindComponentByClass<US1HealthComponent>();
						H && US1PveSubsystem::Enabled(GetWorld()) && !Human->ActorHasTag(TEXT("ArenaParticipant")))
					{
						const bool Changed = H->Health != Member.Health;
						H->Health = Member.Health;
						H->MaxHealth = Member.MaxHealth;
						if (Changed)
							H->OnHealthChanged.Broadcast(H->Health, H->MaxHealth);
					}
					Human->SetAppearance(Member.Name, Actor.head_scale(), Actor.leg_scale(), Actor.torso_scale());
					auto* Skills = Human->FindComponentByClass<US1SkillComponent>();
					if (!Skills)
					{
						Skills = NewObject<US1SkillComponent>(Human);
						Skills->RegisterComponent();
					}
					if (!Human->IsMyPlayer())
					{
						const TCHAR* Skins[] = {TEXT("Apple"), TEXT("Rabbit"), TEXT("Banana"), TEXT("Tree")};
						auto* Mesh = LoadObject<USkeletalMesh>(
							nullptr, *FString::Printf(TEXT("/Game/Asset/PlayerSkins/%s/Combined/model"),
													  Skins[FMath::Clamp(Member.Skin, 0, 3)]));
						if (Mesh && Human->GetMesh()->GetSkeletalMeshAsset() != Mesh)
						{
							Human->GetMesh()->SetSkeletalMesh(Mesh);
						}
						// Apple already matches the default mesh: locomotion selection must not depend on a skin change.
						if (Member.Health > 0)
						{
							auto* Locomotion = LoadClass<UAnimInstance>(
								nullptr,
								TEXT("/Game/Blueprints/Player/Animation/ABP_CompanionStaff.ABP_CompanionStaff_C"));
							auto* Animation = Human->GetMesh()->GetAnimInstance();
							if (Locomotion && (!Animation || Animation->GetClass() != Locomotion))
								Human->GetMesh()->SetAnimInstanceClass(Locomotion);
						}
						if (Skills)
							Skills->ConfigureProfession(Member.Skin);
					}
					if (Skills && !Human->ActorHasTag(TEXT("ArenaParticipant")))
						Skills->Mana = Member.Mana;
				}
			continue;
		}
		Present.Add(Member.Id);
		AS1PartyCompanion* Bot = Companions.FindRef(Member.Id);
		if (!IsValid(Bot))
		{
			FVector Position = Member.Location;
			// AIServer supplies the spawn position through GameServer.
			const FTransform Transform(FRotator(0, Member.Yaw, 0), Position);
			Bot = GetWorld()->SpawnActorDeferred<AS1PartyCompanion>(
				AS1PartyCompanion::StaticClass(), Transform, nullptr, nullptr,
				ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
			if (!Bot)
				continue;
			Bot->Configure(Member, false);
			UGameplayStatics::FinishSpawningActor(Bot, Transform);
			Companions.Add(Member.Id, Bot);
		}
		Bot->Configure(Member, false);
	}
	// Remote party metadata updates the HUD only; it never spawns a world actor.
	for (const auto& Actor : InPacket.party_members())
		Members.Add(Actor.actor_id(), ReadMember(Actor));
	for (auto It = Companions.CreateIterator(); It; ++It)
		if (!Present.Contains(It.Key()))
		{
			if (IsValid(It.Value()))
				It.Value()->Destroy();
			It.RemoveCurrent();
		}
	for (const auto& Transfer : InPacket.portal_transfers())
	{
		const int64 Id = Transfer.actor_id();
		if (Id != LocalId)
			continue; // Do not replay travel effects or old transfer positions on remote actors.
		if (AppliedPortalTransfers.FindRef(Id) >= Transfer.serial())
			continue;
		ACharacter* Character =
			Id == LocalId ? Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0)) : Companions.FindRef(Id);
		if (!IsValid(Character))
			continue;
		FVector Destination(Transfer.destination().x(), Transfer.destination().y(), Transfer.destination().z());
		if (Destination.X > 144500 && Destination.X < 155500)
		{
			if (auto* Temple = GetWorld()->GetSubsystem<USunTempleSubsystem>();
				Temple && Temple->BeginSanctumTravel(Character, Destination, false))
				AppliedPortalTransfers.Add(Id, Transfer.serial());
			continue;
		}
		if (auto* AI = Cast<AAIController>(Character->GetController()))
		{
			AI->StopMovement();
			AI->ClearFocus(EAIFocusPriority::Gameplay);
		}
		if (auto* Skills = Character->FindComponentByClass<US1SkillComponent>())
			Skills->CancelCast();
		if (Character->TeleportTo(Destination, FRotator(0, Transfer.destination().yaw(), 0)))
		{
			Character->GetCharacterMovement()->StopMovementImmediately();
			AppliedPortalTransfers.Add(Id, Transfer.serial());
		}
	}
	if (InPacket.portal_invite() && PendingPortalInvite != InPacket.portal_invite())
	{
		if (PortalPrompt)
			PortalPrompt->RemoveFromParent();
		PendingPortalInvite = InPacket.portal_invite();
		APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
		PortalPrompt = CreateWidget<UDesertPortalPrompt>(PC);
		PortalPrompt->FollowInvite = true;
		PortalPrompt->AddToViewport(110);
		EndCameraLook();
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(PortalPrompt->TakeWidget());
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
	}
	if (!InPacket.portal_invite())
	{
		PendingPortalInvite = 0;
		if (PortalPrompt)
		{
			PortalPrompt->RemoveFromParent();
			PortalPrompt = nullptr;
		}
	}

	if (InPacket.pending_inviter() && PendingInviter != static_cast<int64>(InPacket.pending_inviter()))
	{
		PendingInviter = InPacket.pending_inviter();
		if (!CursorMode)
			ToggleCursor();
		if (!Menu)
		{
			Menu = CreateWidget<US1PartyMenu>(UGameplayStatics::GetPlayerController(this, 0));
			Menu->AddToViewport(100);
		}
		Menu->Show(PendingInviter, TEXT("파티 초대"), true, FVector2D(600, 280));
	}
	if (!InPacket.pending_inviter())
		PendingInviter = 0;
	RefreshHUD();
}

void US1PartySubsystem::ApplyCast(const Protocol::S_PARTY_CAST& InPacket)
{
	auto* GI = Cast<US1GameInstance>(GetWorld()->GetGameInstance());
	if (!GI || InPacket.room_id() != GI->ChatRoomId)
		return;
	if (AS1PartyCompanion* Bot = Companions.FindRef(InPacket.actor_id()))
		Bot->CastApproved(InPacket.skill(),
						  FVector(InPacket.target().x(), InPacket.target().y(), InPacket.target().z()));
}

void US1PartySubsystem::RequestCancelCast(AS1PartyCompanion* InActor)
{
	if (!InActor || !InActor->Simulate)
		return;
	Protocol::C_PARTY_REQUEST Packet;
	Packet.set_action(11);
	Packet.mutable_actor()->set_actor_id(InActor->PartyActorId);
	Send(Packet);
}

void US1PartySubsystem::RequestCast(AS1PartyCompanion* InActor, int32 InSlot, FVector InTarget)
{
	if (!InActor || !InActor->Simulate)
		return;
	if (US1PveSubsystem::Enabled(GetWorld()))
	{
		ADesertMonster* Target = nullptr;
		float Best = FMath::Square(300.f);
		for (TActorIterator<ADesertMonster> It(GetWorld()); It; ++It)
		{
			const float D = FVector::DistSquared(It->GetActorLocation(), InTarget);
			if (!It->IsDying() && D < Best)
			{
				Best = D;
				Target = *It;
			}
		}
		if (Target)
			GetWorld()->GetSubsystem<US1PveSubsystem>()->RequestCast(InActor, Target, InSlot);
		return;
	}
	Protocol::C_PARTY_REQUEST Packet;
	Packet.set_action(4);
	Packet.mutable_actor()->set_actor_id(InActor->PartyActorId);
	Packet.set_skill(InSlot);
	Packet.mutable_target()->set_x(InTarget.X);
	Packet.mutable_target()->set_y(InTarget.Y);
	Packet.mutable_target()->set_z(InTarget.Z);
	Send(Packet);
}

TArray<FS1PartyMember> US1PartySubsystem::GetPartyMembers() const
{
	TArray<FS1PartyMember> Result;
	const FS1PartyMember* Self = Members.Find(LocalId);
	if (!Self || !Self->LeaderId)
		return Result;
	for (const auto& Entry : Members)
		if (Entry.Key != LocalId && Entry.Value.LeaderId == Self->LeaderId)
			Result.Add(Entry.Value);
	Result.Sort(
		[](const FS1PartyMember& A, const FS1PartyMember& B)
		{
			return A.Id < B.Id;
		});
	return Result;
}

void US1PartySubsystem::RefreshHUD()
{
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		if (ADesertHUD* HUD = Cast<ADesertHUD>(PC->GetHUD()))
			if (HUD->HUDWidget)
				HUD->HUDWidget->SetPartyMembers(GetPartyMembers());
}

void US1PartySubsystem::ToggleCursor()
{
	CloseMenu(); // Cursor stays visible; Tab only dismisses a party menu.
}

AActor* US1PartySubsystem::GetSelectedTarget() const
{
	AActor* Target = SelectedTarget.Get();
	US1HealthComponent* Health = IsValid(Target) ? Target->FindComponentByClass<US1HealthComponent>() : nullptr;
	return Health && Health->IsAlive() ? Target : nullptr;
}

bool US1PartySubsystem::SelectUnderCursor()
{
	if (!CursorMode)
		return false;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC)
		return true;
	FHitResult Hit;
	TArray<TEnumAsByte<EObjectTypeQuery>> Types;
	Types.Add(UEngineTypes::ConvertToObjectType(ECC_Pawn));
	PC->GetHitResultUnderCursorForObjects(Types, false, Hit);
	FHitResult Wall;
	PC->GetHitResultUnderCursor(ECC_Visibility, false, Wall);
	if (Wall.bBlockingHit && Wall.GetActor() != Hit.GetActor() && Wall.Distance + 5.f < Hit.Distance)
		Hit = Wall;
	ADesertMonster* NewTarget = Cast<ADesertMonster>(Hit.GetActor());
	if (NewTarget && !S1Targeting::IsInRange(PC->GetPawn(), NewTarget))
	{
		CloseMenu();
		return true;
	}
	if (NewTarget && NewTarget == GetSelectedTarget())
	{
		CloseMenu();
		return true;
	}
	if (TargetMarker)
		TargetMarker->SetVisibility(false);
	LastMarkerPosition = FVector(UE_BIG_NUMBER);
	SelectedTarget = NewTarget;
	if (SelectedTarget.IsValid())
	{
		CloseMenu();
		return true;
	}
	int64 TargetId = 0;
	if (AS1PartyCompanion* Bot = Cast<AS1PartyCompanion>(Hit.GetActor()))
		TargetId = Bot->PartyActorId;
	else if (AS1Player* Player = Cast<AS1Player>(Hit.GetActor()))
		TargetId = Player->GetPlayerInfo()->object_id();
	const FS1PartyMember* Member = Members.Find(TargetId);
	if (!Member || TargetId == LocalId)
	{
		CloseMenu();
		return true;
	}
	APawn* Viewer = PC->GetPawn();
	if (!Viewer || !IsValid(Hit.GetActor()) ||
		FVector::DistSquared(Viewer->GetActorLocation(), Hit.GetActor()->GetActorLocation()) > FMath::Square(2000.f))
	{
		CloseMenu();
		return true;
	}
	if (!Menu)
	{
		Menu = CreateWidget<US1PartyMenu>(PC);
		Menu->AddToViewport(100);
	}
	float X = 0, Y = 0;
	PC->GetMousePosition(X, Y);
	Menu->Show(TargetId, Member->Name, false, FVector2D(X, Y));
	return true;
}

void US1PartySubsystem::ShowMemberMenu(int64 InMemberId)
{
	const auto* Self = Members.Find(LocalId);
	const auto* Member = Members.Find(InMemberId);
	if (!Self || !Member || Self->LeaderId != LocalId || Member->LeaderId != LocalId || InMemberId == LocalId)
		return;
	auto* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC)
		return;
	if (!Menu)
	{
		Menu = CreateWidget<US1PartyMenu>(PC);
		Menu->AddToViewport(100);
	}
	float X = 0, Y = 0;
	PC->GetMousePosition(X, Y);
	Menu->Show(InMemberId, Member->Name, false, FVector2D(X, Y), true);
}

void US1PartySubsystem::CloseMenu()
{
	if (Menu)
		Menu->SetVisibility(ESlateVisibility::Collapsed);
}

void US1PartySubsystem::Deinitialize()
{
	if (TargetMarker)
		TargetMarker->DestroyComponent();
	if (Menu)
		Menu->RemoveFromParent();
	if (PortalPrompt)
	{
		PortalPrompt->RemoveFromParent();
		PortalPrompt = nullptr;
	}
	Menu = nullptr;
	Companions.Empty();
	Members.Empty();
	Super::Deinitialize();
}

void US1PartySubsystem::BeginCameraLook()
{
	if (!CursorMode)
		return;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC)
		return;
	CloseMenu();
	PC->GetMousePosition(SavedCursorPosition.X, SavedCursorPosition.Y);
	CursorMode = false;
	PC->SetIgnoreLookInput(false);
	PC->bShowMouseCursor = false;
	FInputModeGameOnly Mode;
	Mode.SetConsumeCaptureMouseDown(false);
	PC->SetInputMode(Mode);
}

void US1PartySubsystem::EndCameraLook()
{
	const bool WasLooking = !CursorMode;
	CursorMode = true;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC)
		return;
	PC->ResetIgnoreLookInput();
	PC->SetIgnoreLookInput(true);
	PC->bShowMouseCursor = true;
	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(Mode);
	if (WasLooking)
		PC->SetMouseLocation(FMath::RoundToInt(SavedCursorPosition.X), FMath::RoundToInt(SavedCursorPosition.Y));
}

void US1PartySubsystem::RequestPortalFollow(const FVector& InDestination)
{
	if (!LocalId || !Members.Contains(LocalId) || !Members.FindRef(LocalId).LeaderId)
		return;
	Protocol::C_PARTY_REQUEST Packet;
	Packet.set_action(8);
	Packet.mutable_target()->set_x(InDestination.X);
	Packet.mutable_target()->set_y(InDestination.Y);
	Packet.mutable_target()->set_z(InDestination.Z);
	Send(Packet);
}

void US1PartySubsystem::RespondPortalFollow(bool InAccept)
{
	if (PendingPortalInvite)
	{
		Protocol::C_PARTY_REQUEST Packet;
		Packet.set_action(InAccept ? 9 : 10);
		Packet.set_target_id(PendingPortalInvite);
		Send(Packet);
	}
	if (PortalPrompt)
	{
		PortalPrompt->RemoveFromParent();
		PortalPrompt = nullptr;
	}
	// Keep the invite id until the server snapshot clears it, avoiding duplicate dialogs.
}

void US1PartySubsystem::ResetForRoom()
{
	CloseMenu();
	SelectedTarget.Reset();
	if (TargetMarker)
		TargetMarker->SetVisibility(false);
	LastMarkerPosition = FVector(UE_BIG_NUMBER);
	for (auto& Entry : Companions)
		if (IsValid(Entry.Value))
			Entry.Value->Destroy();
	Companions.Reset();
	const auto* Self = Members.Find(LocalId);
	const int64 Leader = Self ? Self->LeaderId : 0;
	for (auto It = Members.CreateIterator(); It; ++It)
		if (It.Key() != LocalId && (!Leader || It.Value().LeaderId != Leader))
			It.RemoveCurrent();
	RefreshHUD();
}
