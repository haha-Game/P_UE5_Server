#pragma once
#include "Session.h"
#include "Protocol.pb.h"
#include "ClientPacketHandler.h"
#include <map>
#include <tuple>
#include <set>
#include <deque>
#include <array>
#include <bitset>
#include <random>
#include "DummyGround.h"

// One IOCP dispatch thread owns every session and its simulation state.
// Main owns sessions; sessions own RunData; RunData never owns sessions.
struct RunData
{
	static constexpr int MaxClients = 1000;
	int Count = 10, NextSession = 0;
	std::vector<int> SpawnNodes;
	bool PlanSpawn(int InRegion, int InCount);
	std::string Prefix = "Load";
	std::mt19937 Random{static_cast<uint32>(GetTickCount64())};
	Protocol::PveWorldData World;
	DummyGround Ground;
	std::vector<uint8> AllowedNodes;
	std::vector<std::vector<int>> WalkableNeighbors;
	std::vector<int> NavigationComponents;
	uint64 GroundBlocked = 0, GroundUpdates = 0;
	mutable uint64 PathStartSkips = 0;
	mutable std::vector<double> PathMs;
	std::map<uint64, uint64> HuntTargets;
	uint64 Sent = 0, Received = 0, SentBytes = 0, ReceivedBytes = 0, Entered = 0, Disconnected = 0, Invalid = 0;
	uint64 Moves = 0, MoveCorrections = 0, PeerMoves = 0, Requests = 0, Accepted = 0, Released = 0, Cancelled = 0,
		   Hurt = 0, Respawns = 0;
	uint64 Consensus = 0, Mismatch = 0, SequenceErrors = 0, PathFailures = 0, UnexpectedDisconnects = 0;
	bool Stopping = false;
	std::vector<double> LoginMs, MoveMs, CastMs, SnapshotGapMs, LoopMs;
	std::array<uint64, 4> ProfessionReleases{};
	std::array<uint64, 8> SkillReleases{};
	std::set<std::pair<uint64, uint64>> Deaths;

	struct FrameDigest
	{
		uint64 Hash = 0;
		std::bitset<MaxClients> Mask;
	};

	std::map<std::tuple<uint32, uint64, uint64>, FrameDigest> Digests;
	void AddTownNavigation();
	void BuildNavigation();
	int Node(const Protocol::PosInfo& InPosition) const;
	std::vector<int> Path(const Protocol::PosInfo& InFrom, const Protocol::PosInfo& InTo) const;
	bool Allowed(const Protocol::PosInfo& InPosition) const;
	void Observe(uint32 InRoom, uint64 InSequence, uint64 InEntity, int InIndex, uint64 InHash);
	void Report(const std::string& InPath, double InSeconds) const;
};

class BotSession : public PacketSession
{
public:
	BotSession(std::shared_ptr<RunData> InRun, int InIndex) : Run(std::move(InRun)), Index(InIndex)
	{
	}

	void OnConnected() override;
	void OnDisconnected() override;
	void OnRecvPacket(BYTE* InBuffer, int32 InLength) override;
	void Tick(uint64 InNow, float InDelta);
	void Leave();
#define RECEIVE(Type) void Receive(const Protocol::Type& InPacket);
	RECEIVE(S_LOGIN)
	RECEIVE(S_ENTER_GAME)
	RECEIVE(S_LEAVE_GAME)
	RECEIVE(S_SPAWN)
	RECEIVE(S_DESPAWN)
	RECEIVE(S_MOVE)
	RECEIVE(S_PARTY_SNAPSHOT) RECEIVE(S_PVE_STATE) RECEIVE(S_PVE_EVENT) void Receive(const Protocol::S_CHAT& InPacket);

	void Receive(const Protocol::S_PARTY_CAST&)
	{
	}

	void Receive(const Protocol::S_NPC_STATE&)
	{
	}

#undef RECEIVE
	uint64 Id = 0;
	uint32 RoomId = 0;

	void Receive(const Protocol::S_ROOM_STATE& P)
	{
		if (RoomId != P.room_id())
		{
			Monsters.clear();
			Players.clear();
			Target = 0;
			LastSequence = 0;
		}
		RoomId = P.room_id();
	}

	bool Closed = false;
	int CurrentRegion() const;

private:
	template <class T> void SendMessage(T& InPacket)
	{
		auto Buffer = ClientPacketHandler::MakeSendBuffer(InPacket);
		++Run->Sent;
		Run->SentBytes += Buffer->WriteSize();
		Send(Buffer);
	}

	void SendMove(uint64 InNow, bool InMoving);
	void TickArena(uint64 InNow, float InDelta);
	uint64 PendingPartyInviter = 0, AnsweredPortal = 0, AppliedPortal = 0;
	uint64 ArenaSerial = 0;
	int ArenaPhase = 0;
	Protocol::PosInfo ArenaEnemy;
	std::array<uint64, 9> ArenaReady{};
	uint64 ArenaCastEnd = 0, ArenaNextRequest = 0;
	uint64 ScatterUntil = 0;
	Protocol::PosInfo ScatterOrigin;
	std::shared_ptr<RunData> Run;
	int Index = 0;
	Protocol::PosInfo Position;
	std::map<uint64, Protocol::PveEntity> Monsters;
	std::map<uint64, uint64> UnreachableUntil;
	std::set<uint64> Players, SnapshotMembers;
	std::map<uint64, Protocol::PosInfo> PeerPositions;
	std::vector<int> Route;
	size_t Waypoint = 0;
	Protocol::PosInfo RouteGoal;
	uint64 Target = 0, ConnectedAt = 0, NextMove = 0, NextPlan = 0, NextAction = 0, CastUntil = 0, RequestedAt = 0,
		   LastFrameAt = 0;
	uint64 BuildingSequence = 0, LastSequence = 0, Digest = 1469598103934665603ULL;
	std::array<uint64, 9> Ready{};
	uint32 PendingSkill = 0, NextSkill = 0;
	float Health = 1000, Mana = 400;
	bool InGame = false, HasWorld = false, Moving = false, Awaiting = false;
	uint64 PortalReplyAt = 0;

	struct MoveSample
	{
		Protocol::PosInfo Position;
		uint64 At;
	};

	std::deque<MoveSample> PendingMoves;
};
