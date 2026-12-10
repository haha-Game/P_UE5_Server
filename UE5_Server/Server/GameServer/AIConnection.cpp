#include "pch.h"
#include "AIConnection.h"
#include "AIWire.h"
#include "Room.h"

void AIConnection::OnConnected()
{
	AIProtocol::Hello Hello;
	Hello.set_version(AIWire::Version);
	Hello.set_world_hash(AIWire::DataHash());
	Send(AIWire::Pack(AIWire::HelloId, Hello));
}

void AIConnection::OnDisconnected()
{
	auto RoomOwner = Owner.lock();
	if (!RoomOwner)
		return;
	RoomOwner->DoAsync(&Room::AIClosed, std::static_pointer_cast<AIConnection>(shared_from_this()));
}

void AIConnection::OnRecvPacket(BYTE* B, int32 Size)
{
	auto RoomOwner = Owner.lock();
	if (!RoomOwner)
	{
		Disconnect(L"Room expired");
		return;
	}
	auto Self = std::static_pointer_cast<AIConnection>(shared_from_this());
	uint16 Id = reinterpret_cast<PacketHeader*>(B)->id;
	if (Id == AIWire::HelloId)
	{
		AIProtocol::Hello H;
		if (!AIWire::Read(B, Size, H) || H.version() != AIWire::Version || H.world_hash() != AIWire::DataHash())
		{
			Disconnect(L"AI handshake mismatch");
			return;
		}
		RoomOwner->DoAsync(&Room::AIReady, Self);
	}
	else if (Id == AIWire::DecisionId)
	{
		AIProtocol::DecisionFrame F;
		if (!AIWire::Read(B, Size, F))
		{
			Disconnect(L"Bad AI decision");
			return;
		}
		RoomOwner->DoAsync(&Room::AIResult, Self, F);
	}
	else
		Disconnect(L"Unknown AI packet");
}
