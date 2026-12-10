#pragma once
#include "Session.h"
#include "AIProtocol.pb.h"

class AIConnection : public PacketSession
{
public:
	explicit AIConnection(std::weak_ptr<Room> InOwner) : Owner(std::move(InOwner))
	{
	}

	void OnConnected() override;
	void OnDisconnected() override;
	void OnRecvPacket(BYTE* InBuffer, int32 InSize) override;

private:
	std::weak_ptr<Room> Owner;
};
