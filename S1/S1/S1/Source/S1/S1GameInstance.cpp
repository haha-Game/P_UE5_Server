// Fill out your copyright notice in the Description page of Project Settings.

#include "S1GameInstance.h"
#include "Sockets.h"
#include "Common/TcpSocketBuilder.h"
#include "Serialization/ArrayWriter.h"
#include "SocketSubsystem.h"
#include "PacketSession.h"
#include "Protocol.pb.h"
#include "ClientPacketHandler.h"
#include "S1MyPlayer.h"
#include "Game/Combat/S1SkillComponent.h"
#include "Game/UI/DesertHUD.h"
#include "Game/Combat/S1PveSubsystem.h"
#include "Game/Party/S1PartySubsystem.h"
#include "Game/Town/DesertTown.h"
#include "EngineUtils.h"
#include "Engine/Texture2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "GameFramework/CharacterMovementComponent.h"

void US1GameInstance::ConnectToGameServer()
{
	if (!LoginRequested || GameServerSession.IsValid())
		return;
	if (Socket)
	{
		ISocketSubsystem::Get()->DestroySocket(Socket);
		Socket = nullptr;
	}
	Socket = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateSocket(TEXT("Stream"), TEXT("Client Socket"));

	FIPv4Address Ip;
	FIPv4Address::Parse(IpAddress, Ip);

	TSharedRef<FInternetAddr> InternetAddr = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr();
	InternetAddr->SetIp(Ip.Value);
	InternetAddr->SetPort(Port);

	GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, FString::Printf(TEXT("Connecting To Server...")));

	bool Connected = Socket && Socket->Connect(*InternetAddr);

	if (Connected)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, FString::Printf(TEXT("Connection Success")));

		// Session
		GameServerSession = MakeShared<PacketSession>(Socket);
		GameServerSession->Run();

		// TEMP : Lobby에서 캐릭터 선택창 등
		{
			Protocol::C_LOGIN Pkt;
			Pkt.set_username(TCHAR_TO_UTF8(*PendingUsername));
			Pkt.set_password(TCHAR_TO_UTF8(*PendingPassword));
			PendingPassword.Empty();
			SendBufferRef SendBuffer = ClientPacketHandler::MakeSendBuffer(Pkt);
			SendPacket(SendBuffer);
		}
	}
	else
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, FString::Printf(TEXT("Connection Failed")));
		if (Socket)
		{
			ISocketSubsystem::Get()->DestroySocket(Socket);
			Socket = nullptr;
		}
	}
}

void US1GameInstance::Shutdown()
{
	DisconnectFromGameServer();
	Super::Shutdown();
}

void US1GameInstance::DisconnectFromGameServer()
{
	ChatRoomId = 0;
	ChatRoomName.Empty();
	ChatMessages.Reset();
	++ChatRevision;
	// Unblock I/O, join both workers, then release the socket they borrow.
	if (Socket)
		Socket->Shutdown(ESocketShutdownMode::ReadWrite);
	if (GameServerSession)
		GameServerSession->Disconnect();
	GameServerSession.Reset();
	if (Socket)
	{
		Socket->Close();
		ISocketSubsystem::Get()->DestroySocket(Socket);
		Socket = nullptr;
	}
	Players.Empty();
	MyPlayer = nullptr;
	LoginRequested = false;
	LoggedIn = false;
	Authenticated = false;
	EntryRequested = false;
	Administrator = false;
	PendingPassword.Empty();
}

void US1GameInstance::HandleRecvPackets()
{
	if (Socket == nullptr || GameServerSession == nullptr)
		return;

	GameServerSession->HandleRecvPackets();
}

void US1GameInstance::SendPacket(SendBufferRef SendBuffer)
{
	if (Socket == nullptr || GameServerSession == nullptr)
		return;

	GameServerSession->SendPacket(SendBuffer);
}

void US1GameInstance::HandleSpawn(const Protocol::ObjectInfo& ObjectInfo, bool IsMine)
{
	if (Socket == nullptr || GameServerSession == nullptr)
		return;

	auto* World = GetWorld();
	if (World == nullptr)
		return;

	// 중복 처리 체크
	const uint64 ObjectId = ObjectInfo.object_id();
	if (Players.Find(ObjectId) != nullptr)
		return;

	FVector SpawnLocation(ObjectInfo.pos_info().x(), ObjectInfo.pos_info().y(), ObjectInfo.pos_info().z());

	if (IsMine)
	{
		auto* PC = UGameplayStatics::GetPlayerController(this, 0);
		AS1Player* Player = Cast<AS1Player>(PC->GetPawn());
		if (Player == nullptr)
			return;

		Player->SetPlayerInfo(ObjectInfo.pos_info());
		MyPlayer = Player;
		Players.Add(ObjectInfo.object_id(), Player);
	}
	else
	{
		// A server-owned actor must exist even when spawn points overlap locally.
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FRotator SpawnRotation(0.f, ObjectInfo.pos_info().yaw(), 0.f);
		AS1Player* Player = World->SpawnActor<AS1Player>(OtherPlayerClass, SpawnLocation, SpawnRotation, SpawnParams);

		if (Player == nullptr)
		{
			// 다른 플레이어 생성 또는 형변환 실패
			return;
		}

		Player->SetPlayerInfo(ObjectInfo.pos_info());
		// Remote avatars use the same baseline mesh placement as the local player.
		if (IsValid(MyPlayer))
		{
			const AS1Player* Defaults = MyPlayer->GetClass()->GetDefaultObject<AS1Player>();
			Player->GetMesh()->SetRelativeTransform(Defaults->GetMesh()->GetRelativeTransform());
		}
		// Seed interpolation before the first movement packet; do not simulate remote gravity.
		Player->GetCharacterMovement()->SetComponentTickEnabled(false);
		Player->SetDestInfo(ObjectInfo.pos_info());
		Players.Add(ObjectInfo.object_id(), Player);
	}
}

void US1GameInstance::HandleSpawn(const Protocol::S_ENTER_GAME& EnterGamePkt)
{
	HandleSpawn(EnterGamePkt.player(), true);
	if (EnterGamePkt.success())
		CompleteLogin();
}

void US1GameInstance::HandleSpawn(const Protocol::S_SPAWN& SpawnPkt)
{
	for (auto& Player : SpawnPkt.players())
	{
		HandleSpawn(Player, false);
	}
}

void US1GameInstance::HandleDespawn(uint64 ObjectId)
{
	if (Socket == nullptr || GameServerSession == nullptr)
		return;

	auto* World = GetWorld();
	if (World == nullptr)
		return;

	AS1Player** FindActor = Players.Find(ObjectId);
	if (FindActor == nullptr)
		return;

	World->DestroyActor(*FindActor);
	Players.Remove(ObjectId);
}

void US1GameInstance::HandleDespawn(const Protocol::S_DESPAWN& DespawnPkt)
{
	for (auto& ObjectId : DespawnPkt.object_ids())
	{
		HandleDespawn(ObjectId);
	}
}

void US1GameInstance::HandleMove(const Protocol::S_MOVE& MovePkt)
{
	if (Socket == nullptr || GameServerSession == nullptr)
		return;

	auto* World = GetWorld();
	if (World == nullptr)
		return;

	const uint64 ObjectId = MovePkt.info().object_id();
	AS1Player** FindActor = Players.Find(ObjectId);
	if (FindActor == nullptr)
		return;

	AS1Player* Player = (*FindActor);
	if (Player->IsMyPlayer())
		return;

	const Protocol::PosInfo& Info = MovePkt.info();
	//Player->SetPlayerInfo(Info);
	Player->SetDestInfo(Info);
}

bool US1GameInstance::SubmitLogin(const FString& InUsername, const FString& InPassword)
{
	if (LoggedIn || GameServerSession.IsValid())
		return false;
	PendingUsername = InUsername.Left(64);
	PendingPassword = InPassword.Left(128);
	LoginRequested = true;
	LoginStatus = TEXT("접속 중...");
	ConnectToGameServer();
	if (!GameServerSession.IsValid())
	{
		LoginRequested = false;
		PendingPassword.Empty();
		LoginStatus = TEXT("서버에 연결할 수 없습니다. 다시 시도해 주세요.");
		return false;
	}
	return true;
}

void US1GameInstance::ReceiveLogin(bool InSuccess, bool InAdministrator)
{
	Administrator = InSuccess && InAdministrator;
	Authenticated = InSuccess;
	LoginRequested = false;
	LoginStatus.Empty();
	if (!InSuccess)
	{
		DisconnectFromGameServer();
		LoginStatus = TEXT("로그인에 실패했습니다.");
	}
}

void US1GameInstance::CompleteLogin()
{
	LoggedIn = true;
	EntryRequested = false;
	LoginStatus.Empty();
	if (auto* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
		if (auto* Character = Cast<ACharacter>(PC->GetPawn()))
		{
			const TCHAR* Skins[] = {TEXT("Apple"), TEXT("Rabbit"), TEXT("Banana"), TEXT("Tree")};
			Character->GetMesh()->SetSkeletalMesh(
				LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Asset/PlayerSkins/%s/Combined/model"),
																	Skins[SelectedProfession])));
			if (auto* Skills = Character->FindComponentByClass<US1SkillComponent>())
				Skills->ConfigureProfession(SelectedProfession);
			if (auto* Player = Cast<AS1Player>(Character))
				Player->SetAppearance(SelectedNickname, SelectedProportions.X, SelectedProportions.Y,
									  SelectedProportions.Z);
			PC->SetViewTarget(Character);
			if (auto* HUD = Cast<ADesertHUD>(PC->GetHUD()); HUD && HUD->HUDWidget && HUD->HUDWidget->PlayerStatus)
			{
				auto* Portrait = LoadObject<UTexture2D>(
					nullptr, *FString::Printf(TEXT("/Game/Asset/UI/DesertHUD/Textures/T_Portrait_%s"),
											  Skins[SelectedProfession]));
				HUD->HUDWidget->PlayerStatus->SetIdentity(FText::FromString(SelectedNickname), 12, Portrait);
			}
			Character->GetCharacterMovement()->MaxWalkSpeed = Administrator ? 2500.f : 500.f;
			Character->GetCharacterMovement()->MaxAcceleration = Administrator ? 12000.f : 2048.f;
		}
	}
}

void US1GameInstance::EnterWithProfession(int32 InProfession)
{
	if (!Authenticated || LoggedIn || EntryRequested || InProfession < 0 || InProfession > 3)
		return;
	SelectedProfession = InProfession;
	EntryRequested = true;
	LoginStatus = TEXT("필드 입장 중...");
	Protocol::C_ENTER_GAME Packet;
	Packet.set_playerindex(InProfession);
	Packet.set_nickname(TCHAR_TO_UTF8(*SelectedNickname));
	Packet.set_head_scale(SelectedProportions.X);
	Packet.set_leg_scale(SelectedProportions.Y);
	Packet.set_torso_scale(SelectedProportions.Z);
	SendPacket(ClientPacketHandler::MakeSendBuffer(Packet));
}

void US1GameInstance::ReceiveMapRoom(const Protocol::S_ROOM_STATE& InPacket)
{
	if (ChatRoomId != InPacket.room_id())
	{
		if (IsValid(MyPlayer))
			MyPlayer->ClearChatBubble();
		TArray<uint64> Remove;
		for (const auto& Entry : Players)
			if (Entry.Value != MyPlayer)
				Remove.Add(Entry.Key);
		for (uint64 Id : Remove)
			HandleDespawn(Id);
		if (auto* World = GetWorld())
		{
			if (auto* Pve = World->GetSubsystem<US1PveSubsystem>())
				Pve->ResetForRoom();
			if (auto* Party = World->GetSubsystem<US1PartySubsystem>())
				Party->ResetForRoom();
			for (TActorIterator<ADesertTown> It(World); It; ++It)
			{
				for (ADesertResident* Resident : It->Residents)
					if (IsValid(Resident))
						Resident->Destroy();
				It->Residents.Reset();
			}
		}
	}
	ChatRoomId = InPacket.room_id();
	ChatRoomName = UTF8_TO_TCHAR(InPacket.room_name().c_str());
	ChatMessages.Reset();
	ChatMessages.Add(FString::Printf(TEXT("[%s] 같은 룸의 플레이어에게만 전달됩니다."), *ChatRoomName));
	++ChatRevision;
}

void US1GameInstance::ReceiveChat(const Protocol::S_CHAT& InPacket)
{
	if (InPacket.room_id() != ChatRoomId)
		return;
	ChatMessages.Add(FString::Printf(TEXT("%s: %s"), UTF8_TO_TCHAR(InPacket.nickname().c_str()),
									 UTF8_TO_TCHAR(InPacket.msg().c_str())));
	// Server echo is the sole source for both local and remote speech bubbles.
	// System messages have no player actor; AOI-absent senders remain chat-log only.
	if (InPacket.playerid() != 0)
	{
		if (auto* Found = Players.Find(InPacket.playerid()); Found && IsValid(*Found))
			(*Found)->ShowChatBubble(UTF8_TO_TCHAR(InPacket.msg().c_str()));
	}
	if (ChatMessages.Num() > 100)
		ChatMessages.RemoveAt(0);
	++ChatRevision;
}

bool US1GameInstance::SendChat(const FString& InMessage)
{
	const FString Message = InMessage.TrimStartAndEnd();
	if (!LoggedIn || !ChatRoomId || Message.IsEmpty() || Message.Len() > 200 || FTCHARToUTF8(*Message).Length() > 600)
		return false;
	Protocol::C_CHAT Packet;
	Packet.set_msg(TCHAR_TO_UTF8(*Message));
	Packet.set_room_id(ChatRoomId);
	SendPacket(ClientPacketHandler::MakeSendBuffer(Packet));
	return true;
}
