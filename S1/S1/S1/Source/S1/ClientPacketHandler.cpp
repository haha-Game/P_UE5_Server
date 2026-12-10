#include "ClientPacketHandler.h"
#include "Game/Town/DesertTown.h"
#include "EngineUtils.h"
#include "Game/Arena/ArenaSubsystem.h"
#include "Game/Combat/S1PveSubsystem.h"
#include "BufferReader.h"
#include "S1.h"
#include "S1GameInstance.h"
#include "Network/PacketSession.h"
#include "Game/Party/S1PartySubsystem.h"
#include "Engine/Engine.h"

static US1GameInstance* InstanceForSession(const PacketSessionRef& Session)
{
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		UWorld* World = Context.World();
		auto* GI = World ? Cast<US1GameInstance>(World->GetGameInstance()) : nullptr;
		if (GI && GI->GameServerSession.Get() == Session.Get())
			return GI;
	}
	return nullptr;
}

PacketHandlerFunc GPacketHandler[UINT16_MAX];

bool Handle_INVALID(PacketSessionRef& session, BYTE* buffer, int32 len)
{
	return false;
}

bool Handle_S_LOGIN(PacketSessionRef& session, Protocol::S_LOGIN& pkt)
{
	if (auto* GI = InstanceForSession(session))
		GI->ReceiveLogin(pkt.success(), pkt.administrator());
	if (!pkt.success())
		return true;
	for (auto& Player : pkt.players())
	{
	}

	for (int32 i = 0; i < pkt.players_size(); i++)
	{
		const Protocol::ObjectInfo& Player = pkt.players(i);
	}

	// 로비에서 캐릭터 선택해서 인덱스 전송.
	Protocol::C_ENTER_GAME EnterGamePkt;
	EnterGamePkt.set_playerindex(0);
	// Entry is sent only after the user confirms a profession.

	return true;
}

bool Handle_S_ENTER_GAME(PacketSessionRef& session, Protocol::S_ENTER_GAME& pkt)
{
	if (auto* GameInstance = InstanceForSession(session))
	{
		GameInstance->HandleSpawn(pkt);
	}

	return true;
}

bool Handle_S_LEAVE_GAME(PacketSessionRef& session, Protocol::S_LEAVE_GAME& pkt)
{
	if (auto* GameInstance = InstanceForSession(session))
	{
		// TODO : 게임 종료? 로비로?
	}

	return true;
}

bool Handle_S_SPAWN(PacketSessionRef& session, Protocol::S_SPAWN& pkt)
{
	if (auto* GameInstance = InstanceForSession(session))
	{
		GameInstance->HandleSpawn(pkt);
	}

	return true;
}

bool Handle_S_DESPAWN(PacketSessionRef& session, Protocol::S_DESPAWN& pkt)
{
	if (auto* GameInstance = InstanceForSession(session))
	{
		GameInstance->HandleDespawn(pkt);
	}

	return true;
}

bool Handle_S_MOVE(PacketSessionRef& session, Protocol::S_MOVE& pkt)
{
	if (auto* GameInstance = InstanceForSession(session))
	{
		GameInstance->HandleMove(pkt);
	}

	return true;
}

bool Handle_S_CHAT(PacketSessionRef& session, Protocol::S_CHAT& pkt)
{
	if (auto* GI = InstanceForSession(session))
	{
		if (pkt.room_id())
			GI->ReceiveChat(pkt);
		else if (auto* A = GI->GetWorld()->GetSubsystem<UArenaSubsystem>())
			A->Receive(UTF8_TO_TCHAR(pkt.msg().c_str()));
	}
	return true;
}

bool Handle_S_ROOM_STATE(PacketSessionRef& session, Protocol::S_ROOM_STATE& pkt)
{
	if (auto* GI = InstanceForSession(session))
		GI->ReceiveMapRoom(pkt);
	return true;
}

bool Handle_S_PARTY_SNAPSHOT(PacketSessionRef& session, Protocol::S_PARTY_SNAPSHOT& pkt)
{
	if (auto* Party = US1PartySubsystem::ForSession(session.Get()))
		Party->ApplySnapshot(pkt);
	return true;
}

bool Handle_S_PARTY_CAST(PacketSessionRef& session, Protocol::S_PARTY_CAST& pkt)
{
	if (auto* Party = US1PartySubsystem::ForSession(session.Get()))
		Party->ApplyCast(pkt);
	return true;
}

bool Handle_S_PVE_STATE(PacketSessionRef& session, Protocol::S_PVE_STATE& pkt)
{
	if (auto* GI = InstanceForSession(session))
		if (auto* P = GI->GetWorld()->GetSubsystem<US1PveSubsystem>())
			P->ApplyState(pkt);
	return true;
}

bool Handle_S_PVE_EVENT(PacketSessionRef& session, Protocol::S_PVE_EVENT& pkt)
{
	if (auto* GI = InstanceForSession(session))
		if (auto* P = GI->GetWorld()->GetSubsystem<US1PveSubsystem>())
			P->ApplyEvent(pkt);
	return true;
}

bool Handle_S_NPC_STATE(PacketSessionRef& session, Protocol::S_NPC_STATE& pkt)
{
	if (auto* GI = InstanceForSession(session))
		for (TActorIterator<ADesertTown> It(GI->GetWorld()); It; ++It)
			It->ApplyNpcSnapshot(pkt);
	return true;
}
