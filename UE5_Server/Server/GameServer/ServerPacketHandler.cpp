#include "pch.h"

#include "ServerPacketHandler.h"

#include "BufferReader.h"

#include "BufferWriter.h"

#include "Protocol.pb.h"

#include "Room.h"
#include "RoomManager.h"

#include "ObjectUtils.h"

#include "Player.h"

#include "GameSession.h"

#include <cmath>

#include <algorithm>

PacketHandlerFunc GPacketHandler[UINT16_MAX];

bool Handle_INVALID(PacketSessionRef& session, BYTE* buffer, int32 len)

{

	PacketHeader* header = reinterpret_cast<PacketHeader*>(buffer);

	// TODO : Log

	return false;
}

bool Handle_C_LOGIN(PacketSessionRef& session, Protocol::C_LOGIN& pkt)

{

	// TODO : DB에서 Account 정보 긁어온다

	// TODO : DB에서 유저 정보 긁어온다

	auto Client = static_pointer_cast<GameSession>(session);

	if (Client->authenticated.load())
		return false;

	const bool Admin = pkt.username() == "admin" && pkt.password() == "1234";

	Client->administrator.store(Admin);

	Client->authenticated.store(true);

	Protocol::S_LOGIN loginPkt;

	loginPkt.set_administrator(Admin);

	for (int32 i = 0; i < 3; i++)

	{

		Protocol::ObjectInfo* player = loginPkt.add_players();

		Protocol::PosInfo* posInfo = player->mutable_pos_info();

		posInfo->set_x(Utils::GetRandom(0.f, 100.f));

		posInfo->set_y(Utils::GetRandom(0.f, 100.f));

		posInfo->set_z(Utils::GetRandom(0.f, 100.f));

		posInfo->set_yaw(Utils::GetRandom(0.f, 45.f));
	}

	loginPkt.set_success(true);

	SEND_PACKET(loginPkt);

	return true;
}

bool Handle_C_ENTER_GAME(PacketSessionRef& session, Protocol::C_ENTER_GAME& pkt)

{

	// 플레이어 생성

	auto Client = static_pointer_cast<GameSession>(session);

	if (!Client->authenticated.load() || Client->player.load() || pkt.playerindex() > 3)
		return false;

	PlayerRef player = ObjectUtils::CreatePlayer(Client);

	player->Administrator = Client->administrator.load();

	player->Profession = static_cast<uint32>(pkt.playerindex());
	player->Nickname = pkt.nickname();
	if (player->Nickname.empty() || player->Nickname.size() > 64 ||
		std::any_of(player->Nickname.begin(), player->Nickname.end(),
					[](unsigned char ch)
					{
						return ch < 32 || ch == 127;
					}))
		player->Nickname = "Player " + std::to_string(player->objectInfo->object_id());
	auto Clamp = [](float value, float low, float high)
	{
		return std::isfinite(value) && value > 0 ? (std::clamp)(value, low, high) : 1.f;
	};
	player->HeadScale = Clamp(pkt.head_scale(), .8f, 1.3f);
	player->LegScale = Clamp(pkt.leg_scale(), .9f, 1.2f);
	player->TorsoScale = Clamp(pkt.torso_scale(), .85f, 1.2f);

	// 방에 입장

	auto EntryRoom = GRoomManager.FindRoom(static_cast<uint32>(EMapRoom::DesertField));
	if (!EntryRoom)
		return false;
	EntryRoom->DoAsync(&Room::HandleEnterPlayer, player);

	return true;
}

bool Handle_C_LEAVE_GAME(PacketSessionRef& session, Protocol::C_LEAVE_GAME& pkt)

{

	auto gameSession = static_pointer_cast<GameSession>(session);

	PlayerRef player = gameSession->player.load();

	if (player == nullptr)

		return false;

	RoomRef room = player->room.load().lock();

	if (room == nullptr)

		return false;

	room->PostPlayer(player,
					 [](Room& R, PlayerRef P)
					 {
						 R.HandleLeavePlayer(P);
					 });

	return true;
}

bool Handle_C_MOVE(PacketSessionRef& session, Protocol::C_MOVE& pkt)

{

	auto gameSession = static_pointer_cast<GameSession>(session);

	PlayerRef player = gameSession->player.load();

	if (player == nullptr)

		return false;

	RoomRef room = player->room.load().lock();

	if (room == nullptr)

		return false;

	pkt.mutable_info()->set_object_id(player->objectInfo->object_id());

	room->PostPlayer(player,
					 [pkt](Room& R, PlayerRef P)
					 {
						 R.HandleMove(pkt);
					 });

	//room->HandleMove(pkt);

	return true;
}

bool Handle_C_CHAT(PacketSessionRef& session, Protocol::C_CHAT& pkt)
{
	auto Player = static_pointer_cast<GameSession>(session)->player.load();
	if (!Player)
		return false;
	if (auto WorldRoom = Player->room.load().lock())
	{
		if (pkt.room_id() != 0)
			WorldRoom->PostPlayer(Player,
								  [pkt](Room& R, PlayerRef P)
								  {
									  R.HandleChat(P, pkt);
								  });
		else if (pkt.msg().size() <= 128 && pkt.msg().rfind("ARENA1 ", 0) == 0)
			WorldRoom->PostPlayer(Player,
								  [pkt](Room& R, PlayerRef P)
								  {
									  R.HandleArena(P, pkt.msg());
								  });
	}
	return true;
}

bool Handle_C_PARTY_REQUEST(PacketSessionRef& session, Protocol::C_PARTY_REQUEST& pkt)

{

	auto gameSession = static_pointer_cast<GameSession>(session);

	auto player = gameSession->player.load();

	if (!player)
		return false;

	auto room = player->room.load().lock();

	if (!room)
		return false;

	room->PostPlayer(player,
					 [pkt](Room& R, PlayerRef P)
					 {
						 R.HandleParty(P, pkt);
					 });

	return true;
}

bool Handle_C_PVE_REQUEST(PacketSessionRef& session, Protocol::C_PVE_REQUEST& pkt)
{
	auto player = static_pointer_cast<GameSession>(session)->player.load();
	if (!player)
		return false;
	if (auto room = player->room.load().lock())
		room->PostPlayer(player,
						 [pkt](Room& R, PlayerRef P)
						 {
							 R.HandlePve(P, pkt);
						 });
	return true;
}
