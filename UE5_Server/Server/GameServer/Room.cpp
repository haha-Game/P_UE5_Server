#include "pch.h"

#include "Room.h"
#include "RoomManager.h"
#include "AIConnection.h"

#include "Player.h"

#include "GameSession.h"

#include "Monster.h"

#include "ObjectUtils.h"
#include <cmath>
#include <algorithm>
#include <mutex>

uint64 NextPortalSerial()
{
	static std::atomic<uint64> Serial{0};
	return ++Serial;
}

namespace
{
	// Only party IDs cross rooms. Actor/combat state remains exclusively owned by each Room queue.
	struct PartyDirectory
	{
		std::mutex Lock;
		std::unordered_map<uint64, std::unordered_set<uint64>> Members;
		std::unordered_map<uint64, uint64> Keys;
		uint64 NextKey = 1;
		std::unordered_map<uint64, Protocol::PartyActor> States;
	};

	PartyDirectory& Parties()
	{
		static PartyDirectory Directory;
		return Directory;
	}
}

bool TryJoinParty(uint64 Leader, uint64 Member, bool Commit)
{
	auto& Directory = Parties();
	std::lock_guard<std::mutex> Guard(Directory.Lock);
	auto It = Directory.Members.find(Leader);
	auto Members = It == Directory.Members.end() ? std::unordered_set<uint64>{} : It->second;
	Members.insert(Leader);
	Members.insert(Member);
	if (Members.size() > 4)
		return false;
	if (Commit)
	{
		if (!Directory.Members.count(Leader))
			Directory.Keys[Leader] = Directory.NextKey++;
		Directory.Members[Leader] = std::move(Members);
	}
	return true;
}

bool HasPartyMembership(uint64 Leader, uint64 Id)
{
	auto& Directory = Parties();
	std::lock_guard<std::mutex> Guard(Directory.Lock);
	auto It = Directory.Members.find(Leader);
	return It != Directory.Members.end() && It->second.count(Id) != 0;
}

bool KickPartyMembership(uint64 InLeader, uint64 InMember)
{
	auto& Directory = Parties();
	std::lock_guard<std::mutex> Guard(Directory.Lock);
	auto Group = Directory.Members.find(InLeader);
	if (InLeader == InMember || Group == Directory.Members.end() || !Group->second.count(InLeader) ||
		!Group->second.erase(InMember))
		return false;
	Directory.States.erase(InMember);
	return true;
}

void RemovePartyMembership(uint64 Id)
{
	auto& Directory = Parties();
	std::lock_guard<std::mutex> Guard(Directory.Lock);
	Directory.States.erase(Id);
	Directory.Members.erase(Id);
	Directory.Keys.erase(Id);
	for (auto& Entry : Directory.Members)
		Entry.second.erase(Id);
}

uint64 ResolveBossGroupKey(uint64 Id)
{
	auto& Directory = Parties();
	std::lock_guard<std::mutex> Guard(Directory.Lock);
	for (const auto& Entry : Directory.Members)
		if (Entry.second.count(Id))
			return Directory.Keys.at(Entry.first);
	return (uint64(1) << 63) | Id; // Solo namespace cannot collide with party generations.
}

Room::Room(uint32 InRoomId, EMapRoom InMap, uint64 InInstanceKey)
	: _roomId(InRoomId), _mapType(InMap), _instanceKey(InInstanceKey), _createdAt(GetTickCount64())
{
	for (int i = 0; i < RegionGrid::Count; ++i)
		Regions[i] = std::make_shared<RegionQueue>(i);
	const char* Names[] = {reinterpret_cast<const char*>(u8"사막 필드"), reinterpret_cast<const char*>(u8"태양의 신전"),
						   reinterpret_cast<const char*>(u8"최종 보스방")};
	_mapRooms.emplace(_roomId, MapRoom{_mapType, Names[static_cast<uint32>(_mapType) - 1], {}, {}});
}

Room::~Room()
{
	if (_instanceKey)
		std::cout << "INSTANCE destroyed id=" << _roomId << std::endl;
}

bool Room::EnterRoom(ObjectRef object, bool randPos)
{
	if (!object)
		return false;
	if (auto P = dynamic_pointer_cast<Player>(object))
	{
		auto S = P->session.lock();
		if (!S || !S->IsConnected() || S->player.load() != P)
			return false;
	}
	if (!AddObject(object))
		return false;
	if (randPos)
	{
		object->posInfo->set_x(10400.f + Utils::GetRandom(-90.f, 90.f));
		object->posInfo->set_y(-5750);
		object->posInfo->set_z(888);
		object->posInfo->set_yaw(90);
	}
	if (auto Player = dynamic_pointer_cast<class Player>(object))
	{
		Protocol::S_ENTER_GAME Packet;
		Packet.set_success(true);
		Packet.mutable_player()->CopyFrom(*object->objectInfo);
		if (auto Session = Player->session.lock())
			Session->Send(ServerPacketHandler::MakeSendBuffer(Packet));
		UpdateMapRoom(Player);
	}
	return true;
}

bool Room::LeaveRoom(ObjectRef object)
{
	if (!object)
		return false;
	const uint64 Id = object->objectInfo->object_id();
	const uint32 Previous = ActorMapRoom(Id);
	LeaveArena(Id);
	LeaveMapRoom(Id);
	const bool Success = RemoveObject(Id);
	RemovePartyPlayer(Id);
	for (const auto& Other : GRoomManager.GetRoomsSnapshot())
		if (Other.get() != this)
			Other->DoAsync(&Room::ForgetPartyMember, Id, true);

	if (auto Player = dynamic_pointer_cast<class Player>(object))
		if (auto Session = Player->session.lock())
		{
			Protocol::S_LEAVE_GAME Packet;
			Session->Send(ServerPacketHandler::MakeSendBuffer(Packet));
		}
	return Success;
}

bool Room::HandleEnterPlayer(PlayerRef player)

{

	return EnterRoom(player, true);
}

bool Room::HandleLeavePlayer(PlayerRef player)

{

	return LeaveRoom(player);
}

void Room::HandleMove(Protocol::C_MOVE pkt)

{

	const auto& p = pkt.info();
	if (!std::isfinite(p.x()) || !std::isfinite(p.y()) || !std::isfinite(p.z()) || !std::isfinite(p.yaw()) ||
		std::abs(p.x()) > 1000000 || std::abs(p.y()) > 1000000 || std::abs(p.z()) > 100000)
		return;
	const uint64 objectId = pkt.info().object_id();

	if (_objects.find(objectId) == _objects.end())

		return;

	// 적용

	PlayerRef player = dynamic_pointer_cast<Player>(_objects[objectId]);

	if (!player)
		return;
	Protocol::PosInfo position = pkt.info();
	ArenaMove(position);
	player->posInfo->CopyFrom(position);
	UpdateMapRoom(player);
	pkt.mutable_info()->CopyFrom(position);

	// 이동 사실을 알린다 (본인 포함? 빼고?)

	{

		Protocol::S_MOVE movePkt;

		{

			Protocol::PosInfo* info = movePkt.mutable_info();

			info->CopyFrom(pkt.info());
		}

		SendBufferRef sendBuffer = ServerPacketHandler::MakeSendBuffer(movePkt);

		BroadcastVisible(sendBuffer, objectId);
	}
}

void Room::UpdateTick()

{
	if (_stopping || RetireIfEmpty())
		return;
	RefreshAoi();

	TickArena();
	TickPve();
	TickParty();

	TickAI();
	for (const auto& Entry : _objects)
		if (auto Player = dynamic_pointer_cast<class Player>(Entry.second))
			UpdateMapRoom(Player);

	DoTimer(100, &Room::UpdateTick);
}

RoomRef Room::GetRoomRef()

{

	return static_pointer_cast<Room>(shared_from_this());
}

bool Room::AddObject(ObjectRef object)

{

	// 있다면 문제가 있다.

	if (_objects.find(object->objectInfo->object_id()) != _objects.end())

		return false;

	_objects.insert(make_pair(object->objectInfo->object_id(), object));

	object->room.store(GetRoomRef());
	_everHadHuman = true;

	return true;
}

bool Room::RemoveObject(uint64 objectId)

{

	// 없다면 문제가 있다.

	if (_objects.find(objectId) == _objects.end())

		return false;

	ObjectRef object = _objects[objectId];

	PlayerRef player = dynamic_pointer_cast<Player>(object);

	if (player)

		player->room.store(weak_ptr<Room>());

	_objects.erase(objectId);

	return true;
}

void Room::Broadcast(SendBufferRef sendBuffer, uint64 exceptId)

{

	for (auto& item : _objects)

	{

		PlayerRef player = dynamic_pointer_cast<Player>(item.second);

		if (player == nullptr)

			continue;

		if (player->objectInfo->object_id() == exceptId)

			continue;

		if (GameSessionRef session = player->session.lock())

			session->Send(sendBuffer);
	}
}

void Room::LeaveMapRoom(uint64 InId)
{
	RemoveAoiPlayer(InId);
	auto Previous = _playerMapRooms.find(InId);
	if (Previous != _playerMapRooms.end())
	{
		const uint32 PreviousRoom = Previous->second;
		_mapRooms.at(PreviousRoom).Members.erase(InId);
		_playerMapRooms.erase(Previous);
		// Removing membership first prevents duplicate notices and excludes the departing player.
		auto Object = _objects.find(InId);
		if (Object != _objects.end())
		{
			if (auto DepartingPlayer = dynamic_pointer_cast<Player>(Object->second))
			{
				Protocol::S_CHAT Notice;
				Notice.set_room_id(PreviousRoom);
				Notice.set_nickname("[System]");
				Notice.set_msg(DepartingPlayer->Nickname + reinterpret_cast<const char*>(u8"님이 퇴장했습니다."));
				BroadcastMap(PreviousRoom, ServerPacketHandler::MakeSendBuffer(Notice), InId);
			}
		}
	}
	_chatTimes.erase(InId);
}

uint32 Room::ActorMapRoom(uint64 InId) const
{
	auto Human = _objects.find(InId);
	if (Human != _objects.end())
		return MapRoomForX(Human->second->posInfo->x()) == static_cast<uint32>(_mapType) ? _roomId : 0;
	auto AI = _partyActors.find(InId);
	return AI != _partyActors.end() && MapRoomForX(AI->second.pos().x()) == static_cast<uint32>(_mapType) ? _roomId : 0;
}

uint32 Room::MonsterMapRoom(uint64 InId) const
{
	return InId && InId <= _pveMobs.size() && _pveMobs[InId - 1] ? _roomId : 0;
}

void Room::BroadcastMap(uint32 InRoom, SendBufferRef InBuffer, uint64 InExcept)
{
	auto Found = _mapRooms.find(InRoom);
	if (Found == _mapRooms.end())
		return;
	for (uint64 Id : Found->second.Members)
	{
		if (Id == InExcept || ActorMapRoom(Id) != InRoom)
			continue;
		auto It = _objects.find(Id);
		if (It == _objects.end())
			continue;
		if (auto Player = dynamic_pointer_cast<class Player>(It->second))
			if (auto Session = Player->session.lock())
				Session->Send(InBuffer);
	}
}

void Room::SendMapBaseline(PlayerRef InPlayer)
{
	RefreshAoi();
	const uint64 Id = InPlayer->objectInfo->object_id();
	if (_pveSubscribers.count(Id))
		SendPveSnapshot(Id);
}

void Room::UpdateMapRoom(PlayerRef InPlayer)
{
	if (!InPlayer)
		return;
	const uint64 Id = InPlayer->objectInfo->object_id();
	if (!_objects.count(Id) || _objects.at(Id) != InPlayer)
		return;
	if (MapRoomForX(InPlayer->posInfo->x()) != static_cast<uint32>(_mapType))
	{
		if (_transferQueued.insert(Id).second)
			DoAsync(&Room::TransferActor, Id);
		return;
	}
	if (_playerMapRooms.count(Id))
		return;
	_playerMapRooms[Id] = _roomId;
	_mapRooms.at(_roomId).Members.insert(Id);
	Protocol::S_ROOM_STATE State;
	State.set_room_id(_roomId);
	State.set_room_name(_mapRooms.at(_roomId).Name);
	if (auto Session = InPlayer->session.lock())
		Session->Send(ServerPacketHandler::MakeSendBuffer(State));
	SendMapBaseline(InPlayer);

	// Announce a real room entry once, independently of AOI visibility changes.
	Protocol::S_CHAT Notice;
	Notice.set_room_id(_roomId);
	Notice.set_nickname("[System]");
	Notice.set_msg(InPlayer->Nickname + reinterpret_cast<const char*>(u8"님이 입장했습니다."));
	BroadcastMap(_roomId, ServerPacketHandler::MakeSendBuffer(Notice));
}

void Room::HandleChat(PlayerRef InPlayer, Protocol::C_CHAT InPacket)
{
	if (!InPlayer)
		return;
	const uint64 Id = InPlayer->objectInfo->object_id();
	if (_objects.find(Id) == _objects.end() || _objects.at(Id) != InPlayer)
		return;
	for (const auto& Entry : _objects)
		if (auto Member = dynamic_pointer_cast<Player>(Entry.second))
			UpdateMapRoom(Member);
	if (!_playerMapRooms.count(Id))
		return;
	const uint32 RoomId = _playerMapRooms.at(Id);
	if (InPacket.room_id() != RoomId)
		return; // Discard stale input submitted during a portal transition.
	const std::string& Message = InPacket.msg();
	if (Message.empty() || Message.size() > 600)
		return;
	bool Content = false;
	// Strict UTF-8, no controls/newlines, at most 200 Unicode code points.
	size_t Count = 0;
	for (size_t i = 0; i < Message.size();)
	{
		const unsigned char First = Message[i];
		uint32 Code = 0;
		size_t Length = 0;
		if (First < 0x80)
		{
			Code = First;
			Length = 1;
		}
		else if (First >= 0xC2 && First <= 0xDF)
		{
			Code = First & 31;
			Length = 2;
		}
		else if (First >= 0xE0 && First <= 0xEF)
		{
			Code = First & 15;
			Length = 3;
		}
		else if (First >= 0xF0 && First <= 0xF4)
		{
			Code = First & 7;
			Length = 4;
		}
		else
			return;
		if (i + Length > Message.size())
			return;
		for (size_t j = 1; j < Length; ++j)
		{
			unsigned char C = Message[i + j];
			if ((C & 0xC0) != 0x80)
				return;
			Code = (Code << 6) | (C & 63);
		}
		if ((Length == 2 && Code < 0x80) || (Length == 3 && Code < 0x800) || (Length == 4 && Code < 0x10000) ||
			Code > 0x10FFFF || (Code >= 0xD800 && Code <= 0xDFFF) || Code < 32 || (Code >= 127 && Code <= 159) ||
			Code == 0x2028 || Code == 0x2029)
			return;
		if (++Count > 200)
			return;
		if (Code != 32 && Code != 0x3000)
			Content = true;
		i += Length;
	}
	if (!Content)
		return;
	const uint64 Now = GetTickCount64();
	auto Last = _chatTimes.find(Id);
	if (Last != _chatTimes.end() && Now - Last->second < 500)
		return;
	_chatTimes[Id] = Now;
	Protocol::S_CHAT Packet;
	Packet.set_playerid(Id);
	Packet.set_msg(Message);
	Packet.set_room_id(RoomId);
	Packet.set_nickname(InPlayer->Nickname);
	auto Buffer = ServerPacketHandler::MakeSendBuffer(Packet);
	for (uint64 Member : _mapRooms.at(RoomId).Members)
	{
		auto It = _objects.find(Member);
		if (It == _objects.end())
			continue;
		auto Player = dynamic_pointer_cast<class Player>(It->second);
		if (Player)
			if (auto Session = Player->session.lock())
				Session->Send(Buffer);
	}
}

// Packet jobs follow ownership even when received against the previous room.
void Room::PostPlayer(PlayerRef InPlayer, PlayerAction InAction)
{
	if (!InPlayer)
		return;
	const uint64 Sequence = ++InPlayer->RequestSerial;
	DoAsync(&Room::DispatchPlayer, InPlayer, Sequence, std::move(InAction));
}

void Room::DispatchPlayer(PlayerRef InPlayer, uint64 Sequence, PlayerAction InAction)
{
	if (!InPlayer)
		return;
	const uint64 Id = InPlayer->objectInfo->object_id();
	auto Owner = InPlayer->room.load().lock();
	if (Owner && Owner.get() != this)
	{
		Owner->DoAsync(&Room::DispatchPlayer, InPlayer, Sequence, std::move(InAction));
		return;
	}
	auto Moving = _departing.find(Id);
	if (Moving != _departing.end())
	{
		if (auto Next = Moving->second.lock())
			Next->DoAsync(&Room::DispatchPlayer, InPlayer, Sequence, std::move(InAction));
		return;
	}
	if (!_objects.count(Id) || _objects.at(Id) != InPlayer || Sequence < InPlayer->NextAction)
		return;
	InPlayer->PendingActions.emplace(Sequence, std::move(InAction));
	DrainPlayerActions(InPlayer);
}

void Room::DrainPlayerActions(PlayerRef InPlayer)
{
	const uint64 Id = InPlayer->objectInfo->object_id();
	if (InPlayer->RegionActionInFlight || !_objects.count(Id) || _transferQueued.count(Id))
		return;
	auto Next = InPlayer->PendingActions.find(InPlayer->NextAction);
	if (Next == InPlayer->PendingActions.end())
		return;
	const int Region =
		_mapType == EMapRoom::DesertField ? RegionGrid::Index(InPlayer->posInfo->x(), InPlayer->posInfo->y()) : 0;
	// Only one outstanding region command per actor. The next command is routed
	// after this one's Room commit, so a boundary-crossing move is an ordered barrier.
	InPlayer->RegionActionInFlight = true;
	const uint64 Sequence = InPlayer->NextAction;
	auto Action = std::move(Next->second);
	InPlayer->PendingActions.erase(Next);
	// The Room execution token accompanies the region job. All callbacks/timers
	// continue through the same serial mailbox, so no Room writer runs alongside it.
	auto Self = GetRoomRef();
	PushRegion(std::make_shared<Job>(CallbackType(
				   [Self, InPlayer, Sequence, Region, Action = std::move(Action)]() mutable
				   {
					   Self->CommitRegionAction(InPlayer, Sequence, Region, std::move(Action));
				   })),
			   Region);
}

void Room::CommitRegionAction(PlayerRef InPlayer, uint64 Sequence, int Region, PlayerAction Action)
{
	ASSERT_CRASH(LCurrentJobQueue == this);
	++RegionWorkers::Get().PlayerCommands;
	const uint64 Id = InPlayer->objectInfo->object_id();
	InPlayer->RegionActionInFlight = false;
	if (!_objects.count(Id) || _objects.at(Id) != InPlayer || InPlayer->NextAction != Sequence)
		return;
	if (InPlayer->ProcessingRegion != Region)
	{
		if (InPlayer->ProcessingRegion >= 0)
		{
			++InPlayer->RegionTransitions;
			++RegionWorkers::Get().BoundaryHandoffs;
		}
		InPlayer->ProcessingRegion = Region;
	}
	++InPlayer->NextAction;
	Action(*this, InPlayer);
	DrainPlayerActions(InPlayer);
}

struct Room::TransferState
{
	PlayerRef Human;
	Protocol::PartyActor Actor;
	bool HasActor = false, Subscribed = false;
	uint64 Id = 0, Ready[9] = {}, Respawn = 0, ChatTime = 0, RequestTime = 0, AnsweredPortal = 0;
	PortalInvite Invite{};
	Protocol::PartyPortalTransfer Portal;
	std::weak_ptr<Room> Source;
};

void Room::TransferActor(uint64 Id)
{
	_transferQueued.erase(Id);
	Protocol::PosInfo Position;
	PlayerRef Human;
	auto Object = _objects.find(Id);
	if (Object != _objects.end())
	{
		Human = dynamic_pointer_cast<Player>(Object->second);
		Position = *Object->second->posInfo;
	}
	else if (auto Actor = _partyActors.find(Id); Actor != _partyActors.end())
		Position = Actor->second.pos();
	else
		return;
	auto Destination =
		GRoomManager.AcquireDestination(static_cast<EMapRoom>(MapRoomForX(Position.x())), ResolveBossGroupKey(Id));
	if (!Destination)
		return;
	if (Human && Human->RegionActionInFlight)
	{
		GRoomManager.CompleteArrival(Destination->GetId());
		_transferQueued.insert(Id);
		DoTimer(1, &Room::TransferActor, Id);
		return;
	}
	if (Destination.get() == this || InArena(Id))
	{
		GRoomManager.CompleteArrival(Destination->GetId());
		return;
	}
	auto State = std::make_shared<TransferState>();
	State->Id = Id;
	State->Human = Human;
	State->Source = GetRoomRef();
	if (auto It = _partyActors.find(Id); It != _partyActors.end())
	{
		State->Actor = It->second;
		State->Actor.mutable_pos()->CopyFrom(Position);
		State->HasActor = true;
		_partyActors.erase(It);
	}
	State->Subscribed = _pveSubscribers.erase(Id) != 0;
	for (uint64 Slot = 0; Slot < 9; ++Slot)
	{
		auto Key = Id * 16 + Slot;
		State->Ready[Slot] = _pveReady[Key];
		_pveReady.erase(Key);
		_partyCooldowns.erase(Key);
	}
	if (auto It = _pveRespawn.find(Id); It != _pveRespawn.end())
	{
		State->Respawn = It->second;
		_pveRespawn.erase(It);
	}
	State->AnsweredPortal = _answeredPortals[Id];
	_answeredPortals.erase(Id);
	State->ChatTime = _chatTimes[Id];
	State->RequestTime = _portalRequestTimes[Id];
	if (auto It = _portalInvites.find(Id); It != _portalInvites.end())
	{
		State->Invite = It->second;
		_portalInvites.erase(It);
	}
	if (auto It = _portalTransfers.find(Id); It != _portalTransfers.end())
	{
		State->Portal = It->second;
		_portalTransfers.erase(It);
	}
	_pveCasts.erase(Id);
	_partyCasting.erase(Id);
	_aiPlaced.erase(Id);
	_partyInvites.erase(Id);
	_portalRequestTimes.erase(Id);
	_pveHits.erase(std::remove_if(_pveHits.begin(), _pveHits.end(),
								  [Id](const PveHit& Hit)
								  {
									  return Hit.actor == Id;
								  }),
				   _pveHits.end());
	_aiPending = 0;
	_aiReply.Clear(); // Replies computed before the transfer cannot restore old actor state.
	if (Human)
	{

		LeaveMapRoom(Id);
		_objects.erase(Id);
		_departing[Id] = Destination;
	}
	SendPartySnapshot();
	// No source-room access to Human after this enqueue. Destination becomes the sole writer.
	Destination->DoAsync(&Room::AcceptTransfer, State);
}

void Room::AcceptTransfer(std::shared_ptr<TransferState> State)
{
	// The manager reservation protects this room until ownership has been accepted.
	const uint64 Id = State->Id;
	bool Connected = true;
	if (State->Human)
	{
		auto Session = State->Human->session.lock();
		Connected = Session && Session->IsConnected() && Session->player.load() == State->Human;
		if (Connected)
			AddObject(State->Human);
		else
			State->Human->room.store(std::weak_ptr<Room>());
	}
	if (Connected)
	{
		if (State->HasActor)
		{
			if (State->Actor.leader_id() && !HasPartyMembership(State->Actor.leader_id(), Id))
				State->Actor.set_leader_id(0);
			_partyActors[Id] = State->Actor;
		}
		if (State->Subscribed)
			_pveSubscribers.insert(Id);
		for (uint64 Slot = 0; Slot < 9; ++Slot)
			_pveReady[Id * 16 + Slot] = State->Ready[Slot];
		if (State->Respawn)
			_pveRespawn[Id] = State->Respawn;
		_answeredPortals[Id] = State->AnsweredPortal;
		_chatTimes[Id] = State->ChatTime;
		_portalRequestTimes[Id] = State->RequestTime;
		if (State->Invite.serial)
			_portalInvites[Id] = State->Invite;
		if (State->Portal.serial())
			_portalTransfers[Id] = State->Portal;
		if (State->Actor.ai())
			_aiPlaced.insert(Id); // Preserve interior position; never snap to field navigation.
		_aiPending = 0;
		_aiReply.Clear();
		LoadPve();
		if (State->Human)
			UpdateMapRoom(State->Human);
		SendPartySnapshot();
		SendNpcState();
		if (State->Human)
			DoAsync(&Room::DrainPlayerActions, State->Human);
		// Reapply a still-active invitation if its recipient was between rooms when it was delivered.
		for (const auto& Offer : _portalOffers)
			if (Offer.second.expires >= GetTickCount64())
				DoAsync(&Room::DeliverPortalFollow, Offer.second.sender, Offer.second.leader, Offer.second.serial,
						Offer.second.expires, Offer.second.destination, Offer.second.partyKey);
	}
	else
	{
		RemovePartyMembership(Id);
		for (const auto& Other : GRoomManager.GetRoomsSnapshot())
			Other->DoAsync(&Room::ForgetPartyMember, Id, true);
	}
	GRoomManager.CompleteArrival(_roomId);
	if (auto Source = State->Source.lock())
		Source->DoAsync(&Room::CompleteTransfer, Id);
}

void Room::CompleteTransfer(uint64 Id)
{
	_departing.erase(Id);
}

void Room::ForgetPartyMember(uint64 Id, bool Leader)
{
	for (auto& Entry : _partyActors)
	{
		if (Entry.first == Id && !HasPartyMembership(Entry.second.leader_id(), Id))
		{
			Entry.second.set_leader_id(0);
			if (Entry.second.ai())
				Entry.second.set_owner_id(0);
		}
		if (Leader && Entry.second.leader_id() == Id && !HasPartyMembership(Id, Entry.first))
			Entry.second.set_leader_id(0);
		if (Entry.second.ai() && Entry.second.owner_id() == Id && !HasPartyMembership(Id, Entry.first))
			Entry.second.set_owner_id(0);
	}
	_partyInvites.erase(Id);
	_portalInvites.erase(Id);
	_portalTransfers.erase(Id);
	for (auto It = _portalOffers.begin(); It != _portalOffers.end();)
		if (It->second.sender == Id || (Leader && It->second.leader == Id))
			It = _portalOffers.erase(It);
		else
			++It;
	for (auto It = _portalInvites.begin(); It != _portalInvites.end();)
		if (It->second.sender == Id)
			It = _portalInvites.erase(It);
		else
			++It;
	SendPartySnapshot();
}

void Room::DeliverPortalFollow(uint64 Sender, uint64 Leader, uint64 Serial, uint64 Expires,
							   Protocol::PosInfo Destination, uint64 PartyKey)
{
	if (_stopping)
		return;
	if (Expires < GetTickCount64())
		return;
	_portalOffers[Serial] = PortalInvite{Serial, Sender, Leader, Expires, Destination, PartyKey};
	int Offset = 0;
	for (auto& Entry : _partyActors)
	{
		auto& Member = Entry.second;
		if (Entry.first == Sender || Member.leader_id() != Leader || ResolveBossGroupKey(Entry.first) != PartyKey ||
			Member.hp() <= 0)
			continue;
		if (_answeredPortals[Entry.first] >= Serial)
			continue;
		if (auto It = _portalTransfers.find(Entry.first); It != _portalTransfers.end() && It->second.serial() >= Serial)
			continue;
		if (auto It = _portalInvites.find(Entry.first); It != _portalInvites.end() && It->second.serial >= Serial)
			continue;
		PortalInvite Invite{Serial, Sender, Leader, Expires, Destination, PartyKey};
		Invite.destination.set_y(Destination.y() + (++Offset - 2) * 150.f);
		if (Member.ai())
		{
			// Reject decisions computed before this teleport, even for same-room portals.
			_aiPending = 0;
			_aiReply.Clear();
			_pveCasts.erase(Entry.first);
			_partyCasting.erase(Entry.first);
			_answeredPortals[Entry.first] = Serial;
			Member.mutable_pos()->CopyFrom(Invite.destination);
			Member.mutable_pos()->set_object_id(Entry.first);
			auto& Transfer = _portalTransfers[Entry.first];
			Transfer.set_actor_id(Entry.first);
			Transfer.set_serial(Serial);
			Transfer.mutable_destination()->CopyFrom(Member.pos());
			if (MapRoomForX(Member.pos().x()) != static_cast<uint32>(_mapType) &&
				_transferQueued.insert(Entry.first).second)
				DoAsync(&Room::TransferActor, Entry.first);
		}
		else
			_portalInvites[Entry.first] = Invite;
	}
	SendPartySnapshot();
}

bool Room::RetireIfEmpty()
{
	if (!_instanceKey || !_objects.empty() || !_departing.empty() || !_transferQueued.empty())
		return false;
	// AI followers may arrive before the portal's player animation finishes.
	if (!_everHadHuman && GetTickCount64() < _createdAt + 5000)
		return false;
	if (!GRoomManager.TryRetire(GetRoomRef()))
		return false;
	_stopping = true;
	_aiReady = false;
	_aiPending = 0;
	_aiReply.Clear();
	auto Peer = std::move(_aiPeer);
	if (Peer)
		Peer->Disconnect(L"Empty boss instance retired");
	_aiService.reset();
	// Companions without a connected player do not keep an abandoned instance alive.
	std::vector<uint64> Followers;
	for (auto& Entry : _partyActors)
		if (Entry.second.ai())
		{
			Entry.second.mutable_pos()->set_x(10400);
			Entry.second.mutable_pos()->set_y(-5750);
			Entry.second.mutable_pos()->set_z(888);
			Followers.push_back(Entry.first);
		}
	for (uint64 Id : Followers)
		TransferActor(Id);
	_partyActors.clear();
	_pveMobs.clear();
	_pveData.Clear();
	_pveCasts.clear();
	_pveHits.clear();
	_pveHazards.clear();
	_pveSubscribers.clear();
	_portalInvites.clear();
	_portalOffers.clear();
	_portalTransfers.clear();
	std::cout << "INSTANCE retired id=" << _roomId << std::endl;
	return true; // No new UpdateTick timer is reserved after retirement.
}

// Immutable copies only: no other room's actor or queue is accessed through this directory.
void PublishPartyState(const Protocol::PartyActor& InActor)
{
	auto& D = Parties();
	std::lock_guard<std::mutex> Guard(D.Lock);
	auto It = D.Members.find(InActor.leader_id());
	if (It != D.Members.end() && It->second.count(InActor.actor_id()))
		D.States[InActor.actor_id()] = InActor;
	else
		D.States.erase(InActor.actor_id());
}

std::vector<Protocol::PartyActor> GetPartyRoster(uint64 InId)
{
	auto& D = Parties();
	std::lock_guard<std::mutex> Guard(D.Lock);
	std::vector<Protocol::PartyActor> Result;
	for (const auto& Group : D.Members)
		if (Group.second.count(InId))
		{
			for (uint64 Member : Group.second)
				if (auto It = D.States.find(Member); It != D.States.end())
				{
					Result.push_back(It->second);
					Result.back().set_leader_id(Group.first);
				}
			break;
		}
	return Result;
}
