#pragma once

#include "JobQueue.h"
#include "RegionQueue.h"
#include "../Common/RegionGrid.h"
#include <array>
struct RegionAoiResult;
#include "MapRoom.h"

#include "Monster.h"
#include "AIProtocol.pb.h"
class AIConnection;
class ClientService;

#include <unordered_set>
#include <functional>

class Room : public SerialRegionQueue

{

public:
	Room(uint32 InRoomId, EMapRoom InMap, uint64 InInstanceKey = 0);

	virtual ~Room();

public:
	bool EnterRoom(ObjectRef object, bool randPos = true);

	bool LeaveRoom(ObjectRef object);

	bool HandleEnterPlayer(PlayerRef player);

	bool HandleLeavePlayer(PlayerRef player);

	void HandleMove(Protocol::C_MOVE pkt);
	void HandleChat(PlayerRef InPlayer, Protocol::C_CHAT InPacket);
	void UpdateMapRoom(PlayerRef InPlayer);

	uint32 GetId() const
	{
		return _roomId;
	}

	EMapRoom GetMapType() const
	{
		return _mapType;
	}

	uint64 GetInstanceKey() const
	{
		return _instanceKey;
	}

	bool RetireIfEmpty();
	using PlayerAction = std::function<void(Room&, PlayerRef)>;
	void PostPlayer(PlayerRef InPlayer, PlayerAction InAction);
	void DispatchPlayer(PlayerRef InPlayer, uint64 InSequence, PlayerAction InAction);
	void DrainPlayerActions(PlayerRef InPlayer);
	void CommitRegionAction(PlayerRef InPlayer, uint64 InSequence, int InRegion, PlayerAction InAction);
	void ApplyRegionAoi(std::shared_ptr<RegionAoiResult> InResult);
	void TransferActor(uint64 InId);
	void DeliverPortalFollow(uint64 InSender, uint64 InLeader, uint64 InSerial, uint64 InExpires,
							 Protocol::PosInfo InDestination, uint64 InPartyKey);
	void ForgetPartyMember(uint64 InId, bool InLeader);
	struct TransferState;
	void AcceptTransfer(std::shared_ptr<TransferState> InState);
	void CompleteTransfer(uint64 InId);
	void LeaveMapRoom(uint64 InId);
	uint32 ActorMapRoom(uint64 InId) const;
	uint32 MonsterMapRoom(uint64 InId) const;
	void BroadcastMap(uint32 InRoom, SendBufferRef InBuffer, uint64 InExcept = 0);
	void SendMapBaseline(PlayerRef InPlayer);
	void RefreshAoi();
	void RemoveAoiPlayer(uint64 InId);
	bool IsActorVisible(uint64 InObserver, uint64 InActor) const;
	bool IsMonsterVisible(uint64 InObserver, uint64 InMonster) const;
	void BroadcastVisible(SendBufferRef InBuffer, uint64 InActor, uint64 InExcept = 0);
	void ReplayPveHazards(uint64 InPlayer, uint64 InMonster = 0);

public:
	void UpdateTick();

	void HandleParty(PlayerRef player, Protocol::C_PARTY_REQUEST pkt);

	void SendPartySnapshot();

	void TickParty();

	void RemovePartyPlayer(uint64 id);

	void HandlePve(PlayerRef player, Protocol::C_PVE_REQUEST pkt);
	void ApplyPveRequest(uint64 id, Protocol::C_PVE_REQUEST pkt, bool InAI);
	void RejectPveCast(uint64 InActor, uint32 InSlot, const char* InReason, float InSkillCooldown = 0,
					   float InGlobalCooldown = 0);

	void TickPve();

	void LoadPve();

	void SendPveSnapshot(uint64 only = 0);

	void SendPveEvent(Protocol::S_PVE_EVENT event, uint64 only = 0);

	void StartPvePattern(size_t index, uint64 target);

	void HurtPveActor(uint64 id, float damage, uint64 source, uint32 shape = 0);

	void HurtPveMob(size_t index, float damage);

	int PveNode(const Protocol::PosInfo& p) const;

	struct PveCast
	{
		uint64 actor = 0, target = 0, release = 0;
		uint32 slot = 0;
		Protocol::PosInfo start;
	};

	struct PveHit
	{
		uint64 projectile = 0;
		bool impactReady = false, impactMiss = false;
		uint32 impactDelay = 0, travelMs = 0;
		uint64 actor = 0, target = 0, at = 0, lastFlight = 0, expires = 0;
		uint32 slot = 0, skin = 0;
		uint32 room = 0, generation = 0;
		float damage = 0, radius = 0, speed = 0, arrivalRadius = 0;
		Protocol::PosInfo center, flight;
	};

	struct PveHazard
	{
		Protocol::S_PVE_EVENT event;
		uint64 start = 0, end = 0, next = 0;
		float damage = 0;
	};

	std::vector<std::unique_ptr<Monster>> _pveMobs;

	Protocol::PveWorldData _pveData;

	std::unordered_map<uint64, PveCast> _pveCasts;

	std::unordered_map<uint64, uint64> _pveReady, _pveRespawn;

	std::vector<PveHit> _pveHits;

	std::vector<PveHazard> _pveHazards;

	std::unordered_set<uint64> _pveSubscribers;

	uint64 _pveSerial = 0, _pveSequence = 0, _pveLast = 0;

	bool _pveLoaded = false;

	RoomRef GetRoomRef();

	void HandleArena(PlayerRef player, std::string command);

	void TickArena();

	bool InArena(uint64 id) const;

	bool ArenaMove(Protocol::PosInfo& info);

	void LeaveArena(uint64 id);

	void SendArenaState();

	void ArenaCast(uint64 id, uint32 slot);

	void EndArena(uint64 winner);

	void ResetArena();

	void SetArenaPosition(uint64 id, const Protocol::PosInfo& pos);

	struct ArenaFighter

	{

		uint64 id = 0;

		Protocol::PartyActor original;

		uint64 ready[9] = {};

		uint32 casting = 0;

		uint64 projectile = 0;
		uint64 release = 0;
		uint64 lastMoveAt = 0;

		Protocol::PosInfo castStart;
	};

	struct ArenaHit
	{
		uint64 projectile = 0, launched = 0, expires = 0;
		bool impactReady = false, impactMiss = false;
		uint32 impactDelay = 0, travelMs = 0;
		uint64 actor = 0, target = 0, at = 0, lastTick = 0;
		uint32 skin = 0, slot = 0;
		float damage = 0, radius = 0, speed = 0;
		Protocol::PosInfo center, origin;
	};

	uint64 _nextProjectile = 0;
	std::vector<ArenaHit> _arenaHits;
	ArenaFighter _arena[2];

	int _arenaPhase = 0;

	uint64 _arenaSerial = 0, _arenaDeadline = 0, _arenaWinner = 0, _arenaNextAI = 0;

public:
	void InitializeAI(IocpCoreRef InCore);
	void TickAI();
	void AIReady(std::shared_ptr<AIConnection> InPeer);
	void AIClosed(std::shared_ptr<AIConnection> InPeer);
	void AIResult(std::shared_ptr<AIConnection> InPeer, AIProtocol::DecisionFrame InFrame);
	void SendNpcState();

private:
	std::array<std::shared_ptr<RegionQueue>, RegionGrid::Count> Regions;
	uint64 AoiFrame = 0, AoiPending = 0;
	int AoiCompleted = 0;
	std::array<std::shared_ptr<RegionAoiResult>, RegionGrid::Count> AoiResults;

	struct Interest
	{
		std::unordered_set<uint64> Players, Actors, Monsters;
	};

	std::unordered_map<uint64, Interest> Interests;
	const uint32 _roomId;
	const EMapRoom _mapType;
	const uint64 _instanceKey;
	const uint64 _createdAt;
	bool _stopping = false, _everHadHuman = false;
	bool _fieldAISpawned = false;
	std::unordered_map<uint64, std::weak_ptr<Room>> _departing;
	std::unordered_set<uint64> _transferQueued;
	std::shared_ptr<ClientService> _aiService;
	std::shared_ptr<AIConnection> _aiPeer;
	bool _aiReady = false;
	uint64 _aiRetry = 0, _aiFrame = 0, _aiPending = 0, _aiSent = 0;
	uint32 _aiChunk = 0;
	AIProtocol::DecisionFrame _aiReply;
	std::vector<Protocol::NpcEntity> _npcs;
	std::unordered_set<uint64> _aiPlaced;

private:
	bool AddObject(ObjectRef object);

	bool RemoveObject(uint64 objectId);

private:
	void Broadcast(SendBufferRef sendBuffer, uint64 exceptId = 0);

private:
	unordered_map<uint64, ObjectRef> _objects;
	std::unordered_map<uint32, MapRoom> _mapRooms;
	std::unordered_map<uint64, uint32> _playerMapRooms;
	std::unordered_map<uint64, uint64> _chatTimes;

	unordered_map<uint64, Protocol::PartyActor> _partyActors;

	unordered_map<uint64, uint64> _partyInvites;

	unordered_map<uint64, uint64> _partyCooldowns;

	unordered_map<uint64, pair<uint32, uint64>> _partyCasting;

	uint64 _nextPartySnapshot = 0;

	struct PortalInvite
	{
		uint64 serial;
		uint64 sender;
		uint64 leader;
		uint64 expires;
		Protocol::PosInfo destination;
		uint64 partyKey = 0;
	};

	unordered_map<uint64, PortalInvite> _portalInvites;
	unordered_map<uint64, PortalInvite> _portalOffers;

	unordered_map<uint64, Protocol::PartyPortalTransfer> _portalTransfers;

	unordered_map<uint64, uint64> _portalRequestTimes;

	unordered_map<uint64, uint64> _answeredPortals;
};

uint64 NextPortalSerial();
bool TryJoinParty(uint64 InLeader, uint64 InMember, bool InCommit);
void RemovePartyMembership(uint64 InId);
bool KickPartyMembership(uint64 InLeader, uint64 InMember);

uint64 ResolveBossGroupKey(uint64 InActorId);
void PublishPartyState(const Protocol::PartyActor& InActor);
std::vector<Protocol::PartyActor> GetPartyRoster(uint64 InId);
