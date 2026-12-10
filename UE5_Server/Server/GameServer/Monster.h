#pragma once
#include "Creature.h"
#include <vector>
#include <unordered_set>

// Room owns these entities; gameplay state survives every client reconnect.
class Monster : public Creature
{
public:
	Monster();
	Monster(const Protocol::PveSpawn& InSpawn, uint64 InId);
	virtual ~Monster() override = default;

	bool IsAlive() const
	{
		return state.hp() > 0.f;
	}

	void ApplyDamage(float InDamage, uint64 InNow);
	Protocol::PveSpawn config;
	Protocol::PveEntity state;
	uint64 ready = 0, death = 0, empty = 0;
	int step = 0;
	std::vector<int> path;
	uint64 pathAt = 0;
	Protocol::PosInfo chargeStart, chargeEnd, wanderTarget;
	uint64 wanderAt = 0, chargeAt = 0;
	std::unordered_set<uint64> chargeHits;
};
