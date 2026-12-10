#include "pch.h"
#include "Room.h"
#include "ProfessionRules.h"
#include "Player.h"
#include "GameSession.h"
#include <fstream>
#include <filesystem>
#include <queue>
#include <cmath>
#include <algorithm>
#include <random>
#undef min
#undef max

namespace
{
	float Dist(const Protocol::PosInfo& a, const Protocol::PosInfo& b)
	{
		return std::hypot(a.x() - b.x(), a.y() - b.y());
	}

	Protocol::PosInfo Point(float x, float y, float z = 0, float yaw = 0)
	{
		Protocol::PosInfo p;
		p.set_x(x);
		p.set_y(y);
		p.set_z(z);
		p.set_yaw(yaw);
		return p;
	}

	bool Safe(const Protocol::PosInfo& p)
	{
		return std::hypot(p.x() - 10400.f, p.y()) < 6200;
	}

	float Range(uint32 skin, uint32 slot)
	{
		return ProfessionRules::Range(skin, slot);
	}

	float Damage(uint32 skin, uint32 slot)
	{
		return ProfessionRules::Damage(skin, slot);
	}

	constexpr uint64 Cooldown[8] = {2000, 4000, 5000, 6000, 3000, 7000, 9000, 14000};
}

void Room::LoadPve()
{
	if (_pveLoaded)
		return;
	wchar_t executable[MAX_PATH] = {};
	GetModuleFileNameW(nullptr, executable, MAX_PATH);
	std::ifstream f(std::filesystem::path(executable).parent_path() / "PveWorld.pb", std::ios::binary);
	if (!f || !_pveData.ParseFromIstream(&f) || !_pveData.spawns_size())
		return;
	_pveLoaded = true;
	_pveMobs.resize(_pveData.spawns_size());
	for (int Index = 0; Index < _pveData.spawns_size(); ++Index)
	{
		const auto& Spawn = _pveData.spawns(Index);
		if (MapRoomForX(Spawn.entity().pos().x()) != static_cast<uint32>(_mapType))
			continue;
		_pveMobs[Index] = std::make_unique<Monster>(Spawn, Index + 1);
		_mapRooms.at(_roomId).Monsters.insert(Index + 1);
	}
	std::cout << "Room " << _roomId << " PVE loaded: " << _mapRooms.at(_roomId).Monsters.size() << " creatures, "
			  << _pveData.nodes_size() << " navigation nodes" << std::endl;
}

void Room::SendPveEvent(Protocol::S_PVE_EVENT event, uint64 only)
{
	if (!event.serial())
		event.set_serial(++_pveSerial);
	const uint32 Map =
		(event.type() >= 4 && event.type() <= 6) ? MonsterMapRoom(event.actor_id()) : ActorMapRoom(event.actor_id());
	event.set_room_id(Map);
	auto Buffer = ServerPacketHandler::MakeSendBuffer(event);
	for (uint64 Id : _pveSubscribers)
	{
		if ((only && only != Id) || ActorMapRoom(Id) != Map)
			continue;
		const bool Relevant = (event.type() >= 4 && event.type() <= 6) ? IsMonsterVisible(Id, event.actor_id())
																	   : IsActorVisible(Id, event.actor_id());
		if (!Relevant && !(event.type() == 6 && event.target_id() == Id))
			continue;
		auto It = _objects.find(Id);
		if (It == _objects.end())
			continue;
		if (auto Player = dynamic_pointer_cast<class Player>(It->second))
			if (auto Session = Player->session.lock())
				Session->Send(Buffer);
	}
}

void Room::ReplayPveHazards(uint64 InPlayer, uint64 InMonster)
{
	const uint64 Now = GetTickCount64();
	for (const auto& Hazard : _pveHazards)
		if ((!InMonster || Hazard.event.actor_id() == InMonster) && Hazard.end > Now &&
			MonsterMapRoom(Hazard.event.actor_id()) == ActorMapRoom(InPlayer))
		{
			auto Event = Hazard.event;
			Event.set_serial(0);
			const float Elapsed = std::max(0.f, float(Now - Hazard.start) / 1000.f);
			Event.set_duration(std::max(0.f, Event.duration() - Elapsed));
			Event.set_life(std::max(.01f, float(Hazard.end - Now) / 1000.f - Event.duration()));
			SendPveEvent(Event, InPlayer);
		}
}

void Room::SendPveSnapshot(uint64 only)
{
	if (!_pveLoaded)
		return;
	const uint64 Sequence = ++_pveSequence;
	for (uint64 Id : _pveSubscribers)
	{
		if ((only && only != Id) || ActorMapRoom(Id) != _roomId)
			continue;
		auto It = _objects.find(Id);
		if (It == _objects.end())
			continue;
		auto Player = dynamic_pointer_cast<class Player>(It->second);
		auto Session = Player ? Player->session.lock() : nullptr;
		if (!Session)
			continue;
		std::vector<uint64> Ids;
		if (auto Interest = Interests.find(Id); Interest != Interests.end())
			Ids.assign(Interest->second.Monsters.begin(), Interest->second.Monsters.end());
		std::sort(Ids.begin(), Ids.end());
		for (size_t Start = 0; Start < Ids.size() || Start == 0; Start += 64)
		{
			Protocol::S_PVE_STATE Packet;
			Packet.set_sequence(Sequence);
			Packet.set_server_ms(GetTickCount64());
			Packet.set_room_id(_roomId);
			Packet.set_final_chunk(Start + 64 >= Ids.size());
			for (size_t i = Start; i < std::min(Start + 64, Ids.size()); ++i)
				Packet.add_entities()->CopyFrom(_pveMobs[Ids[i] - 1]->state);
			Session->Send(ServerPacketHandler::MakeSendBuffer(Packet));
		}
	}
}

int Room::PveNode(const Protocol::PosInfo& p) const
{
	int best = -1;
	float distance = 1e20f;
	for (int i = 0; i < _pveData.nodes_size(); ++i)
	{
		const auto& n = _pveData.nodes(i).pos();
		float d = Dist(p, n) + std::abs(p.z() - n.z()) * .3f;
		if (d < distance)
		{
			distance = d;
			best = i;
		}
	}
	return best;
}

void Room::HurtPveActor(uint64 id, float damage, uint64 source, uint32 shape)
{
	auto it = _partyActors.find(id);
	if (ActorMapRoom(id) != MonsterMapRoom(source) || it == _partyActors.end() || InArena(id) || it->second.hp() <= 0 ||
		Safe(it->second.pos()))
		return;
	it->second.set_hp(std::max(0.f, it->second.hp() - damage));
	Protocol::S_PVE_EVENT e;
	e.set_type(6);
	e.set_actor_id(source);
	e.set_target_id(id);
	e.set_damage(damage);
	e.set_shape(shape);
	SendPveEvent(e);
	if (it->second.hp() <= 0 && it->second.ai())
		_pveRespawn[id] = GetTickCount64() + 8000;
}

void Room::HurtPveMob(size_t index, float damage)
{
	_pveMobs[index]->ApplyDamage(damage, GetTickCount64());
}

void Room::HandlePve(PlayerRef player, Protocol::C_PVE_REQUEST pkt)
{
	if (!player || (pkt.action() != 0 && pkt.room_id() != _roomId))
		return;
	ApplyPveRequest(player->objectInfo->object_id(), pkt, false);
}

void Room::RejectPveCast(uint64 InActor, uint32 InSlot, const char* InReason, float InSkillCooldown,
						 float InGlobalCooldown)
{
	auto It = _objects.find(InActor);
	if (It == _objects.end())
		return;
	auto Player = dynamic_pointer_cast<class Player>(It->second);
	auto Session = Player ? Player->session.lock() : nullptr;
	if (!Session)
		return;
	Protocol::S_PVE_EVENT Event;
	Event.set_type(9);
	Event.set_actor_id(InActor);
	Event.set_skill(InSlot);
	Event.set_room_id(_roomId);
	Event.set_serial(++_pveSerial);
	Event.set_notice(InReason);
	Event.set_skill_cooldown(InSkillCooldown);
	Event.set_global_cooldown(InGlobalCooldown);
	Session->Send(ServerPacketHandler::MakeSendBuffer(Event));
}

void Room::ApplyPveRequest(uint64 id, Protocol::C_PVE_REQUEST pkt, bool InAI)
{
	if (!_partyActors.count(id))
	{
		if (!InAI && pkt.action() == 1)
			RejectPveCast(id, pkt.skill(), "not_ready");
		return;
	}
	LoadPve();
	if (!_pveLoaded)
	{
		if (!InAI && pkt.action() == 1)
			RejectPveCast(id, pkt.skill(), "not_ready");
		return;
	}
	if (pkt.action() == 0)
	{
		_pveSubscribers.insert(id);
		SendPveSnapshot(id);
		ReplayPveHazards(id);
		return;
	}
	uint64 actor = pkt.actor_id() ? pkt.actor_id() : id;
	auto found = _partyActors.find(actor);
	if (found == _partyActors.end())
		return;
	auto& a = found->second;
	if (!InAI && actor != id)
		return;
	if (InAI && (!a.ai() || !a.leader_id()))
		return;
	if (InArena(actor))
		return;
	// Human resurrection is explicit; AI companions retain their automatic timer.
	if (pkt.action() == 3)
	{
		if (!InAI && actor == id && !a.ai() && a.hp() <= 0 && !_pveRespawn.count(actor))
			_pveRespawn[actor] = GetTickCount64();
		return;
	}
	if (pkt.action() == 2)
	{
		if (_pveCasts.erase(actor))
		{
			Protocol::S_PVE_EVENT e;
			e.set_type(2);
			e.set_actor_id(actor);
			SendPveEvent(e);
		}
		return;
	}
	uint32 slot = pkt.skill();
	uint64 now = GetTickCount64();
	if (pkt.action() != 1 || slot < 1 || slot > 8)
		return;
	auto Reject = [&](const char* Reason, float Skill = 0, float Global = 0)
	{
		if (!InAI)
			RejectPveCast(id, slot, Reason, Skill, Global);
	};
	if (a.hp() <= 0)
	{
		Reject("dead");
		return;
	}
	if (slot < 7 && !ProfessionRules::IsMelee(a.skin()) && !_aiReady)
	{
		Reject("not_ready");
		return;
	}
	if (_pveCasts.count(actor))
	{
		Reject("casting");
		return;
	}
	if (pkt.target_id() < 1 || pkt.target_id() > _pveMobs.size() || !_pveMobs[pkt.target_id() - 1])
	{
		Reject("target");
		return;
	}
	auto& target = *_pveMobs[pkt.target_id() - 1];
	if (ActorMapRoom(actor) != MonsterMapRoom(pkt.target_id()) || target.state.hp() <= 0)
	{
		Reject("target");
		return;
	}
	if (Safe(a.pos()))
	{
		Reject("safe");
		return;
	}
	if (Dist(a.pos(), target.state.pos()) > Range(a.skin(), slot) + target.config.capsule() * .6f ||
		std::abs(a.pos().z() - target.state.pos().z()) > 2500)
	{
		Reject("range");
		return;
	}
	const float SkillLeft =
		_pveReady[actor * 16 + slot] > now ? float(_pveReady[actor * 16 + slot] - now) / 1000.f : 0.f;
	const float GlobalLeft = _pveReady[actor * 16] > now ? float(_pveReady[actor * 16] - now) / 1000.f : 0.f;
	if (SkillLeft > 0 || GlobalLeft > 0)
	{
		Reject("cooldown", SkillLeft, GlobalLeft);
		return;
	}
	if (a.mp() < 12.f + (slot - 1) * 6.f)
	{
		Reject("mana");
		return;
	}
	PveCast cast;
	cast.actor = actor;
	cast.target = pkt.target_id();
	cast.slot = slot;
	cast.start = a.pos();
	cast.release = now + (slot >= 7 ? 3000 : a.skin() == Protocol::PROFESSION_WARRIOR ? 700 : 420);
	_pveCasts[actor] = cast;
	Protocol::S_PVE_EVENT event;
	event.set_type(1);
	event.set_actor_id(actor);
	event.set_target_id(cast.target);
	event.set_skill(slot);
	event.set_duration(float(cast.release - now) / 1000);
	event.mutable_pos()->CopyFrom(target.state.pos());
	SendPveEvent(event);
}

void Room::StartPvePattern(size_t index, uint64 target)
{
	if (ActorMapRoom(target) != MonsterMapRoom(index + 1))
		return;
	auto& m = *_pveMobs[index];
	auto& s = m.state;
	const auto& aim = _partyActors.at(target).pos();
	const uint64 now = GetTickCount64();
	const bool big = m.config.boss() == 1, sovereign = m.config.boss() == 3, enraged = s.hp() < s.max_hp() * .5f;
	int step = m.step++ % (sovereign ? 5 : 6), pattern = sovereign		 ? 10 + step
														 : step % 2 == 0 ? 1
														 : step == 1	 ? 2
														 : step == 3	 ? 3
																		 : 4;
	float duration = sovereign		? (step == 0 ? 1.7f : 2.8f)
					 : pattern == 1 ? 1.f
					 : pattern == 2 ? 1.8f
					 : pattern == 3 ? (big ? 2.4f : 2.f)
									: 2.2f;
	s.set_pattern(pattern);
	s.set_state(2);
	s.set_engaged(true);
	s.set_target(target);
	s.set_cast_duration(duration);
	s.set_cast_remaining(duration);
	s.mutable_pos()->set_yaw(std::atan2(aim.y() - s.pos().y(), aim.x() - s.pos().x()) * 180.f / 3.14159265f);
	m.ready = now + uint64((duration + (sovereign ? 3.f : 1.5f)) * 1000);
	const auto home = m.config.entity().pos();
	const auto feet = Point(s.pos().x(), s.pos().y(), s.pos().z() - m.config.capsule());
	auto hazard = [&](Protocol::PosInfo p, float radius, float delay, float damage, uint32 shape = 0, float inner = 0,
					  float life = .1f, float speed = 0, bool meteor = false)
	{
		PveHazard h;
		h.start = now;
		h.end = now + uint64((delay + life) * 1000);
		h.next = now + uint64(delay * 1000);
		h.damage = damage * (enraged ? 1.2f : 1.f);
		auto& e = h.event;
		e.set_serial(++_pveSerial);
		e.set_type(4);
		e.set_actor_id(s.id());
		e.mutable_pos()->CopyFrom(p);
		e.set_duration(delay);
		e.set_radius(radius);
		e.set_inner(inner);
		e.set_life(life);
		e.set_speed(speed);
		e.set_shape(shape);
		e.set_meteor(meteor);
		e.set_damage(h.damage);
		_pveHazards.push_back(h);
		SendPveEvent(e);
	};
	float rad = s.pos().yaw() * 3.14159265f / 180;
	if (sovereign)
	{
		auto center = Point(home.x(), home.y(), 8, s.pos().yaw());
		if (step == 0)
			hazard(center, 1800, duration, 150, 14, 0, .65f);
		if (step == 1)
		{
			int count = 0;
			for (auto& a : _partyActors)
				if (ActorMapRoom(a.first) == MonsterMapRoom(s.id()) && a.second.hp() > 0 &&
					(!a.second.ai() || a.second.leader_id()) && Dist(a.second.pos(), home) < m.config.arena() &&
					count++ < (enraged ? 4 : 3))
					hazard(Point(a.second.pos().x(), a.second.pos().y(), 8), 680, duration, 48, 10, 0, 5.5f);
			if (count < 2)
				hazard(Point(home.x() + 1700, home.y() + 900, 8), 680, duration, 48, 10, 0, 5.5f);
			m.ready = now + uint64((duration + 6.5f) * 1000);
		}
		if (step == 2)
		{
			hazard(center, 4100, duration, 190, 11, 1850, .7f);
			hazard(center, 1700, duration + 3.2f, 190, 11, 0, .7f);
			m.ready = now + uint64((duration + 5.2f) * 1000);
		}
		if (step == 3)
		{
			for (int i = 0; i < 4; ++i)
			{
				center.set_yaw(s.pos().yaw() + i * 90);
				hazard(center, 4100, duration, 80, 12, 700, 7, enraged ? 22.f : 17.f);
			}
			m.ready = now + uint64((duration + 8.3f) * 1000);
		}
		if (step == 4)
		{
			hazard(Point(aim.x(), aim.y(), 8), 520, duration, 160, 13, 0, .8f);
			for (int i = 0; i < (enraged ? 7 : 5); ++i)
			{
				float a = i * 2.39996f + m.step, r = 1500 + (i % 2) * 1100;
				hazard(Point(home.x() + std::cos(a) * r, home.y() + std::sin(a) * r, 8), 520, duration + .4f * (i + 1),
					   160, 13, 0, .8f);
			}
			m.ready = now + uint64((duration + 5) * 1000);
		}
	}
	else if (pattern == 1)
		hazard(
			Point(feet.x() + std::cos(rad) * (big ? 480 : 300), feet.y() + std::sin(rad) * (big ? 480 : 300), feet.z()),
			big ? 580 : 360, duration, big ? 75 : 30);
	else if (pattern == 2)
	{
		m.chargeStart = s.pos();
		m.chargeEnd = Point(s.pos().x() + std::cos(rad) * (big ? 2600 : 1800),
							s.pos().y() + std::sin(rad) * (big ? 2600 : 1800), s.pos().z());
		float d = Dist(m.chargeEnd, home), limit = m.config.arena() - 350;
		if (d > limit)
		{
			m.chargeEnd.set_x(home.x() + (m.chargeEnd.x() - home.x()) * limit / d);
			m.chargeEnd.set_y(home.y() + (m.chargeEnd.y() - home.y()) * limit / d);
		}
		m.chargeAt = now + uint64(duration * 1000);
		m.chargeHits.clear();
		m.ready += 850;
		for (int i = 0; i < 7; ++i)
			hazard(Point(feet.x() + (m.chargeEnd.x() - feet.x()) * i / 6.f,
						 feet.y() + (m.chargeEnd.y() - feet.y()) * i / 6.f, feet.z()),
				   big ? 350 : 240, duration + i * .85f / 6, 0);
	}
	else if (pattern == 3)
	{
		int count = 0;
		for (auto& a : _partyActors)
			if (ActorMapRoom(a.first) == MonsterMapRoom(s.id()) && a.second.hp() > 0 &&
				(!a.second.ai() || a.second.leader_id()) && Dist(a.second.pos(), home) < m.config.arena() &&
				count < (enraged ? 5 : 3))
			{
				hazard(Point(a.second.pos().x(), a.second.pos().y(), a.second.pos().z() - 96), big ? 560 : 460,
					   duration + count * .2f, big ? 180 : 55, 0, 0, big ? .1f : 5.f, 0, big);
				++count;
			}
		for (int i = 0; i < (enraged ? 4 : 2); ++i)
		{
			float a = i * 2.39996f + m.step;
			hazard(Point(home.x() + std::cos(a) * m.config.arena() * .42f,
						 home.y() + std::sin(a) * m.config.arena() * .42f, feet.z()),
				   big ? 560 : 460, duration + i * .3f, big ? 180 : 55, 0, 0, big ? .1f : 5.f, 0, big);
		}
		m.ready += 1000;
	}
	else
		hazard(feet, big ? 1650 : 1000, duration, big ? 160 : 70);
	Protocol::S_PVE_EVENT event;
	event.set_type(5);
	event.set_actor_id(s.id());
	event.set_skill(pattern);
	event.set_duration(duration);
	SendPveEvent(event);
}

void Room::TickPve()
{
	if (!_pveLoaded || _pveSubscribers.empty())
		return;
	const uint64 now = GetTickCount64();
	float dt = _pveLast ? std::min(.25f, float(now - _pveLast) / 1000) : .1f;
	_pveLast = now;
	for (auto it = _pveSubscribers.begin(); it != _pveSubscribers.end();)
		if (!_objects.count(*it))
			it = _pveSubscribers.erase(it);
		else
			++it;
	for (auto& pair : _partyActors)
	{
		auto& a = pair.second;
		if (InArena(pair.first))
			continue;
		if (!a.ai())
		{
			auto o = _objects.find(pair.first);
			if (o != _objects.end())
				a.mutable_pos()->CopyFrom(*o->second->posInfo);
		}
		if (a.hp() > 0)
			a.set_mp(std::min(a.max_mp(), a.mp() + 18.f * dt));
	}
	for (auto it = _pveRespawn.begin(); it != _pveRespawn.end();)
	{
		if (it->second > now)
		{
			++it;
			continue;
		}
		auto a = _partyActors.find(it->first);
		if (a != _partyActors.end() && !InArena(it->first))
		{
			a->second.set_hp(a->second.max_hp());
			a->second.set_mp(a->second.max_mp());
			if (!a->second.ai())
			{
				auto pos = Point(10400, -5750, 888, 90);
				pos.set_object_id(it->first);
				a->second.mutable_pos()->CopyFrom(pos);
				auto o = _objects.find(it->first);
				if (o != _objects.end())
				{
					o->second->posInfo->CopyFrom(pos);
					if (auto Human = dynamic_pointer_cast<Player>(o->second))
						UpdateMapRoom(Human);
				}
				Protocol::S_PVE_EVENT e;
				e.set_type(8);
				e.set_actor_id(it->first);
				e.mutable_pos()->CopyFrom(pos);
				e.set_room_id(_roomId);
				e.set_serial(++_pveSerial);
				if (o != _objects.end())
					if (auto P = dynamic_pointer_cast<Player>(o->second))
						if (auto Session = P->session.lock())
							Session->Send(ServerPacketHandler::MakeSendBuffer(e));
			}
		}
		it = _pveRespawn.erase(it);
	}
	for (auto it = _pveCasts.begin(); it != _pveCasts.end();)
	{
		auto c = it->second;
		auto a = _partyActors.find(c.actor);
		auto& m = *_pveMobs[c.target - 1];
		bool cancel = ActorMapRoom(c.actor) != MonsterMapRoom(c.target) || a == _partyActors.end() ||
					  InArena(c.actor) || a->second.hp() <= 0 || m.state.hp() <= 0;
		if (!cancel && c.slot < 7 && !ProfessionRules::IsMelee(a->second.skin()) && !_aiReady)
			cancel = true;
		if (!cancel)
			cancel = (c.slot >= 7 &&
					  (Dist(a->second.pos(), c.start) > 3 || std::abs(a->second.pos().z() - c.start.z()) > 3)) ||
					 Dist(a->second.pos(), m.state.pos()) > Range(a->second.skin(), c.slot) + m.config.capsule() * .6f;
		if (cancel)
		{
			Protocol::S_PVE_EVENT e;
			e.set_type(2);
			e.set_actor_id(c.actor);
			SendPveEvent(e);
			it = _pveCasts.erase(it);
			continue;
		}
		if (now < c.release)
		{
			++it;
			continue;
		}
		uint32 skin = a->second.skin();
		a->second.set_mp(std::max(0.f, a->second.mp() - (12 + (c.slot - 1) * 6.f)));
		_pveReady[c.actor * 16 + c.slot] = now + Cooldown[c.slot - 1];
		_pveReady[c.actor * 16] = now + 1100;
		Protocol::S_PVE_EVENT e;
		e.set_type(3);
		e.set_actor_id(c.actor);
		e.set_target_id(c.target);
		e.set_skill(c.slot);
		e.set_global_cooldown(1.1f);
		e.set_skill_cooldown(float(Cooldown[c.slot - 1]) / 1000.f);
		PveHit hit;
		hit.room = ActorMapRoom(c.actor);
		hit.actor = c.actor;
		hit.target = c.target;
		hit.slot = c.slot;
		hit.skin = skin;
		hit.damage = Damage(skin, c.slot);
		hit.center =
			((c.slot == 7 && skin == Protocol::PROFESSION_MAGE) || (ProfessionRules::IsMelee(skin) && c.slot >= 7))
				? a->second.pos()
				: m.state.pos();
		hit.radius = c.slot >= 7 ? (ProfessionRules::IsMelee(skin)		  ? 480.f
									: skin == Protocol::PROFESSION_ARCHER ? 600.f
									: c.slot == 7						  ? 650.f
																		  : 750.f)
								 : 0;
		static const float mageSpeed[6] = {1500, 2100, 3000, 1100, 2400, 1700};
		float speed =
			skin == Protocol::PROFESSION_ARCHER ? (c.slot == 2 ? 2800.f : 1900.f) : mageSpeed[std::min(c.slot, 6u) - 1];
		float delay = c.slot >= 7 ? (skin == Protocol::PROFESSION_MAGE ? (c.slot == 8 ? 1.05f : .45f) : .4f)
					  : ProfessionRules::IsMelee(skin) ? .08f
													   : Dist(a->second.pos(), m.state.pos()) / speed;
		// Match the presentation's flight duration. Homing spells keep simulating
		// toward the current target instead of using a stale launch-distance timer.
		hit.generation = m.state.generation();
		hit.expires = now + 8000;
		if (c.slot < 7 && skin == Protocol::PROFESSION_ARCHER)
			delay = std::clamp(delay, .1f, 1.2f);
		if (c.slot < 7 && skin == Protocol::PROFESSION_MAGE)
		{
			static const float Radius[] = {28, 18, 22, 32, 40, 35};
			hit.speed = speed;
			hit.arrivalRadius = Radius[c.slot - 1] * 2.f;
			hit.flight = a->second.pos();
			hit.lastFlight = now;
			delay = 0.f;
		}
		if (c.slot < 7 && !ProfessionRules::IsMelee(skin))
		{
			hit.projectile = ++_nextProjectile;
			hit.flight = a->second.pos();
			hit.lastFlight = now;
			hit.speed = speed;
			hit.travelMs = skin == Protocol::PROFESSION_ARCHER ? static_cast<uint32>(delay * 1000) : 0;
		}
		int count = skin == Protocol::PROFESSION_MAGE ? (c.slot == 2 || c.slot == 8 ? 3 : 1)
					: c.slot == 3					  ? (skin == Protocol::PROFESSION_WARRIOR ? 2 : 3)
					: c.slot == 4 && skin != Protocol::PROFESSION_WARRIOR ? 5
					: c.slot == 7										  ? 4
					: c.slot == 8										  ? 6
																		  : 1;
		float interval = skin == Protocol::PROFESSION_MAGE					   ? (c.slot == 8 ? .5f : 0.f)
						 : c.slot == 4 && skin != Protocol::PROFESSION_WARRIOR ? .65f
						 : c.slot >= 7										   ? .3f
																			   : .16f;
		if (hit.projectile)
			e.set_notice(std::to_string(hit.projectile));
		e.mutable_pos()->CopyFrom(hit.center);
		SendPveEvent(e);
		for (int pulse = 0; pulse < count; ++pulse)
		{
			auto part = hit;
			part.damage = skin == Protocol::PROFESSION_MAGE && c.slot == 8 ? hit.damage * (pulse == 0 ? 1.f : .4f)
																		   : hit.damage / count;
			part.impactDelay = static_cast<uint32>(pulse * interval * 1000);
			part.at = now + uint64((std::min(delay, 4.f) + pulse * interval) * 1000);
			_pveHits.push_back(part);
		}
		it = _pveCasts.erase(it);
	}
	for (auto it = _pveHits.begin(); it != _pveHits.end();)
	{
		auto a = _partyActors.find(it->actor);
		if (a == _partyActors.end() || a->second.hp() <= 0 || InArena(it->actor) ||
			ActorMapRoom(it->actor) != it->room || now >= it->expires)
		{
			it = _pveHits.erase(it);
			continue;
		}
		// A despawned/respawned target is a different life, even if its stable ID is reused.
		if (it->radius <= 0 && (!it->target || it->target > _pveMobs.size() || !_pveMobs[it->target - 1] ||
								MonsterMapRoom(it->target) != it->room || _pveMobs[it->target - 1]->state.hp() <= 0 ||
								_pveMobs[it->target - 1]->state.generation() != it->generation))
		{
			it = _pveHits.erase(it);
			continue;
		}
		if (it->projectile)
		{
			if (it->impactMiss)
			{
				it = _pveHits.erase(it);
				continue;
			}
			if (!it->impactReady || it->at > now)
			{
				++it;
				continue;
			}
		}
		else if (it->at > now)
		{
			++it;
			continue;
		}

		if (a != _partyActors.end() && a->second.hp() > 0 && !InArena(it->actor) && ActorMapRoom(it->actor) == it->room)
		{
			auto Owner = _objects.find(it->actor);
			auto Human = Owner != _objects.end() ? std::dynamic_pointer_cast<Player>(Owner->second) : nullptr;
			const bool Admin = Human && Human->Administrator;
			if (it->radius > 0)
			{
				for (size_t i = 0; i < _pveMobs.size(); ++i)
					if (MonsterMapRoom(i + 1) == it->room && Dist(it->center, _pveMobs[i]->state.pos()) <= it->radius &&
						std::abs(it->center.z() - _pveMobs[i]->state.pos().z()) < 2500)
						HurtPveMob(i, Admin ? _pveMobs[i]->state.max_hp() : it->damage);
			}
			else if (it->target && it->target <= _pveMobs.size() && MonsterMapRoom(it->target) == it->room)
			{
				auto& victim = *_pveMobs[it->target - 1];
				if (!ProfessionRules::IsMelee(it->skin) ||
					Dist(a->second.pos(), victim.state.pos()) <=
						Range(it->skin, it->slot) + victim.config.capsule() * .6f)
				{
					float damage = Admin ? victim.state.max_hp() : it->damage;
					if (ProfessionRules::IsMelee(it->skin) && it->slot == 6 &&
						victim.state.hp() < victim.state.max_hp() * .35f)
						damage *= 1.6f;
					HurtPveMob(it->target - 1, damage);
					if (it->projectile && it->impactDelay == 0)
					{
						Protocol::S_PVE_EVENT Event;
						Event.set_type(10);
						Event.set_actor_id(it->actor);
						Event.set_target_id(it->target);
						Event.set_notice(std::to_string(it->projectile));
						Event.mutable_pos()->CopyFrom(victim.state.pos());
						SendPveEvent(Event);
					}
				}
			}
		}
		it = _pveHits.erase(it);
	}
	for (size_t i = 0; i < _pveMobs.size(); ++i)
	{
		if (!_pveMobs[i])
			continue;
		auto& m = *_pveMobs[i];
		auto& s = m.state;
		if (s.hp() <= 0)
		{
			if (now < m.ready)
				continue;
			if (!m.config.boss() && _pveData.nodes_size())
			{
				static std::mt19937 rng(std::random_device{}());
				// Keep each monster's population in its original hunting region. The mutable
				// config is its latest leash home, so it must not be the next region anchor.
				const auto& Anchor = _pveData.spawns(static_cast<int>(i)).entity().pos();
				int Selected = -1, Fallback = -1;
				uint32 Eligible = 0;
				float FarthestPlayer = -1.f;
				for (int Node = 0; Node < _pveData.nodes_size(); ++Node)
				{
					const auto& Position = _pveData.nodes(Node).pos();
					if (Position.x() > 35000 || MapRoomForX(Position.x()) != static_cast<uint32>(_mapType) ||
						Dist(Position, Anchor) > 3000.f || Safe(Position) ||
						Dist(Position, Point(-6400, 1400)) < 3500.f)
						continue;
					float NearestPlayer = 1e20f;
					for (const auto& Actor : _partyActors)
						if (Actor.second.hp() > 0 && ActorMapRoom(Actor.first) == _roomId)
							NearestPlayer = std::min(NearestPlayer, Dist(Actor.second.pos(), Position));
					if (NearestPlayer > FarthestPlayer)
					{
						FarthestPlayer = NearestPlayer;
						Fallback = Node;
					}
					if (NearestPlayer < 1800.f || Dist(Position, s.pos()) < 1000.f)
						continue;
					// Reservoir sampling keeps valid positions equally likely without allocating a list.
					if (std::uniform_int_distribution<uint32>(1, ++Eligible)(rng) == 1)
						Selected = Node;
				}
				if (Selected < 0)
					Selected = Fallback;
				auto Position = Selected >= 0 ? _pveData.nodes(Selected).pos() : Anchor;
				if (Selected >= 0)
					Position.set_z(Position.z() + m.config.capsule() + 4);
				m.config.mutable_entity()->mutable_pos()->CopyFrom(Position);
			}
			s.mutable_pos()->CopyFrom(m.config.entity().pos());
			s.set_hp(s.max_hp());
			s.set_generation(s.generation() + 1);
			s.set_state(0);
			s.set_engaged(false);
			m.step = 0;
			m.path.clear();
			m.pathAt = 0;
			m.death = 0;
			continue;
		}
		if (m.chargeAt && now >= m.chargeAt)
		{
			float alpha = std::min(1.f, float(now - m.chargeAt) / 850.f);
			auto p = m.chargeStart;
			p.set_x(p.x() + (m.chargeEnd.x() - p.x()) * alpha);
			p.set_y(p.y() + (m.chargeEnd.y() - p.y()) * alpha);
			int node = PveNode(p);
			if (node >= 0)
				p.set_z(_pveData.nodes(node).pos().z() + m.config.capsule() + 4);
			p.set_yaw(s.pos().yaw());
			s.mutable_pos()->CopyFrom(p);
			s.set_state(4);
			for (auto& a : _partyActors)
				if (!m.chargeHits.count(a.first) && Dist(a.second.pos(), p) < (m.config.boss() == 1 ? 400 : 280))
				{
					HurtPveActor(a.first, m.config.boss() == 1 ? 140 : 60, s.id());
					m.chargeHits.insert(a.first);
				}
			if (alpha >= 1)
				m.chargeAt = 0;
		}
		if (now < m.ready)
			s.set_cast_remaining(std::max(0.f, s.cast_remaining() - dt));
	}
	for (auto it = _pveHazards.begin(); it != _pveHazards.end();)
	{
		auto& h = *it;
		uint64 owner = h.event.actor_id();
		bool alive = owner > 0 && owner <= _pveMobs.size() && _pveMobs[owner - 1] &&
					 _pveMobs[owner - 1]->state.hp() > 0 && _pveMobs[owner - 1]->state.engaged();
		if (!alive || now > h.end)
		{
			it = _pveHazards.erase(it);
			continue;
		}
		if (now >= h.next && h.damage > 0)
		{
			float age = float(now - h.start) / 1000 - h.event.duration();
			float yaw = h.event.pos().yaw() + std::max(0.f, age) * h.event.speed();
			for (auto& a : _partyActors)
			{
				if (h.event.target_id() && a.first != h.event.target_id())
					continue;
				float d = Dist(a.second.pos(), h.event.pos());
				if (d > h.event.radius() || d < h.event.inner() ||
					std::abs(a.second.pos().z() - h.event.pos().z()) > 1500)
					continue;
				uint32 shape = h.event.shape();
				if (shape == 12 || shape == 14)
				{
					float angle =
						std::atan2(a.second.pos().y() - h.event.pos().y(), a.second.pos().x() - h.event.pos().x()) *
							180.f / 3.14159265f -
						yaw;
					angle = std::remainder(angle, 360.f);
					if (std::abs(angle) > (shape == 12 ? 12 : 55))
						continue;
				}
				HurtPveActor(a.first, h.damage, owner, shape);
			}
			h.next = now + (h.event.shape() >= 10 ? 800 : 1000);
			if (h.event.shape() == 0 && h.event.life() > 1)
				h.damage *= .25f;
		}
		++it;
	}
	SendPveSnapshot();
}
