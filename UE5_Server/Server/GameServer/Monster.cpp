#include "pch.h"
#include "Monster.h"
#include <algorithm>
#include <cmath>
Monster::Monster() = default;

Monster::Monster(const Protocol::PveSpawn& InSpawn, uint64 InId) : config(InSpawn), state(InSpawn.entity())
{
	state.set_id(InId);
	state.set_generation(1);
	state.set_hp(state.max_hp());
	objectInfo->set_object_id(InId);
	posInfo->CopyFrom(state.pos());
}

void Monster::ApplyDamage(float InDamage, uint64 InNow)
{
	if (!IsAlive() || !std::isfinite(InDamage) || InDamage <= 0.f)
		return;
	state.set_hp((std::max)(0.f, state.hp() - InDamage));
	if (!IsAlive())
	{
		state.set_state(3);
		state.set_engaged(false);
		state.set_cast_remaining(0);
		death = InNow;
		ready = death + uint64(config.respawn() * 1000) + 5500;
		chargeAt = 0;
	}
}
