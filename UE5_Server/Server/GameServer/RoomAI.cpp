#include "pch.h"
#include "Room.h"
#include "AIConnection.h"
#include "AIWire.h"
#include "Service.h"
#include "Player.h"
#include <cmath>
#undef min
#undef max

namespace
{
	float Distance(const Protocol::PosInfo& A, const Protocol::PosInfo& B)
	{
		return std::hypot(A.x() - B.x(), A.y() - B.y());
	}

	bool Valid(const Protocol::PosInfo& P)
	{
		return std::isfinite(P.x()) && std::isfinite(P.y()) && std::isfinite(P.z()) && std::isfinite(P.yaw()) &&
			   std::abs(P.x()) < 1000000 && std::abs(P.y()) < 1000000 && std::abs(P.z()) < 100000;
	}

	bool SafeAI(const Protocol::PosInfo& P)
	{
		return std::hypot(P.x() - 10400.f, P.y()) < 6200;
	}
}

void Room::InitializeAI(IocpCoreRef Core)
{
	std::weak_ptr<Room> Owner = GetRoomRef();
	_aiService = std::make_shared<ClientService>(
		NetAddress(L"127.0.0.1", 7778), Core,
		[Owner]
		{
			return std::make_shared<AIConnection>(Owner);
		},
		1);
	AIProtocol::TownData Town;
	std::ifstream File(AIWire::DataPath(L"TownAI.pb"), std::ios::binary);
	if (_roomId == 1 && Town.ParseFromIstream(&File))
		for (const auto& N : Town.residents())
		{
			Protocol::NpcEntity Entity;
			Entity.set_id(N.id());
			Entity.set_role(N.role());
			Entity.set_style(N.style());
			Entity.mutable_pos()->CopyFrom(N.home());
			_npcs.push_back(Entity);
		}
}

void Room::AIReady(std::shared_ptr<AIConnection> Peer)
{
	if (_stopping || Peer != _aiPeer)
		return;
	_aiReady = true;
	_aiPending = 0;
	std::cout << "Room " << _roomId << " AIServer handshake ready; AI decisions remote" << std::endl;
}

void Room::AIClosed(std::shared_ptr<AIConnection> Peer)
{
	if (_stopping || Peer != _aiPeer)
		return;
	_aiReady = false;
	_aiPending = 0;
	for (auto& H : _pveHits)
		if (H.projectile)
			H.impactMiss = true;
	for (auto& H : _arenaHits)
		if (H.projectile)
			H.impactMiss = true;
	_aiPeer.reset();
	_aiRetry = GetTickCount64() + 2000;
	std::cout << "AIServer offline; AI movement/decisions paused" << std::endl;
}

void Room::TickAI()
{
	if (!_aiService)
		return;
	uint64 Now = GetTickCount64();
	if (!_aiPeer)
	{
		if (Now < _aiRetry)
			return;
		_aiRetry = Now + 3000;
		_aiPeer = std::static_pointer_cast<AIConnection>(_aiService->CreateSession());
		if (!_aiPeer || !_aiPeer->Connect())
			_aiPeer.reset();
		return;
	}
	if (!_aiReady)
	{
		if (Now >= _aiRetry)
		{
			if (_aiPeer->IsConnected())
				_aiPeer->Disconnect(L"AI handshake timeout");
			else
				_aiPeer.reset();
			_aiRetry = Now + 2000;
		}
		return;
	}
	if (_aiPending)
	{
		if (Now > _aiSent + 1500)
		{
			_aiReady = false;
			_aiPeer->Disconnect(L"AI response timeout");
		}
		return;
	}
	if (!_pveLoaded || _partyActors.empty())
		return;
	for (auto& Pair : _partyActors)
		if (Pair.second.ai() && !_aiPlaced.count(Pair.first))
		{
			int N = PveNode(Pair.second.pos());
			if (N >= 0)
			{
				Pair.second.mutable_pos()->CopyFrom(_pveData.nodes(N).pos());
				Pair.second.mutable_pos()->set_z(Pair.second.pos().z() + 100);
				Pair.second.mutable_pos()->set_object_id(Pair.first);
			}
			_aiPlaced.insert(Pair.first);
		}
	_aiPending = ++_aiFrame;
	_aiSent = Now;
	_aiChunk = 0;
	_aiReply.Clear();
	uint32 Chunk = 0;
	AIProtocol::WorldFrame Frame;
	auto Reset = [&]
	{
		Frame.Clear();
		Frame.set_frame(_aiPending);
		Frame.set_now(Now);
		Frame.set_dt(.1f);
		Frame.set_chunk(Chunk++);
	};
	auto Send = [&]
	{
		auto Buffer = AIWire::Pack(AIWire::FrameId, Frame);
		if (Buffer)
			_aiPeer->Send(Buffer);
		else
			_aiPeer->Disconnect(L"AI input too large");
	};
	Reset();
	for (auto& Ptr : _pveMobs)
	{
		if (!Ptr)
			continue;
		if (Frame.monsters_size() == 64)
		{
			Send();
			Reset();
		}
		auto* Input = Frame.add_monsters();
		Input->mutable_config()->CopyFrom(Ptr->config);
		Input->mutable_state()->CopyFrom(Ptr->state);
		Input->set_ready(Ptr->ready);
		Input->set_step(Ptr->step);
		Input->set_charging(Ptr->chargeAt != 0);
	}
	Send();
	Reset();
	for (const auto& Pair : _partyActors)
	{
		if (Frame.actors_size() == 64)
		{
			Send();
			Reset();
		}
		auto* Input = Frame.add_actors();
		Input->mutable_actor()->CopyFrom(Pair.second);
		Input->set_arena(InArena(Pair.first));
		Input->set_casting(_pveCasts.count(Pair.first) != 0);
		Input->set_can_act(true);
		for (int i = 0; i < 9; ++i)
			Input->add_ready(_pveReady[Pair.first * 16 + i]);
		if (InArena(Pair.first))
			for (int i = 0; i < 2; ++i)
				if (_arena[i].id == Pair.first)
				{
					Input->set_opponent(_arena[1 - i].id);
					Input->set_can_act(_arenaPhase == 3);
					Input->set_casting(_arena[i].casting != 0);
					for (int j = 0; j < 9; ++j)
						Input->set_ready(j, _arena[i].ready[j]);
				}
	}
	Send();
	Reset();
	std::unordered_set<uint64> SentProjectiles;
	auto AddProjectile = [&](uint64 Id, const Protocol::PosInfo& Origin, const Protocol::PosInfo& Target, float Speed,
							 float Radius, uint64 Launched, uint64 Expires, uint32 Travel)
	{
		if (!SentProjectiles.insert(Id).second)
			return;
		if (Frame.projectiles_size() == 64)
		{
			Send();
			Reset();
		}
		auto* P = Frame.add_projectiles();
		P->set_id(Id);
		P->mutable_origin()->CopyFrom(Origin);
		P->mutable_target()->CopyFrom(Target);
		P->set_speed(Speed);
		P->set_radius(Radius);
		P->set_launched(Launched);
		P->set_expires(Expires);
		P->set_travel_ms(Travel);
	};
	for (auto& H : _pveHits)
		if (H.projectile && !H.impactReady && !H.impactMiss && Now < H.expires)
		{
			auto A = _partyActors.find(H.actor);
			if (A == _partyActors.end() || A->second.hp() <= 0 || ActorMapRoom(H.actor) != H.room || InArena(H.actor) ||
				!H.target || H.target > _pveMobs.size() || !_pveMobs[H.target - 1])
			{
				H.impactMiss = true;
				continue;
			}
			const auto& M = *_pveMobs[H.target - 1];
			if (M.state.hp() <= 0 || M.state.generation() != H.generation || MonsterMapRoom(H.target) != H.room)
			{
				H.impactMiss = true;
				continue;
			}
			AddProjectile(H.projectile, H.flight, M.state.pos(), H.speed, H.travelMs ? 30.f : H.arrivalRadius,
						  H.lastFlight, H.expires, H.travelMs);
		}
	for (auto& H : _arenaHits)
		if (H.projectile && !H.impactReady && !H.impactMiss && Now < H.expires)
		{
			auto A = _partyActors.find(H.actor), T = _partyActors.find(H.target);
			if (_arenaPhase != 3 || !InArena(H.actor) || !InArena(H.target) || A == _partyActors.end() ||
				T == _partyActors.end() || A->second.hp() <= 0 || T->second.hp() <= 0)
			{
				H.impactMiss = true;
				continue;
			}
			AddProjectile(H.projectile, H.origin, T->second.pos(), H.speed, 45.f, H.launched, H.expires, H.travelMs);
		}
	Send();
	Reset();
	for (const auto& N : _npcs)
		Frame.add_npcs()->CopyFrom(N);
	Frame.set_final_chunk(true);
	Send();
}

void Room::AIResult(std::shared_ptr<AIConnection> Peer, AIProtocol::DecisionFrame Frame)
{
	if (_stopping || Peer != _aiPeer || !_aiReady || Frame.frame() != _aiPending || !_aiPending)
		return;
	if (Frame.chunk() != _aiChunk++ || Frame.decisions_size() > 64 ||
		_aiReply.decisions_size() + Frame.decisions_size() > 8192)
	{
		Peer->Disconnect(L"Invalid AI result chunks");
		return;
	}
	for (const auto& D : Frame.decisions())
		_aiReply.add_decisions()->CopyFrom(D);
	if (!Frame.final_chunk())
		return;
	uint64 Now = GetTickCount64();
	_aiPending = 0;
	if (Now > _aiSent + 500)
	{
		_aiReply.Clear();
		return;
	}
	std::unordered_set<uint64> Seen[4];
	for (const auto& D : _aiReply.decisions())
	{
		if (D.kind() > 3 || !Seen[D.kind()].insert(D.id()).second || !Valid(D.pos()))
			continue;
		if (D.kind() == 3)
		{
			if (D.action() != AIProtocol::ATTACK && D.action() != AIProtocol::RESET)
				continue;
			auto Resolve = [&](auto& H)
			{
				if (H.projectile == D.id() && !H.impactReady && !H.impactMiss && Now < H.expires)
				{
					H.impactMiss = D.action() == AIProtocol::RESET;
					H.impactReady = !H.impactMiss;
					H.at = Now + H.impactDelay;
				}
			};
			for (auto& H : _pveHits)
				Resolve(H);
			for (auto& H : _arenaHits)
				Resolve(H);
			continue;
		}
		if (D.kind() == 0)
		{
			if (!D.id() || D.id() > _pveMobs.size() || !_pveMobs[D.id() - 1])
				continue;
			auto& M = *_pveMobs[D.id() - 1];
			auto& S = M.state;
			if (S.hp() <= 0 || S.generation() != D.generation() || M.chargeAt)
				continue;
			auto Target = _partyActors.find(D.target());
			bool HasTarget = ActorMapRoom(D.target()) == MonsterMapRoom(D.id()) && Target != _partyActors.end() &&
							 Target->second.hp() > 0 && !InArena(D.target()) && !SafeAI(Target->second.pos());
			S.set_engaged(HasTarget);
			S.set_target(HasTarget ? D.target() : 0);
			if (D.action() == AIProtocol::RESET)
			{
				if (M.config.boss() && !HasTarget)
				{
					S.set_hp(S.max_hp());
					S.mutable_pos()->CopyFrom(M.config.entity().pos());
					S.set_state(0);
					S.set_cast_remaining(0);
					M.ready = 0;
					M.step = 0;
				}
				continue;
			}
			if (Now < M.ready)
				continue;
			if (D.action() == AIProtocol::MOVE && MapRoomForX(D.pos().x()) == static_cast<uint32>(_mapType) &&
				Distance(S.pos(), D.pos()) <= M.config.speed() * .26f + 10 &&
				std::abs(S.pos().z() - D.pos().z()) < 1500)
			{
				S.mutable_pos()->CopyFrom(D.pos());
				S.set_state(1);
			}
			else if (D.action() == AIProtocol::ATTACK && HasTarget)
			{
				float Range = M.config.boss() ? M.config.arena() : M.config.reach() + 25;
				if (Distance(S.pos(), Target->second.pos()) > Range)
					continue;
				if (M.config.boss())
				{
					uint32 Expected = M.config.boss() == 3	? 10 + M.step % 5
									  : M.step % 6 % 2 == 0 ? 1
									  : M.step % 6 == 1		? 2
									  : M.step % 6 == 3		? 3
															: 4;
					if (D.skill() != Expected)
						continue;
					StartPvePattern(D.id() - 1, D.target());
				}
				else
				{
					S.mutable_pos()->set_yaw(D.pos().yaw());
					S.set_state(2);
					M.ready = Now + uint64(std::max(.9f, M.config.cooldown()) * 1000);
					Protocol::S_PVE_EVENT Event;
					Event.set_type(5);
					Event.set_actor_id(S.id());
					Event.set_duration(.6f);
					SendPveEvent(Event);
					PveHazard H;
					H.start = Now;
					H.next = Now + 500;
					H.end = H.next + 100;
					H.damage = M.config.damage();
					H.event.set_actor_id(S.id());
					H.event.set_target_id(D.target());
					H.event.set_radius(M.config.reach() + 25);
					H.event.mutable_pos()->CopyFrom(S.pos());
					_pveHazards.push_back(H);
				}
			}
			else
			{
				S.set_state(0);
				S.set_cast_remaining(0);
			}
		}
		else if (D.kind() == 1)
		{
			auto It = _partyActors.find(D.id());
			if (It == _partyActors.end() || !It->second.ai() || It->second.hp() <= 0)
				continue;
			auto& A = It->second;
			bool Casting = _pveCasts.count(D.id()) != 0;
			for (auto& F : _arena)
				if (F.id == D.id() && F.casting)
					Casting = true;
			if (Casting)
				continue;
			if (MapRoomForX(D.pos().x()) != static_cast<uint32>(_mapType))
				continue;
			if (Distance(A.pos(), D.pos()) > 120 || std::abs(A.pos().z() - D.pos().z()) > 1500)
				continue;
			if (InArena(D.id()))
			{
				if (_arenaPhase != 3)
					continue;
				auto P = D.pos();
				P.set_object_id(D.id());
				ArenaMove(P);
				SetArenaPosition(D.id(), P);
				if (D.action() == AIProtocol::ATTACK &&
					D.target() == (_arena[0].id == D.id() ? _arena[1].id : _arena[0].id))
					ArenaCast(D.id(), D.skill());
			}
			else
			{
				if (std::hypot(D.pos().x() - 13200.f, D.pos().y() - 1100.f) < 2500)
					continue;
				A.mutable_pos()->CopyFrom(D.pos());
				A.mutable_pos()->set_object_id(D.id());
				if (D.action() == AIProtocol::ATTACK && A.leader_id())
				{
					Protocol::C_PVE_REQUEST Request;
					Request.set_action(1);
					Request.set_actor_id(D.id());
					Request.set_target_id(D.target());
					Request.set_skill(D.skill());
					ApplyPveRequest(D.id(), Request, true);
				}
			}
		}
		else if (D.id() > 0 && D.id() <= _npcs.size())
		{
			auto& N = _npcs[D.id() - 1];
			if (Distance(N.pos(), D.pos()) > 60 || std::abs(N.pos().z() - D.pos().z()) > 100)
				continue;
			if (std::hypot(D.pos().x() - 10400.f, D.pos().y()) > 5900 ||
				std::hypot(D.pos().x() - 13200.f, D.pos().y() - 1100.f) < 2500)
				continue;
			N.mutable_pos()->CopyFrom(D.pos());
		}
	}
	if (Frame.frame() % 100 == 0)
		std::cout << "Room " << _roomId << " AI applied frame=" << Frame.frame()
				  << " decisions=" << _aiReply.decisions_size() << " compute_ms=" << Frame.compute_ms()
				  << " roundtrip_ms=" << (Now - _aiSent) << std::endl;
	_aiReply.Clear();
}

void Room::SendNpcState()
{
	if (_npcs.empty())
		return;
	Protocol::S_NPC_STATE Packet;
	Packet.set_sequence(_aiFrame);
	Packet.set_room_id(1);
	for (const auto& N : _npcs)
		Packet.add_npcs()->CopyFrom(N);
	BroadcastMap(1, ServerPacketHandler::MakeSendBuffer(Packet));
}
