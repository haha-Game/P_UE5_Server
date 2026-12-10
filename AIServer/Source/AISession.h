#pragma once
#include "JobQueue.h"
#include "AIBrain.h"
class AISession;

class AIWorld : public JobQueue
{
public:
	void Receive(std::shared_ptr<AISession> InSession, AIProtocol::WorldFrame InFrame);

private:
	AIBrain Brain;
	AIProtocol::WorldFrame Pending;
	uint64 LastFrame = 0;
	uint32 NextChunk = 0;
};

class AISession : public PacketSession
{
public:
	AISession() = default;
	void OnConnected() override;
	void OnDisconnected() override;
	void OnRecvPacket(BYTE* InBuffer, int32 InSize) override;

private:
	std::shared_ptr<AIWorld> World;
	bool Verified = false;
};
