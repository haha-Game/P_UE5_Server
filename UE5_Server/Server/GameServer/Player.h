#pragma once
#include "Creature.h"
#include <map>
#include <functional>

class GameSession;
class Room;

class Player : public Creature
{
public:
	Player();
	virtual ~Player();

public:
	weak_ptr<GameSession> session;
	// Request sequence is assigned at ingress; pending actions are touched only by the owning Room queue.
	std::atomic<uint64> RequestSerial{0};
	uint64 NextAction = 1;
	bool RegionActionInFlight = false;
	int ProcessingRegion = -1;
	uint64 RegionTransitions = 0;
	std::map<uint64, std::function<void(Room&, PlayerRef)>> PendingActions;
	bool Administrator = false;
	bool DummyArenaReady = false;
	uint32 Profession = 0;
	std::string Nickname;
	float HeadScale = 1.f, LegScale = 1.f, TorsoScale = 1.f;
};
