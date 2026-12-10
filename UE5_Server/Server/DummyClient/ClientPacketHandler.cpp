#include "pch.h"
#include "ClientPacketHandler.h"
#include "BotSession.h"
PacketHandlerFunc GPacketHandler[UINT16_MAX];

bool Handle_INVALID(PacketSessionRef&, BYTE*, int32)
{
	return false;
}

bool Handle_S_LOGIN(PacketSessionRef& Session, Protocol::S_LOGIN& Packet)
{
	std::static_pointer_cast<BotSession>(Session)->Receive(Packet);
	return true;
}

bool Handle_S_ENTER_GAME(PacketSessionRef& Session, Protocol::S_ENTER_GAME& Packet)
{
	std::static_pointer_cast<BotSession>(Session)->Receive(Packet);
	return true;
}

bool Handle_S_LEAVE_GAME(PacketSessionRef& Session, Protocol::S_LEAVE_GAME& Packet)
{
	std::static_pointer_cast<BotSession>(Session)->Receive(Packet);
	return true;
}

bool Handle_S_SPAWN(PacketSessionRef& Session, Protocol::S_SPAWN& Packet)
{
	std::static_pointer_cast<BotSession>(Session)->Receive(Packet);
	return true;
}

bool Handle_S_DESPAWN(PacketSessionRef& Session, Protocol::S_DESPAWN& Packet)
{
	std::static_pointer_cast<BotSession>(Session)->Receive(Packet);
	return true;
}

bool Handle_S_MOVE(PacketSessionRef& Session, Protocol::S_MOVE& Packet)
{
	std::static_pointer_cast<BotSession>(Session)->Receive(Packet);
	return true;
}

bool Handle_S_CHAT(PacketSessionRef& Session, Protocol::S_CHAT& Packet)
{
	std::static_pointer_cast<BotSession>(Session)->Receive(Packet);
	return true;
}

bool Handle_S_PARTY_SNAPSHOT(PacketSessionRef& Session, Protocol::S_PARTY_SNAPSHOT& Packet)
{
	std::static_pointer_cast<BotSession>(Session)->Receive(Packet);
	return true;
}

bool Handle_S_PARTY_CAST(PacketSessionRef& Session, Protocol::S_PARTY_CAST& Packet)
{
	std::static_pointer_cast<BotSession>(Session)->Receive(Packet);
	return true;
}

bool Handle_S_PVE_STATE(PacketSessionRef& Session, Protocol::S_PVE_STATE& Packet)
{
	std::static_pointer_cast<BotSession>(Session)->Receive(Packet);
	return true;
}

bool Handle_S_PVE_EVENT(PacketSessionRef& Session, Protocol::S_PVE_EVENT& Packet)
{
	std::static_pointer_cast<BotSession>(Session)->Receive(Packet);
	return true;
}

bool Handle_S_NPC_STATE(PacketSessionRef& Session, Protocol::S_NPC_STATE& Packet)
{
	std::static_pointer_cast<BotSession>(Session)->Receive(Packet);
	return true;
}

bool Handle_S_ROOM_STATE(PacketSessionRef& S, Protocol::S_ROOM_STATE& P)
{
	std::static_pointer_cast<BotSession>(S)->Receive(P);
	return true;
}
