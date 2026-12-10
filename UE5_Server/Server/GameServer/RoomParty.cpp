#include "pch.h"
#include "Room.h"
#include "RoomManager.h"
#include "Player.h"
#include "GameSession.h"
#include <cmath>
#include <algorithm>
#include <random>

namespace
{
	bool ValidPosition(const Protocol::PosInfo& p)
	{
		return std::isfinite(p.x()) && std::isfinite(p.y()) && std::isfinite(p.z()) && std::isfinite(p.yaw()) &&
			   std::abs(p.x()) < 1000000.f && std::abs(p.y()) < 1000000.f && std::abs(p.z()) < 100000.f;
	}

	float DistanceSquared(const Protocol::PosInfo& a, const Protocol::PosInfo& b)
	{
		return (a.x() - b.x()) * (a.x() - b.x()) + (a.y() - b.y()) * (a.y() - b.y());
	}
}

void Room::HandleParty(PlayerRef player, Protocol::C_PARTY_REQUEST pkt)
{
	if (pkt.action() == 3 || pkt.action() == 4 || pkt.action() == 11)
		return; // AI input is accepted only from AIServer.
	if (!player || _objects.find(player->objectInfo->object_id()) == _objects.end())
		return;
	const uint64 id = player->objectInfo->object_id();
	auto found = _partyActors.find(id);
	if (pkt.action() == 0)
	{
		if (found == _partyActors.end())
		{
			Protocol::PartyActor human;
			human.set_skin(player->Profession);
			human.set_actor_id(id);
			human.set_owner_id(id);
			human.set_name(player->Nickname);
			human.set_head_scale(player->HeadScale);
			human.set_leg_scale(player->LegScale);
			human.set_torso_scale(player->TorsoScale);
			human.set_hp(1000);
			human.set_max_hp(1000);
			human.set_mp(400);
			human.set_max_mp(400);
			human.mutable_pos()->CopyFrom(*player->posInfo);
			_partyActors[id] = human;
			const char* names[] = {"Apple Mage", "Rabbit Archer", "Banana Warrior", "Tree Rogue"};
			int existing = 0;
			for (const auto& actor : _partyActors)
				if (actor.second.ai())
					++existing;
			static std::mt19937 random(std::random_device{}());
			std::uniform_real_distribution<float> jitter(.15f, .85f);
			for (uint64 i = 0; _roomId == 1 && !_fieldAISpawned && i < 18 && existing + static_cast<int>(i) < 18; ++i)
			{
				Protocol::PartyActor bot = human;
				const uint64 botId = (uint64(1) << 48) + id * 64 + i;
				bot.set_head_scale(1.f);
				bot.set_leg_scale(1.f);
				bot.set_torso_scale(1.f);
				bot.set_actor_id(botId);
				bot.set_ai(true);
				bot.set_skin(static_cast<uint32>(i % 4));
				bot.set_name(std::string(names[i % 4]) + " " + std::to_string(i + 1));
				bot.mutable_pos()->set_object_id(botId);
				bot.mutable_pos()->set_x(-30000.f + (float(i % 6) + jitter(random)) * 10000.f);
				bot.mutable_pos()->set_y(-24000.f + (float(i / 6) + jitter(random)) * 16000.f);
				_partyActors[botId] = bot;
			}
			if (_roomId == 1)
				_fieldAISpawned = true;
		}
		SendPartySnapshot();
		return;
	}
	if (found == _partyActors.end())
		return;
	if (InArena(id) && pkt.action() != 3)
		return;
	if (InArena(pkt.target_id()) || InArena(pkt.actor().actor_id()))
		return;
	auto& self = found->second;
	self.mutable_pos()->CopyFrom(*player->posInfo);
	if (pkt.action() == 1 || pkt.action() == 6)
	{
		uint64 inviter = id, target = pkt.target_id();
		if (pkt.action() == 6)
		{
			auto invite = _partyInvites.find(id);
			if (invite == _partyInvites.end() || invite->second != target)
				return;
			inviter = target;
			target = id;
			_partyInvites.erase(invite);
		}
		auto a = _partyActors.find(inviter), b = _partyActors.find(target);
		if (a == _partyActors.end() || b == _partyActors.end() || inviter == target)
			return;
		auto& leader = a->second;
		auto& member = b->second;
		if (member.leader_id() || (leader.leader_id() && leader.leader_id() != inviter))
			return;
		// Unjoined field AI can be invited by any nearby player.
		if (ActorMapRoom(inviter) != ActorMapRoom(target))
			return;
		if (DistanceSquared(leader.pos(), member.pos()) > 2000.f * 2000.f)
			return;
		int count = 0;
		for (const auto& entry : _partyActors)
			if (entry.second.leader_id() == inviter)
				++count;
		if (count >= 4 || !TryJoinParty(inviter, target, false))
			return;
		if (!member.ai() && pkt.action() == 1)
		{
			_partyInvites[target] = inviter;
		}
		else
		{
			if (!TryJoinParty(inviter, target, true))
				return;
			leader.set_leader_id(inviter);
			member.set_leader_id(inviter);
			if (member.ai())
				member.set_owner_id(inviter);
		}
		SendPartySnapshot();
	}
	else if (pkt.action() == 2)
	{
		const uint64 leader = self.leader_id();
		RemovePartyMembership(id);
		if (leader == id)
			for (auto& entry : _partyActors)
			{
				if (entry.second.leader_id() == leader)
					entry.second.set_leader_id(0);
			}
		else
			self.set_leader_id(0);
		if (leader == id)
			for (const auto& Other : GRoomManager.GetRoomsSnapshot())
				if (Other.get() != this)
					Other->DoAsync(&Room::ForgetPartyMember, id, true);
		SendPartySnapshot();
	}
	else if (pkt.action() == 12)
	{
		if (self.leader_id() != id || !KickPartyMembership(id, pkt.target_id()))
			return;
		for (const auto& Other : GRoomManager.GetRoomsSnapshot())
			Other->DoAsync(&Room::ForgetPartyMember, pkt.target_id(), false);
	}
	else if (pkt.action() == 7)
	{
		_partyInvites.erase(id);
		SendPartySnapshot();
	}
	else if (pkt.action() == 8)
	{
		const uint64 now = GetTickCount64();
		if (!self.leader_id() || self.hp() <= 0 || !ValidPosition(pkt.target()) || _portalRequestTimes[id] > now)
			return;
		// Whitelist the two boss routes and the temple return route.
		const auto& p = pkt.target();
		const bool toBoss =
			std::abs(p.x() - 21600.f) < 1600.f && std::abs(p.y() - 11000.f) < 1600.f && p.z() >= 0 && p.z() < 3000;
		const bool toTemple =
			std::abs(p.x() - 100500.f) < 800.f && std::abs(p.y()) < 800.f && p.z() >= 0 && p.z() < 500.f;
		const bool toSanctum =
			std::abs(p.x() - 145800.f) < 800.f && std::abs(p.y()) < 800.f && p.z() >= 0 && p.z() < 500.f;
		const bool toAltar =
			std::abs(p.x() - 108400.f) < 800.f && std::abs(p.y()) < 800.f && p.z() >= 1000 && p.z() < 1800.f;
		const bool toMini =
			std::abs(p.x() + 3282.f) < 800.f && std::abs(p.y() - 3200.f) < 800.f && p.z() >= 0 && p.z() < 3000.f;
		const bool toTown =
			std::abs(p.x() - 10400.f) < 800.f && std::abs(p.y() + 5750.f) < 800.f && p.z() >= 0 && p.z() < 3000.f;
		if (!toBoss && !toTemple && !toSanctum && !toAltar && !toMini && !toTown)
			return;
		const bool atMini = std::abs(self.pos().x() + 6400.f) < 5000.f && std::abs(self.pos().y() - 1400.f) < 5000.f;
		const bool atBoss = std::abs(self.pos().x() - 25500.f) < 5000.f && std::abs(self.pos().y() - 11000.f) < 5000.f;
		const bool atTemple =
			std::abs(self.pos().x() - 100450.f) < 1500.f && std::abs(self.pos().y() - 1250.f) < 1500.f;
		const bool atAltar = std::abs(self.pos().x() - 109500.f) < 2200.f && std::abs(self.pos().y()) < 2000.f;
		const bool atSanctum =
			self.pos().x() > 144500.f && self.pos().x() < 155500.f && std::abs(self.pos().y()) < 5500.f;
		const bool atTownPortal =
			std::abs(self.pos().x() - 11900.f) < 1600.f && std::abs(self.pos().y() + 1350.f) < 1600.f;
		const bool atSource = toMini	  ? atTownPortal
							  : toTown	  ? atSanctum
							  : toSanctum ? atAltar
							  : toAltar	  ? atSanctum
							  : toTemple  ? atBoss
										  : (atMini || atTemple);
		if (!atSource && DistanceSquared(self.pos(), p) > 1200.f * 1200.f)
			return;
		_portalRequestTimes[id] = now + 3000;
		const uint64 serial = NextPortalSerial();
		_answeredPortals[id] = serial; // Never replay an older offer after initiating a later journey.
		for (const auto& DestinationRoom : GRoomManager.GetRoomsSnapshot())
			DestinationRoom->DoAsync(&Room::DeliverPortalFollow, id, self.leader_id(), serial, now + 30000, p,
									 ResolveBossGroupKey(id));
		SendPartySnapshot();
	}
	else if (pkt.action() == 9 || pkt.action() == 10)
	{
		auto invite = _portalInvites.find(id);
		if (invite == _portalInvites.end() || invite->second.serial != pkt.target_id())
			return;
		const PortalInvite accepted = invite->second;
		_portalInvites.erase(invite);
		_answeredPortals[id] = accepted.serial;
		if (pkt.action() == 9 && accepted.expires >= GetTickCount64() && self.hp() > 0 &&
			self.leader_id() == accepted.leader && ResolveBossGroupKey(id) == accepted.partyKey)
		{
			player->posInfo->CopyFrom(accepted.destination);
			player->posInfo->set_object_id(id);
			UpdateMapRoom(player);
			auto& transfer = _portalTransfers[id];
			transfer.set_actor_id(id);
			transfer.set_serial(accepted.serial);
			transfer.mutable_destination()->CopyFrom(*player->posInfo);
			Protocol::S_MOVE move;
			move.mutable_info()->CopyFrom(*player->posInfo);
			BroadcastVisible(ServerPacketHandler::MakeSendBuffer(move), id, id);
		}
		SendPartySnapshot();
	}
	else if (pkt.action() == 3)
	{
		auto bot = _partyActors.find(pkt.actor().actor_id());
		if (bot == _partyActors.end() || !bot->second.ai() || bot->second.owner_id() != id ||
			!ValidPosition(pkt.actor().pos()))
			return;
		const auto& botPosition = pkt.actor().pos();
		const bool inField = std::abs(botPosition.x()) <= 35000.f && std::abs(botPosition.y()) <= 27000.f;
		const bool inTemple = botPosition.x() >= 99500.f && botPosition.x() <= 111800.f &&
							  std::abs(botPosition.y()) <= 2900.f && botPosition.z() >= -300.f &&
							  botPosition.z() <= 4000.f;
		const bool inSanctum = botPosition.x() >= 144500.f && botPosition.x() <= 155500.f &&
							   std::abs(botPosition.y()) <= 5500.f && botPosition.z() >= -300.f &&
							   botPosition.z() <= 4000.f;
		if (!inField && !inTemple && !inSanctum)
			return;
		if (bot->second.leader_id() && DistanceSquared(self.pos(), pkt.actor().pos()) > 2500.f * 2500.f)
			return;
		Protocol::PosInfo safePosition = pkt.actor().pos();
		safePosition.set_object_id(bot->first);
		ArenaMove(safePosition);
		bot->second.mutable_pos()->CopyFrom(safePosition);
		bot->second.mutable_pos()->set_object_id(bot->first);
		if (!_pveLoaded && std::isfinite(pkt.actor().hp()))
			bot->second.set_hp(std::clamp(pkt.actor().hp(), 0.f, bot->second.max_hp()));
		// Mana is charged on the server and regenerated by the room tick.
	}
	else if (pkt.action() == 5)
	{
		if (pkt.actor().skin() < 4)
			self.set_skin(pkt.actor().skin());
		if (!_pveLoaded && std::isfinite(pkt.actor().hp()))
			self.set_hp(std::clamp(pkt.actor().hp(), 0.f, self.max_hp()));
		if (!_pveLoaded && std::isfinite(pkt.actor().mp()))
			self.set_mp(std::clamp(pkt.actor().mp(), 0.f, self.max_mp()));
	}
	else if (pkt.action() == 11)
	{
		auto bot = _partyActors.find(pkt.actor().actor_id());
		auto casting = _partyCasting.find(pkt.actor().actor_id());
		if (bot == _partyActors.end() || !bot->second.ai() || bot->second.owner_id() != id ||
			casting == _partyCasting.end())
			return;
		const uint32 slot = casting->second.first;
		const bool cancellable = GetTickCount64() <= casting->second.second + 3500;
		_partyCasting.erase(casting);
		if (!cancellable)
			return;
		bot->second.set_mp((std::min)(bot->second.max_mp(), bot->second.mp() + 12.f + (slot - 1) * 6.f));
		_partyCooldowns.erase(bot->first * 16 + slot);
		_partyCooldowns.erase(bot->first * 16);
		Protocol::S_PARTY_CAST cancel;
		cancel.set_actor_id(bot->first);
		cancel.set_skill(0);
		cancel.set_room_id(ActorMapRoom(id));
		BroadcastVisible(ServerPacketHandler::MakeSendBuffer(cancel), cancel.actor_id());
		SendPartySnapshot();
	}
	else if (pkt.action() == 4)
	{
		if (_pveSubscribers.count(id))
			return;
		auto bot = _partyActors.find(pkt.actor().actor_id());
		if (bot == _partyActors.end() || !bot->second.ai() || bot->second.owner_id() != id ||
			!bot->second.leader_id() || bot->second.hp() <= 0)
			return;
		const uint32 slot = pkt.skill();
		if (slot < 1 || slot > 8 || !ValidPosition(pkt.target()) ||
			DistanceSquared(bot->second.pos(), pkt.target()) > 1600.f * 1600.f)
			return;
		if (DistanceSquared(self.pos(), bot->second.pos()) > 1400.f * 1400.f)
			return;
		const uint64 key = bot->first * 16 + slot, now = GetTickCount64();
		if (_partyCooldowns[key] > now || _partyCooldowns[bot->first * 16] > now)
			return;
		const float cost = 12.f + (slot - 1) * 6.f;
		if (bot->second.mp() < cost)
			return;
		bot->second.set_mp(bot->second.mp() - cost);
		const uint64 cooldowns[] = {2000, 4000, 5000, 6000, 3000, 7000, 9000, 14000};
		_partyCooldowns[key] = now + cooldowns[slot - 1];
		_partyCooldowns[bot->first * 16] = now + (slot >= 7 ? 3500 : 2500);
		if (slot >= 7)
			_partyCasting[bot->first] = {slot, now};
		Protocol::S_PARTY_CAST cast;
		cast.set_actor_id(bot->first);
		cast.set_skill(slot);
		cast.mutable_target()->CopyFrom(pkt.target());
		cast.set_room_id(ActorMapRoom(id));
		BroadcastVisible(ServerPacketHandler::MakeSendBuffer(cast), cast.actor_id());
	}
}

void Room::SendPartySnapshot()
{
	for (auto& Entry : _partyActors)
	{
		if (!Entry.second.ai())
			if (auto Real = _objects.find(Entry.first); Real != _objects.end())
				Entry.second.mutable_pos()->CopyFrom(*Real->second->posInfo);
		PublishPartyState(Entry.second);
	}
	for (const auto& object : _objects)
	{
		auto player = dynamic_pointer_cast<Player>(object.second);
		auto session = player ? player->session.lock() : nullptr;
		if (!session || ActorMapRoom(object.first) != _roomId)
			continue;
		Protocol::S_PARTY_SNAPSHOT packet;
		packet.set_room_id(ActorMapRoom(object.first));
		for (auto& entry : _partyActors)
		{
			if (!entry.second.ai())
			{
				auto real = _objects.find(entry.first);
				if (real != _objects.end())
					entry.second.mutable_pos()->CopyFrom(*real->second->posInfo);
			}
			if (ActorMapRoom(entry.first) == packet.room_id() && IsActorVisible(object.first, entry.first))
				packet.add_actors()->CopyFrom(entry.second);
		}
		for (const auto& Member : GetPartyRoster(object.first))
			packet.add_party_members()->CopyFrom(Member);
		auto invite = _partyInvites.find(object.first);
		if (invite != _partyInvites.end())
			packet.set_pending_inviter(invite->second);
		auto portal = _portalInvites.find(object.first);
		if (portal != _portalInvites.end() && portal->second.expires >= GetTickCount64())
		{
			packet.set_portal_invite(portal->second.serial);
			packet.set_portal_sender(portal->second.sender);
		}
		for (const auto& transfer : _portalTransfers)
			if (transfer.first == object.first ||
				(ActorMapRoom(transfer.first) == packet.room_id() && IsActorVisible(object.first, transfer.first)))
				packet.add_portal_transfers()->CopyFrom(transfer.second);
		session->Send(ServerPacketHandler::MakeSendBuffer(packet));
	}
}

void Room::TickParty()
{
	const uint64 now = GetTickCount64();
	for (auto It = _portalOffers.begin(); It != _portalOffers.end();)
		if (It->second.expires < now)
			It = _portalOffers.erase(It);
		else
			++It;
	for (auto it = _partyCasting.begin(); it != _partyCasting.end();)
		if (now > it->second.second + 3500)
			it = _partyCasting.erase(it);
		else
			++it;
	if (now < _nextPartySnapshot)
		return;
	const float dt = _nextPartySnapshot ? .2f : 0.f;
	_nextPartySnapshot = now + 200;
	for (auto& entry : _partyActors)
		if (!_pveLoaded && entry.second.ai() && entry.second.hp() > 0 && !InArena(entry.first))
			entry.second.set_mp((std::min)(entry.second.max_mp(), entry.second.mp() + 18.f * dt));
	if (!_partyActors.empty())
	{
		SendPartySnapshot();
		SendNpcState();
	}
}

void Room::RemovePartyPlayer(uint64 id)
{
	RemovePartyMembership(id);
	_answeredPortals.erase(id);
	_portalTransfers.erase(id);
	_portalRequestTimes.erase(id);
	for (auto it = _portalInvites.begin(); it != _portalInvites.end();)
		if (it->first == id || it->second.sender == id)
			it = _portalInvites.erase(it);
		else
			++it;
	uint64 replacement = 0;
	for (const auto& entry : _partyActors)
		if (!entry.second.ai() && entry.first != id)
		{
			replacement = entry.first;
			break;
		}
	for (auto it = _partyActors.begin(); it != _partyActors.end();)
	{
		if (it->second.leader_id() == id)
			it->second.set_leader_id(0);
		if (it->second.owner_id() == id)
		{
			if (it->second.ai())
			{
				it->second.set_owner_id(replacement);
				++it;
			}
			else
			{
				for (uint64 slot = 0; slot <= 8; ++slot)
					_partyCooldowns.erase(it->first * 16 + slot);
				_partyCasting.erase(it->first);
				it = _partyActors.erase(it);
			}
		}
		else
			++it;
	}
	for (auto it = _partyInvites.begin(); it != _partyInvites.end();)
		if (it->first == id || it->second == id)
			it = _partyInvites.erase(it);
		else
			++it;
	SendPartySnapshot();
}
