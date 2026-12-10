#include "pch.h"
#include "Room.h"
#include "ProfessionRules.h"
#include "Player.h"
#include "GameSession.h"
#include <sstream>
#include <cmath>
#include <algorithm>
#include <random>

namespace
{
	float ArenaDistance(const Protocol::PosInfo& a, const Protocol::PosInfo& b)
	{
		return std::hypot(a.x() - b.x(), a.y() - b.y());
	}

	float ArenaSkillRange(uint32 skin, uint32 slot)
	{
		return ProfessionRules::Range(skin, slot);
	}

	bool ArenaInRange(const Protocol::PartyActor& a, const Protocol::PartyActor& b, uint32 slot)
	{
		const float z = a.pos().z() - b.pos().z();
		return std::hypot(ArenaDistance(a.pos(), b.pos()), z) <= ArenaSkillRange(a.skin(), slot);
	}

	Protocol::PosInfo ArenaPoint(uint64 id, float x, float y, float z, float yaw)
	{
		Protocol::PosInfo p;
		p.set_object_id(id);
		p.set_x(x);
		p.set_y(y);
		p.set_z(z);
		p.set_yaw(yaw);
		p.set_state(Protocol::MOVE_STATE_IDLE);
		return p;
	}
}

bool Room::InArena(uint64 id) const
{
	return id && _arenaPhase && (id == _arena[0].id || id == _arena[1].id);
}

void Room::SetArenaPosition(uint64 id, const Protocol::PosInfo& pos)
{
	if (auto it = _partyActors.find(id); it != _partyActors.end())
		it->second.mutable_pos()->CopyFrom(pos);
	if (auto it = _objects.find(id); it != _objects.end())
		it->second->posInfo->CopyFrom(pos);
}

void Room::HandleArena(PlayerRef player, std::string command)
{
	if (!player || _objects.find(player->objectInfo->object_id()) == _objects.end())
		return;
	const uint64 id = player->objectInfo->object_id();
	std::istringstream input(command);
	std::string prefix, action;
	input >> prefix >> action;
	auto notice = [&](const char* message)
	{
		Protocol::S_CHAT p;
		p.set_msg(std::string("ARENA1 NOTICE ") + message);
		if (auto s = player->session.lock())
			s->Send(ServerPacketHandler::MakeSendBuffer(p));
	};
	if (action == "DUMMY_READY")
	{
		player->DummyArenaReady = true;
		return;
	}
	if (ActorMapRoom(id) != 1)
	{
		if (InArena(id))
			LeaveArena(id);
		return;
	}
	if (action == "LEAVE")
	{
		LeaveArena(id);
		return;
	}
	if (action == "CAST")
	{
		uint32 slot = 0;
		input >> slot;
		ArenaCast(id, slot);
		return;
	}
	if (action != "RANDOM" && action != "AI")
		return;
	if (InArena(id))
		return;
	auto found = _partyActors.find(id);
	if (found == _partyActors.end() || found->second.hp() <= 0)
		return;
	if (std::hypot(player->posInfo->x() - 13200.f, player->posInfo->y() + 1900.f) > 700.f)
	{
		notice("DISTANCE");
		return;
	}
	if (_arenaPhase > 1 || (_arenaPhase == 1 && action == "AI"))
	{
		notice("BUSY");
		return;
	}
	uint64 botId = 0;
	if (action == "AI")
	{
		std::vector<uint64> candidates;
		for (auto& item : _partyActors)
		{
			if (item.first == id || ActorMapRoom(item.first) != 1 || item.second.ai() || item.second.hp() <= 0 ||
				item.second.leader_id() || InArena(item.first))
				continue;
			auto Object = _objects.find(item.first);
			if (Object == _objects.end())
				continue;
			auto Dummy = dynamic_pointer_cast<Player>(Object->second);
			auto Session = Dummy ? Dummy->session.lock() : nullptr;
			if (Dummy && Dummy->DummyArenaReady && Session && Session->IsConnected())
				candidates.push_back(item.first);
		}
		if (candidates.empty())
		{
			notice("NO_AI");
			return;
		}
		static std::mt19937 rng(std::random_device{}());
		botId = candidates[std::uniform_int_distribution<size_t>(0, candidates.size() - 1)(rng)];
	}
	const int side = _arenaPhase == 1 ? 1 : 0;
	if (side == 0)
	{
		++_arenaSerial;
		_arenaWinner = 0;
		_arenaPhase = 1;
	}
	auto reserve = [&](int index, uint64 actorId)
	{
		_pveCasts.erase(actorId);
		_pveHits.erase(std::remove_if(_pveHits.begin(), _pveHits.end(),
									  [actorId](const PveHit& Hit)
									  {
										  return Hit.actor == actorId;
									  }),
					   _pveHits.end());
		auto& fighter = _arena[index];
		fighter = ArenaFighter{};
		fighter.id = actorId;
		fighter.original = _partyActors.at(actorId);
		fighter.lastMoveAt = GetTickCount64();
		auto& actor = _partyActors.at(actorId);
		actor.set_hp(1000);
		actor.set_max_hp(1000);
		actor.set_mp(400);
		if (actor.ai())
			actor.set_owner_id(id);
		SetArenaPosition(actorId,
						 ArenaPoint(actorId, index == 0 ? 12400.f : 14000.f, 1100.f, 744.f, index == 0 ? 0.f : 180.f));
	};
	reserve(side, id);
	if (botId)
		reserve(1, botId);
	if (_arena[1].id)
	{
		_arenaPhase = 2;
		_arenaDeadline = GetTickCount64() + 3000;
		_arenaNextAI = _arenaDeadline + 1500;
	}
	SendPartySnapshot();
	SendArenaState();
}

void Room::SendArenaState()
{
	std::ostringstream text;
	text << "ARENA1 STATE " << _arenaSerial << ' ' << _arenaPhase << ' '
		 << (_arenaPhase >= 2 ? static_cast<long long>(_arenaDeadline) - static_cast<long long>(GetTickCount64()) : 0)
		 << ' ' << _arenaWinner;
	for (auto& fighter : _arena)
	{
		Protocol::PartyActor actor;
		if (auto it = _partyActors.find(fighter.id); it != _partyActors.end())
			actor = it->second;
		const auto& p = actor.pos();
		text << ' ' << fighter.id << ' ' << actor.ai() << ' ' << actor.skin() << ' ' << actor.hp() << ' ' << actor.mp()
			 << ' ' << p.x() << ' ' << p.y() << ' ' << p.z() << ' ' << p.yaw();
	}
	Protocol::S_CHAT packet;
	packet.set_msg(text.str());
	BroadcastMap(1, ServerPacketHandler::MakeSendBuffer(packet));
}

bool Room::ArenaMove(Protocol::PosInfo& info)
{
	if (!InArena(info.object_id()))
	{
		// Admission is granted only by matchmaking, independently of client collision.
		const float dx = info.x() - 13200.f, dy = info.y() - 1100.f;
		const float distance = std::hypot(dx, dy);
		if (std::isfinite(distance) && distance < 2350.f)
		{
			const float scale = 2500.f / (std::max)(1.f, distance);
			info.set_x(13200.f + (distance < 1.f ? 0.f : dx * scale));
			info.set_y(1100.f + (distance < 1.f ? -2500.f : dy * scale));
			info.set_state(Protocol::MOVE_STATE_IDLE);
		}
		return false;
	}
	auto& actor = _partyActors.at(info.object_id());
	auto& Fighter = _arena[_arena[0].id == info.object_id() ? 0 : 1];
	const uint64 Now = GetTickCount64();
	auto Object = _objects.find(info.object_id());
	auto Human = Object != _objects.end() ? dynamic_pointer_cast<Player>(Object->second) : nullptr;
	// Only the server-authenticated administrator bypasses the movement-step limit.
	const bool IgnoreMoveStepLimit = Human && Human->Administrator;
	const float Speed = 500.f;
	const float Elapsed = Fighter.lastMoveAt ? std::clamp(float(Now - Fighter.lastMoveAt) * .001f, .2f, 1.f) : .2f;
	const float MaxStep = (std::max)(250.f, Speed * Elapsed + 80.f);
	Fighter.lastMoveAt = Now;
	if (_arenaPhase != 3 || !std::isfinite(info.x()) || !std::isfinite(info.y()) || !std::isfinite(info.z()) ||
		std::hypot(info.x() - 13200.f, info.y() - 1100.f) > 1490.f || std::abs(info.z() - 744.f) > 700.f ||
		(!IgnoreMoveStepLimit && ArenaDistance(info, actor.pos()) > MaxStep))
	{
		info.CopyFrom(actor.pos());
		info.set_state(Protocol::MOVE_STATE_IDLE);
		if (_arenaPhase == 3 && Human)
			if (auto Session = Human->session.lock())
			{
				std::ostringstream Text;
				Text << "ARENA1 CORRECT " << info.object_id() << ' ' << info.x() << ' ' << info.y() << ' ' << info.z()
					 << ' ' << info.yaw();
				Protocol::S_CHAT Correction;
				Correction.set_msg(Text.str());
				Session->Send(ServerPacketHandler::MakeSendBuffer(Correction));
			}
		return true;
	}
	for (auto& fighter : _arena)
		if (fighter.id == info.object_id() && fighter.casting >= 7 &&
			(ArenaDistance(info, fighter.castStart) > 3.f || std::abs(info.z() - fighter.castStart.z()) > 3.f))
		{
			fighter.casting = 0;
			fighter.release = 0;
			Protocol::S_CHAT p;
			p.set_msg("ARENA1 CAST " + std::to_string(fighter.id) + " 0");
			BroadcastMap(1, ServerPacketHandler::MakeSendBuffer(p));
		}
	actor.mutable_pos()->CopyFrom(info);
	return true;
}

void Room::ArenaCast(uint64 id, uint32 slot)
{
	if (_arenaPhase != 3 || !InArena(id) || slot < 1 || slot > 8)
		return;
	const int side = _arena[0].id == id ? 0 : 1;
	auto& fighter = _arena[side];
	auto& actor = _partyActors.at(id);
	auto& enemy = _partyActors.at(_arena[1 - side].id);
	const uint64 now = GetTickCount64();

	if (slot < 7 && !ProfessionRules::IsMelee(actor.skin()) && !_aiReady)
		return;
	if (fighter.casting || fighter.ready[0] > now || fighter.ready[slot] > now ||
		actor.mp() < 12.f + (slot - 1) * 6.f || !ArenaInRange(actor, enemy, slot))
		return;
	fighter.projectile = slot < 7 && !ProfessionRules::IsMelee(actor.skin()) ? ++_nextProjectile : 0;
	fighter.casting = slot;
	fighter.castStart = actor.pos();
	fighter.release = now + (slot >= 7 ? 3000 : actor.skin() == Protocol::PROFESSION_WARRIOR ? 700 : 420);
	Protocol::S_CHAT p;
	p.set_msg("ARENA1 CAST " + std::to_string(id) + " " + std::to_string(slot) + " " +
			  std::to_string(fighter.projectile));
	BroadcastMap(1, ServerPacketHandler::MakeSendBuffer(p));
}

void Room::EndArena(uint64 winner)
{
	_arenaHits.clear();
	_arenaPhase = 4;
	_arenaWinner = winner;
	_arenaDeadline = GetTickCount64() + 5000;
	for (auto& f : _arena)
	{
		f.casting = 0;
		f.release = 0;
	}
	SendArenaState();
}

void Room::ResetArena()
{
	_arenaHits.clear();
	for (auto& f : _arena)
	{
		if (!f.id)
			continue;
		if (auto it = _partyActors.find(f.id); it != _partyActors.end())
		{
			it->second = f.original;
			// Both participants leave together, with separate capsule-safe exit positions.
			const bool Blue = &f == &_arena[0];
			const float ExitX = Blue ? 12900.f : 13500.f;
			const float ExitZ = Blue ? 781.03f : 751.21f;
			SetArenaPosition(f.id, ArenaPoint(f.id, ExitX, -2500.f, ExitZ, 90.f));
		}
	}
	_arenaPhase = 0;
	SendArenaState();
	SendPartySnapshot();
	_arena[0] = ArenaFighter{};
	_arena[1] = ArenaFighter{};
}

void Room::LeaveArena(uint64 id)
{
	if (!InArena(id))
		return;
	if (_arenaPhase == 1)
	{
		ResetArena();
		return;
	}
	if (_arenaPhase == 4)
	{
		ResetArena();
		return;
	}
	EndArena(_arena[0].id == id ? _arena[1].id : _arena[0].id);
}

void Room::TickArena()
{
	if (!_arenaPhase)
		return;
	const uint64 now = GetTickCount64();
	for (auto& f : _arena)
		if (f.id && _partyActors.find(f.id) == _partyActors.end())
		{
			ResetArena();
			return;
		}
	if (_arenaPhase == 2 && now >= _arenaDeadline)
	{
		_arenaPhase = 3;
		_arenaDeadline = now + 180000;
	}
	if (_arenaPhase == 4 && now >= _arenaDeadline)
	{
		ResetArena();
		return;
	}
	if (_arenaPhase == 3)
	{
		for (int i = 0; i < 2; ++i)
		{
			auto& f = _arena[i];
			auto& a = _partyActors.at(f.id);
			auto& target = _partyActors.at(_arena[1 - i].id);
			a.set_mp((std::min)(400.f, a.mp() + 1.8f));
			if (f.casting && now >= f.release)
			{
				const uint32 slot = f.casting;
				f.casting = 0;
				f.release = 0;
				if (slot < 7 && !ProfessionRules::IsMelee(a.skin()) && !_aiReady)
				{
					Protocol::S_CHAT Cancel;
					Cancel.set_msg("ARENA1 CAST " + std::to_string(f.id) + " 0");
					BroadcastMap(1, ServerPacketHandler::MakeSendBuffer(Cancel));
					continue;
				}
				static const uint64 cooldown[] = {2000, 4000, 5000, 6000, 3000, 7000, 9000, 14000};
				auto Object = _objects.find(f.id);
				auto Attacker = Object != _objects.end() ? dynamic_pointer_cast<Player>(Object->second) : nullptr;
				const float Damage =
					Attacker && Attacker->Administrator ? target.hp() : ProfessionRules::Damage(a.skin(), slot);
				a.set_mp((std::max)(0.f, a.mp() - (12.f + (slot - 1) * 6.f)));
				f.ready[slot] = now + cooldown[slot - 1];
				f.ready[0] = now + 1100;

				// Queue authoritative impact, rather than damaging at launch. Area centers
				// stay where the effect was placed; melee is checked again at each strike.
				if (!ArenaInRange(a, target, slot))
					continue;
				ArenaHit Hit;
				Hit.actor = f.id;
				Hit.target = _arena[1 - i].id;
				Hit.skin = a.skin();
				Hit.slot = slot;
				Hit.damage = Damage;
				Hit.center = slot >= 7 && (ProfessionRules::IsMelee(a.skin()) ||
										   (a.skin() == Protocol::PROFESSION_MAGE && slot == 7))
								 ? a.pos()
								 : target.pos();
				Hit.radius = slot >= 7 ? (ProfessionRules::IsMelee(a.skin())		? 480.f
										  : a.skin() == Protocol::PROFESSION_ARCHER ? 600.f
										  : slot == 7								? 650.f
																					: 750.f)
									   : 0.f;
				static const float MageSpeed[] = {1500, 2100, 3000, 1100, 2400, 1700};
				float Delay =
					slot >= 7 ? (a.skin() == Protocol::PROFESSION_MAGE ? (slot == 8 ? 1.05f : .45f) : .4f)
					: ProfessionRules::IsMelee(a.skin())
						? .08f
						: std::clamp(ArenaDistance(a.pos(), target.pos()) / (slot == 2 ? 2800.f : 1900.f), .1f, 1.2f);
				if (a.skin() == Protocol::PROFESSION_MAGE && slot < 7)
				{
					Hit.speed = MageSpeed[slot - 1];
					Hit.center = a.pos();
					Hit.lastTick = now;
					Delay = 0.f;
				}
				if (slot < 7 && !ProfessionRules::IsMelee(a.skin()))
				{
					Hit.projectile = f.projectile;
					Hit.origin = a.pos();
					Hit.launched = now;
					Hit.expires = now + 8000;
					Hit.speed =
						a.skin() == Protocol::PROFESSION_MAGE ? MageSpeed[slot - 1] : (slot == 2 ? 2800.f : 1900.f);
					Hit.travelMs = a.skin() == Protocol::PROFESSION_ARCHER ? static_cast<uint32>(Delay * 1000) : 0;
				}
				const int Count = a.skin() == Protocol::PROFESSION_MAGE ? (slot == 8 ? 3 : 1)
								  : slot == 3 ? (a.skin() == Protocol::PROFESSION_WARRIOR ? 2 : 3)
								  : slot == 4 && a.skin() != Protocol::PROFESSION_WARRIOR ? 5
								  : slot == 7											  ? 4
								  : slot == 8											  ? 6
																						  : 1;
				const float Interval = a.skin() == Protocol::PROFESSION_MAGE				   ? .5f
									   : slot == 4 && a.skin() != Protocol::PROFESSION_WARRIOR ? .65f
									   : slot >= 7											   ? .3f
																							   : .16f;
				for (int Pulse = 0; Pulse < Count; ++Pulse)
				{
					auto Part = Hit;
					Part.damage = Damage / Count;
					Part.impactDelay = static_cast<uint32>(Pulse * Interval * 1000);
					Part.at = now + static_cast<uint64>((Delay + Pulse * Interval) * 1000);
					_arenaHits.push_back(Part);
				}
			}
		}
		uint64 Winner = 0;
		for (auto It = _arenaHits.begin(); It != _arenaHits.end();)
		{
			auto Source = _partyActors.find(It->actor), Target = _partyActors.find(It->target);
			if (Source == _partyActors.end() || Target == _partyActors.end() || Source->second.hp() <= 0 ||
				Target->second.hp() <= 0)
			{
				It = _arenaHits.erase(It);
				continue;
			}
			if (It->projectile)
			{
				if (It->impactMiss || now >= It->expires)
				{
					It = _arenaHits.erase(It);
					continue;
				}
				if (!It->impactReady || now < It->at)
				{
					++It;
					continue;
				}
			}
			else if (now < It->at)
			{
				++It;
				continue;
			}

			const bool InRange = It->radius > 0 ? ArenaDistance(It->center, Target->second.pos()) <= It->radius &&
													  std::abs(It->center.z() - Target->second.pos().z()) < 550.f
												: !ProfessionRules::IsMelee(It->skin) ||
													  ArenaInRange(Source->second, Target->second, It->slot);
			if (InRange)
			{
				auto Object = _objects.find(It->actor);
				auto Human = Object != _objects.end() ? dynamic_pointer_cast<Player>(Object->second) : nullptr;
				Target->second.set_hp(
					(std::max)(0.f, Target->second.hp() -
										(Human && Human->Administrator ? Target->second.hp() : It->damage)));
				if (It->projectile && It->impactDelay == 0)
				{
					Protocol::S_PVE_EVENT Event;
					Event.set_type(10);
					Event.set_actor_id(It->actor);
					Event.set_target_id(It->target);
					Event.set_notice(std::to_string(It->projectile));
					Event.mutable_pos()->CopyFrom(Target->second.pos());
					SendPveEvent(Event);
				}
				if (Target->second.hp() <= 0)
					Winner = It->actor;
			}
			It = _arenaHits.erase(It);
			if (Winner)
				break;
		}
		if (Winner)
			EndArena(Winner);
		if (_arenaPhase == 3 && now >= _arenaDeadline)
		{
			const float a = _partyActors.at(_arena[0].id).hp(), b = _partyActors.at(_arena[1].id).hp();
			EndArena(a == b ? 0 : a > b ? _arena[0].id : _arena[1].id);
		}
	}
	SendArenaState();
}
