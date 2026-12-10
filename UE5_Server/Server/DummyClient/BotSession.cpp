#include "pch.h"
#include "BotSession.h"
#include "SocketUtils.h"
#include "../Common/RegionGrid.h"
#include "../GameServer/ProfessionRules.h"
#include <algorithm>
#include <cmath>
#include <queue>
#include <fstream>
#include <numeric>
#include <sstream>
#include <chrono>
#undef min
#undef max

namespace
{
	float Distance(const Protocol::PosInfo& A, const Protocol::PosInfo& B)
	{
		return std::hypot(A.x() - B.x(), A.y() - B.y());
	}

	bool Same(const Protocol::PosInfo& A, const Protocol::PosInfo& B)
	{
		return A.x() == B.x() && A.y() == B.y() && A.z() == B.z() && A.yaw() == B.yaw() && A.state() == B.state();
	}

	constexpr uint64 Cooldowns[8] = {2000, 4000, 5000, 6000, 3000, 7000, 9000, 14000};
}

bool RunData::Allowed(const Protocol::PosInfo& P) const
{
	if (std::abs(P.x()) > 34000 || std::abs(P.y()) > 27000 || std::hypot(P.x() - 13200.f, P.y() - 1100.f) < 2500)
		return false;
	for (const auto& M : World.spawns())
		if (M.boss() && Distance(P, M.entity().pos()) < M.arena() + 300)
			return false;
	return true;
}

void RunData::AddTownNavigation()
{
	// Supplement only the simulator graph; never modify shared world/spawn data.
	const int Original = World.nodes_size();
	std::map<std::pair<int, int>, int> Cells;
	for (int X = 11800; X <= 16000; X += 100)
		for (int Y = -5200; Y <= -1500; Y += 100)
		{
			float Z = 0;
			Protocol::PosInfo P;
			P.set_x(float(X));
			P.set_y(float(Y));
			if (!Allowed(P) || !Ground.Height(P.x(), P.y(), Z))
				continue;
			P.set_z(Z);
			const int Index = World.nodes_size();
			World.add_nodes()->mutable_pos()->CopyFrom(P);
			Cells[{X, Y}] = Index;
		}
	auto Connect = [&](int A, int B)
	{
		const auto P = World.nodes(A).pos(), Q = World.nodes(B).pos();
		if (Ground.Segment(P.x(), P.y(), Q.x(), Q.y()))
		{
			World.mutable_nodes(A)->add_neighbors(B);
			World.mutable_nodes(B)->add_neighbors(A);
		}
	};
	for (const auto& Cell : Cells)
	{
		const int X = Cell.first.first, Y = Cell.first.second, A = Cell.second;
		for (const auto Offset :
			 {std::make_pair(100, 0), std::make_pair(0, 100), std::make_pair(100, 100), std::make_pair(-100, 100)})
			if (auto Other = Cells.find({X + Offset.first, Y + Offset.second}); Other != Cells.end())
				Connect(A, Other->second);
		for (int B = 0; B < Original; ++B)
			if (Distance(World.nodes(A).pos(), World.nodes(B).pos()) <= 180.f)
				Connect(A, B);
	}
}

void RunData::BuildNavigation()
{
	// World/Ground are immutable for this process. Validate static edges before clients connect.
	const int Count = World.nodes_size();
	AllowedNodes.resize(Count);
	WalkableNeighbors.assign(Count, {});
	NavigationComponents.assign(Count, -1);
	for (int i = 0; i < Count; ++i)
		AllowedNodes[i] = Allowed(World.nodes(i).pos());
	for (int i = 0; i < Count; ++i)
	{
		if (!AllowedNodes[i])
			continue;
		const auto& A = World.nodes(i).pos();
		for (uint32 j : World.nodes(i).neighbors())
		{
			if (j >= static_cast<uint32>(Count) || !AllowedNodes[j])
				continue;
			const auto& B = World.nodes(j).pos();
			if (Ground.Segment(A.x(), A.y(), B.x(), B.y()))
				WalkableNeighbors[i].push_back(static_cast<int>(j));
		}
	}
	// Weak components are a safe early rejection even if an imported edge is one-way.
	std::vector<std::vector<int>> Undirected = WalkableNeighbors;
	for (int i = 0; i < Count; ++i)
		for (int j : WalkableNeighbors[i])
			Undirected[j].push_back(i);
	std::vector<int> Pending;
	for (int i = 0; i < Count; ++i)
	{
		if (!AllowedNodes[i] || NavigationComponents[i] >= 0)
			continue;
		NavigationComponents[i] = i;
		Pending.push_back(i);
		while (!Pending.empty())
		{
			const int N = Pending.back();
			Pending.pop_back();
			for (int j : Undirected[N])
				if (NavigationComponents[j] < 0)
				{
					NavigationComponents[j] = i;
					Pending.push_back(j);
				}
		}
	}
}

bool RunData::PlanSpawn(int InRegion, int InCount)
{
	InRegion = RegionGrid::Canonical(InRegion);
	if (InRegion < 0 || InRegion >= RegionGrid::Count || InCount < 1 || SpawnNodes.size() + InCount > MaxClients)
		return false;
	std::vector<int> Candidates, Chosen;
	for (int i = 0; i < World.nodes_size(); ++i)
	{
		const auto& P = World.nodes(i).pos();
		float Z = 0;
		if (AllowedNodes[i] && !WalkableNeighbors[i].empty() && RegionGrid::Index(P.x(), P.y()) == InRegion &&
			Ground.Height(P.x(), P.y(), Z))
			Candidates.push_back(i);
	}
	std::shuffle(Candidates.begin(), Candidates.end(), Random);
	for (int N : Candidates)
	{
		const auto& P = World.nodes(N).pos();
		auto TooClose = [&](int Other)
		{
			return Other >= 0 && Distance(P, World.nodes(Other).pos()) < 250.f;
		};
		if (std::any_of(SpawnNodes.begin(), SpawnNodes.end(), TooClose) ||
			std::any_of(Chosen.begin(), Chosen.end(), TooClose))
			continue;
		Chosen.push_back(N);
		if (Chosen.size() == static_cast<size_t>(InCount))
			break;
	}
	if (Chosen.size() != static_cast<size_t>(InCount))
	{
		std::cout << "Zone " << InRegion + 1 << ": only " << Chosen.size()
				  << " safe separated spawn positions available; nothing added." << std::endl;
		return false;
	}
	SpawnNodes.insert(SpawnNodes.end(), Chosen.begin(), Chosen.end());
	return true;
}

int BotSession::CurrentRegion() const
{
	return InGame && RoomId == 1 ? RegionGrid::Index(Position.x(), Position.y()) + 1 : 0;
}

int RunData::Node(const Protocol::PosInfo& P) const
{
	int Best = -1;
	float Score = 1e30f;
	for (int i = 0; i < World.nodes_size(); ++i)
	{
		const auto& N = World.nodes(i).pos();
		float D = Distance(P, N) + std::abs(P.z() - N.z()) * .3f;
		if (D < Score)
		{
			Best = i;
			Score = D;
		}
	}
	return Best;
}

std::vector<int> RunData::Path(const Protocol::PosInfo& From, const Protocol::PosInfo& To) const
{
	struct PathTimer
	{
		std::vector<double>& Samples;
		std::chrono::steady_clock::time_point Start = std::chrono::steady_clock::now();

		~PathTimer()
		{
			if (Samples.size() < 8192)
				Samples.push_back(
					std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count());
		}
	} Timer{PathMs};

	int Origin = -1, Goal = Node(To);
	// Test nearest candidates first; keep the same nearest reachable origin contract.
	std::vector<std::pair<float, int>> Candidates;
	for (int i = 0; i < World.nodes_size(); ++i)
	{
		if (!AllowedNodes[i])
			continue;
		const float D = Distance(From, World.nodes(i).pos());
		if (D < 2000.f)
			Candidates.push_back({D, i});
	}
	std::sort(Candidates.begin(), Candidates.end());
	for (const auto& Candidate : Candidates)
	{
		const auto& N = World.nodes(Candidate.second).pos();
		if (Ground.Segment(From.x(), From.y(), N.x(), N.y()))
		{
			Origin = Candidate.second;
			break;
		}
	}
	if (Origin < 0 || Goal < 0 || !AllowedNodes[Goal] || NavigationComponents[Origin] != NavigationComponents[Goal])
		return {};
	std::vector<float> Cost(World.nodes_size(), 1e30f);
	std::vector<int> Parent(World.nodes_size(), -1);
	std::vector<bool> Closed(World.nodes_size(), false);
	std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<std::pair<float, int>>>
		Queue;
	Cost[Origin] = 0;
	Queue.push({0.f, Origin});
	while (!Queue.empty())
	{
		int N = Queue.top().second;
		Queue.pop();
		if (Closed[N])
			continue;
		Closed[N] = true;
		if (N == Goal)
			break;
		for (int Next : WalkableNeighbors[N])
		{
			float C = Cost[N] + Distance(World.nodes(N).pos(), World.nodes(Next).pos());
			if (C >= Cost[Next])
				continue;
			Cost[Next] = C;
			Parent[Next] = N;
			Queue.push({C + Distance(World.nodes(Next).pos(), World.nodes(Goal).pos()), static_cast<int>(Next)});
		}
	}
	if (Goal != Origin && Parent[Goal] < 0)
		return {};
	std::vector<int> Result;
	for (int N = Goal; N != Origin; N = Parent[N])
		Result.push_back(N);
	Result.push_back(Origin);
	std::reverse(Result.begin(), Result.end());
	// When replanning while already on the first graph edge, do not walk back to its origin.
	// Stay inside the existing edge corridor and validate ground; never shortcut around a corner.
	if (Result.size() > 1)
	{
		const auto& A = World.nodes(Result[0]).pos();
		const auto& B = World.nodes(Result[1]).pos();
		const float DX = B.x() - A.x(), DY = B.y() - A.y(), Length2 = DX * DX + DY * DY;
		const float T = Length2 > 1.f ? ((From.x() - A.x()) * DX + (From.y() - A.y()) * DY) / Length2 : -1.f;
		const float Lateral = std::hypot(From.x() - (A.x() + T * DX), From.y() - (A.y() + T * DY));
		if (T > 0.f && T <= 1.f && Lateral <= 20.f && Ground.Segment(From.x(), From.y(), B.x(), B.y()))
		{
			Result.erase(Result.begin());
			++PathStartSkips;
		}
	}
	return Result;
}

void RunData::Observe(uint32 Room, uint64 Seq, uint64 Entity, int Index, uint64 Hash)
{
	auto& F = Digests[{Room, Seq, Entity}];
	if (F.Mask.any() && F.Hash != Hash)
		++Mismatch;
	F.Hash = Hash;
	if (F.Mask.any() && !F.Mask.test(Index))
		++Consensus;
	F.Mask.set(Index);
	while (Digests.size() > 8192)
		Digests.erase(Digests.begin());
}

void RunData::Report(const std::string& Path, double Seconds) const
{
	std::ofstream Out(Path);
	Out << "{\n";
	auto Value = [&](const char* Name, auto V)
	{
		Out << '"' << Name << "\":" << V << ",\n";
	};
	Value("path_start_skips", PathStartSkips);
	Value("ground_updates", GroundUpdates);
	Value("ground_blocked", GroundBlocked);
	Value("clients", Count);
	Value("seconds", Seconds);
	Value("entered", Entered);
	Value("disconnected", Disconnected);
	Value("unexpected_disconnects", UnexpectedDisconnects);
	Value("sent_packets", Sent);
	Value("received_packets", Received);
	Value("sent_bytes", SentBytes);
	Value("received_bytes", ReceivedBytes);
	Value("moves", Moves);
	Value("move_corrections", MoveCorrections);
	Value("peer_moves_received", PeerMoves);
	Value("skill_requests", Requests);
	Value("casts_accepted", Accepted);
	Value("casts_released", Released);
	Value("casts_cancelled", Cancelled);
	Value("player_hits", Hurt);
	Value("respawns", Respawns);
	Value("unique_monster_deaths_observed", Deaths.size());
	Value("shared_entity_comparisons", Consensus);
	Value("snapshot_hash_mismatches", Mismatch);
	Value("sequence_errors", SequenceErrors);
	Value("invalid_packets", Invalid);
	Value("path_failures", PathFailures);
	auto Samples = [&](const char* Name, const std::vector<double>& In)
	{
		auto A = In;
		std::sort(A.begin(), A.end());
		Out << '"' << Name << "\":{\"samples\":" << A.size()
			<< ",\"mean_ms\":" << (A.empty() ? 0 : std::accumulate(A.begin(), A.end(), 0.0) / A.size())
			<< ",\"p95_ms\":" << (A.empty() ? 0 : A[size_t((A.size() - 1) * .95)])
			<< ",\"max_ms\":" << (A.empty() ? 0 : A.back()) << "},\n";
	};
	Samples("login", LoginMs);
	Samples("move_echo", MoveMs);
	Samples("cast_ack", CastMs);
	Samples("snapshot_gap", SnapshotGapMs);
	Samples("client_loop", LoopMs);
	Samples("path_compute", PathMs);
	Out << "\"profession_releases\":[";
	for (int i = 0; i < 4; ++i)
		Out << (i ? "," : "") << ProfessionReleases[i];
	Out << "],\n\"skill_releases\":[";
	for (int i = 0; i < 8; ++i)
		Out << (i ? "," : "") << SkillReleases[i];
	Out << "],\n\"completed\":true\n}\n";
}

void BotSession::OnConnected()
{
	SocketUtils::SetTcpNoDelay(GetSocket(), true);
	ConnectedAt = GetTickCount64();
	Protocol::C_LOGIN P;
	P.set_username(Run->Prefix + std::to_string(Index + 1));
	P.set_password("dummy-player");
	SendMessage(P);
}

void BotSession::OnDisconnected()
{
	Run->HuntTargets.erase(Id);
	Closed = true;
	++Run->Disconnected;
	if (!Run->Stopping)
		++Run->UnexpectedDisconnects;
	InGame = false;
}

void BotSession::OnRecvPacket(BYTE* B, int32 Length)
{
	++Run->Received;
	Run->ReceivedBytes += Length;
	auto Self = GetPacketSessionRef();
	if (Length < 4 || reinterpret_cast<PacketHeader*>(B)->id >= UINT16_MAX ||
		!ClientPacketHandler::HandlePacket(Self, B, Length))
		++Run->Invalid;
}

void BotSession::Receive(const Protocol::S_LOGIN& P)
{
	if (!P.success() || P.administrator())
	{
		++Run->Invalid;
		Disconnect(L"Dummy login rejected");
		return;
	}
	Protocol::C_ENTER_GAME E;
	E.set_playerindex(Index % 4);
	E.set_nickname(Run->Prefix + "_" + std::to_string(Index + 1));
	E.set_head_scale(1);
	E.set_leg_scale(1);
	E.set_torso_scale(1);
	SendMessage(E);
}

void BotSession::Receive(const Protocol::S_ENTER_GAME& P)
{
	if (!P.success())
	{
		++Run->Invalid;
		return;
	}
	Id = P.player().object_id();
	Position = P.player().pos_info();
	InGame = true;
	++Run->Entered;
	Run->LoginMs.push_back(double(GetTickCount64() - ConnectedAt));
	if (Index < static_cast<int>(Run->SpawnNodes.size()) && Run->SpawnNodes[Index] >= 0)
	{
		Position = Run->World.nodes(Run->SpawnNodes[Index]).pos();
		Position.set_object_id(Id);
		float Z = 0;
		if (Run->Ground.Height(Position.x(), Position.y(), Z))
			Position.set_z(Z);
		SendMove(GetTickCount64(), false);
		std::cout << "[Spawn] player=" << Id << " zone=" << RegionGrid::Index(Position.x(), Position.y()) + 1
				  << " x=" << Position.x() << " y=" << Position.y() << " z=" << Position.z() << std::endl;
	}
	Protocol::C_PARTY_REQUEST Party;
	Party.set_action(0);
	SendMessage(Party);
	Protocol::C_CHAT Ready;
	Ready.set_msg("ARENA1 DUMMY_READY");
	SendMessage(Ready);
	Protocol::C_PVE_REQUEST World;
	World.set_action(0);
	SendMessage(World);
	NextSkill = static_cast<uint32>(Index % 8);
	ScatterOrigin = Position;
	ScatterUntil =
		Index < static_cast<int>(Run->SpawnNodes.size()) && Run->SpawnNodes[Index] >= 0 ? 0 : GetTickCount64() + 20000;
}

void BotSession::Receive(const Protocol::S_LEAVE_GAME&)
{
	InGame = false;
}

void BotSession::Receive(const Protocol::S_SPAWN& P)
{
	for (const auto& A : P.players())
	{
		Players.insert(A.object_id());
		PeerPositions[A.object_id()] = A.pos_info();
	}
}

void BotSession::Receive(const Protocol::S_DESPAWN& P)
{
	for (uint64 A : P.object_ids())
	{
		Players.erase(A);
		PeerPositions.erase(A);
	}
}

void BotSession::Receive(const Protocol::S_MOVE& P)
{
	if (P.info().object_id() != Id)
	{
		PeerPositions[P.info().object_id()] = P.info();
		++Run->PeerMoves;
		return;
	}
	auto It = std::find_if(PendingMoves.begin(), PendingMoves.end(),
						   [&](const MoveSample& M)
						   {
							   return Same(M.Position, P.info());
						   });
	if (It != PendingMoves.end())
	{
		Run->MoveMs.push_back(double(GetTickCount64() - It->At));
		PendingMoves.erase(PendingMoves.begin(), std::next(It));
	}
	else
	{
		++Run->MoveCorrections;
		Position = P.info();
		Route.clear();
		NextPlan = 0;
	}
}

void BotSession::Receive(const Protocol::S_PARTY_SNAPSHOT& P)
{
	// Dummy clients use the same invitation/acceptance packets as human players.
	if (P.pending_inviter() != PendingPartyInviter)
	{
		PendingPartyInviter = P.pending_inviter();
		if (PendingPartyInviter && !ArenaPhase)
		{
			Protocol::C_PARTY_REQUEST Reply;
			Reply.set_action(6);
			Reply.set_target_id(PendingPartyInviter);
			SendMessage(Reply);
		}
	}
	if (P.portal_invite() && P.portal_invite() != AnsweredPortal && !ArenaPhase)
	{
		AnsweredPortal = P.portal_invite();
		PortalReplyAt = GetTickCount64();
		Protocol::C_PARTY_REQUEST Reply;
		Reply.set_action(9);
		Reply.set_target_id(AnsweredPortal);
		SendMessage(Reply);
	}
	for (const auto& Transfer : P.portal_transfers())
	{
		if (Transfer.actor_id() != Id || Transfer.serial() <= AppliedPortal)
			continue;
		PortalReplyAt = 0;
		AppliedPortal = Transfer.serial();
		Position = Transfer.destination();
		Position.set_object_id(Id);
		Route.clear();
		PendingMoves.clear();
		PeerPositions.clear();
		UnreachableUntil.clear();
		Run->HuntTargets.erase(Id);
		Target = 0;
		Waypoint = 0;
		NextPlan = 0;
		ScatterUntil = 0;
		CastUntil = 0;
		Awaiting = false;
		Moving = false;
		SendMove(GetTickCount64(), false);
	}
	for (const auto& A : P.actors())
		if (A.actor_id() == Id)
		{
			Health = A.hp();
			Mana = A.mp();
			if (Health <= 0 && !ArenaPhase)
			{
				Protocol::C_PVE_REQUEST R;
				R.set_action(3);
				R.set_room_id(RoomId);
				SendMessage(R);
			}
		}
}

void BotSession::Receive(const Protocol::S_PVE_STATE& P)
{
	if (P.room_id() != RoomId)
		return;
	if (P.sequence() < LastSequence)
	{
		++Run->SequenceErrors;
		return;
	}
	if (BuildingSequence != P.sequence())
	{
		BuildingSequence = P.sequence();
		SnapshotMembers.clear();
	}
	for (const auto& M : P.entities())
	{
		SnapshotMembers.insert(M.id());
		Digest = 1469598103934665603ULL;
		for (unsigned char C : M.SerializeAsString())
		{
			Digest ^= C;
			Digest *= 1099511628211ULL;
		}
		Run->Observe(RoomId, P.sequence(), M.id(), Index, Digest);
		auto It = Monsters.find(M.id());
		if (It != Monsters.end() && It->second.hp() > 0 && M.hp() <= 0)
			Run->Deaths.insert({M.id(), M.generation()});
		Monsters[M.id()] = M;
	}
	if (P.final_chunk())
	{
		const uint64 Now = GetTickCount64();
		if (LastFrameAt)
			Run->SnapshotGapMs.push_back(double(Now - LastFrameAt));
		LastFrameAt = Now;
		LastSequence = P.sequence();
		HasWorld = true;
		for (auto It = Monsters.begin(); It != Monsters.end();)
			if (!SnapshotMembers.count(It->first))
				It = Monsters.erase(It);
			else
				++It;
	}
}

void BotSession::Receive(const Protocol::S_PVE_EVENT& P)
{
	const uint64 Now = GetTickCount64();
	if (P.type() == 6 && P.target_id() == Id)
		++Run->Hurt;
	if (P.actor_id() != Id)
		return;
	if (P.type() == 1)
	{
		++Run->Accepted;
		if (RequestedAt)
			Run->CastMs.push_back(double(Now - RequestedAt));
		Awaiting = false;
		CastUntil = Now + uint64(P.duration() * 1000) + 1500;
		PendingSkill = P.skill();
	}
	if (P.type() == 2)
	{
		++Run->Cancelled;
		Awaiting = false;
		CastUntil = 0;
		NextAction = Now + 250;
	}
	if (P.type() == 3)
	{
		++Run->Released;
		++Run->ProfessionReleases[Index % 4];
		if (P.skill() >= 1 && P.skill() <= 8)
		{
			++Run->SkillReleases[P.skill() - 1];
			Ready[P.skill()] = Now + Cooldowns[P.skill() - 1];
		}
		Ready[0] = Now + 1150;
		CastUntil = 0;
		Awaiting = false;
	}
	if (P.type() == 8)
	{
		Position = P.pos();
		Route.clear();
		PendingMoves.clear();
		Target = 0;
		CastUntil = 0;
		Awaiting = false;
		++Run->Respawns;
	}
}

void BotSession::SendMove(uint64 Now, bool InMoving)
{
	Position.set_object_id(Id);
	Position.set_state(InMoving ? Protocol::MOVE_STATE_RUN : Protocol::MOVE_STATE_IDLE);
	Protocol::C_MOVE P;
	P.mutable_info()->CopyFrom(Position);
	SendMessage(P);
	++Run->Moves;
	PendingMoves.push_back({Position, Now});
	while (PendingMoves.size() > 200)
		PendingMoves.pop_front();
	NextMove = Now + 100;
	Moving = InMoving;
}

void BotSession::Tick(uint64 Now, float Delta)
{
	if (!InGame || !IsConnected() || Run->Stopping)
		return;
	if (PortalReplyAt)
	{
		if (Now - PortalReplyAt < 5000)
			return;
		PortalReplyAt = 0;
	}
	if (ArenaPhase)
	{
		TickArena(Now, Delta);
		return;
	}
	if (!HasWorld)
		return;
	float GroundZ = 0;
	if (!Run->Ground.Height(Position.x(), Position.y(), GroundZ))
	{
		++Run->GroundBlocked;
		if (Moving)
			SendMove(Now, false);
		return;
	}
	if (std::abs(Position.z() - GroundZ) > .25f)
	{
		Position.set_z(GroundZ);
		++Run->GroundUpdates;
		if (!Moving)
			SendMove(Now, false);
	}
	if (Health <= 0)
	{
		if (Moving)
			SendMove(Now, false);
		return;
	}
	if (Awaiting || CastUntil > Now)
	{
		if (Moving)
			SendMove(Now, false);
		if (Awaiting && Now > RequestedAt + 2000)
		{
			Awaiting = false;
			NextAction = Now + 500;
		}
		return;
	}
	const bool Scattering = Now < ScatterUntil;
	if (Scattering)
	{
		Target = 0;
		Run->HuntTargets.erase(Id);
	}
	auto It = Monsters.find(Target);
	if (!Scattering && (It == Monsters.end() || It->second.hp() <= 0))
	{
		Target = 0;
		float Best = 1e30f;
		for (const auto& Pair : Monsters)
		{
			const auto& M = Pair.second;
			if (M.hp() <= 0 || M.max_hp() > 1000 || !Run->Allowed(M.pos()) || UnreachableUntil[M.id()] > Now)
				continue;
			const float Spread = (M.id() % Run->Count) == static_cast<uint64>(Index) ? 0.f : 3500.f;
			const bool Claimed = std::any_of(Run->HuntTargets.begin(), Run->HuntTargets.end(),
											 [&](const auto& Claim)
											 {
												 return Claim.first != Id && Claim.second == M.id();
											 });
			const float Score = Distance(Position, M.pos()) + Spread + (Claimed ? 6000.f : 0.f) +
								std::uniform_real_distribution<float>(0.f, 600.f)(Run->Random);
			if (Score < Best)
			{
				Best = Score;
				Target = M.id();
			}
		}
		Run->HuntTargets[Id] = Target;
		It = Monsters.find(Target);
		if (Target)
		{
			Route.clear();
			NextPlan = 0;
		}
	}
	const bool HasTarget = It != Monsters.end();
	Protocol::PosInfo Destination;
	if (HasTarget)
		Destination = It->second.pos();
	else
	{
		// AOI may contain no monsters after a hunt. Walk to another nearby nav node to find them.
		if (Route.empty())
		{
			if (Now < NextPlan)
				return;
			NextPlan = Now + 2000;
			if (Scattering)
			{
				const float Angle = float(Index) * 2.399963f;
				const float DesiredX = ScatterOrigin.x() + std::cos(Angle) * 3500.f,
							DesiredY = ScatterOrigin.y() + std::sin(Angle) * 3500.f;
				std::vector<std::pair<float, int>> Goals;
				for (int n = 0; n < Run->World.nodes_size(); ++n)
				{
					const auto& N = Run->World.nodes(n).pos();
					if (!Run->AllowedNodes[n] || Distance(Position, N) < 800.f)
						continue;
					Goals.push_back({std::hypot(N.x() - DesiredX, N.y() - DesiredY), n});
				}
				std::sort(Goals.begin(), Goals.end());
				for (size_t n = 0; n < std::min<size_t>(Goals.size(), 12); ++n)
				{
					const auto& Candidate = Run->World.nodes(Goals[n].second).pos();
					Route = Run->Path(Position, Candidate);
					if (!Route.empty())
					{
						Waypoint = 0;
						RouteGoal = Candidate;
						break;
					}
				}
			}
			for (int Attempt = 0; Route.empty() && Attempt < 40; ++Attempt)
			{
				const auto& Candidate =
					Run->World.nodes(std::uniform_int_distribution<int>(0, Run->World.nodes_size() - 1)(Run->Random))
						.pos();
				const float Range = Distance(Position, Candidate);
				if (Range < 600 || Range > 6000 || !Run->Allowed(Candidate))
					continue;
				Route = Run->Path(Position, Candidate);
				if (!Route.empty())
				{
					Waypoint = 0;
					RouteGoal = Candidate;
					break;
				}
			}
			if (Route.empty())
			{
				if (Moving)
					SendMove(Now, false);
				return;
			}
		}
		Destination = RouteGoal;
	}
	const bool Melee = ProfessionRules::IsMelee(Index % 4);
	const float StopRange = HasTarget ? (Melee ? 180.f : 850.f) : 20.f;
	const float D = Distance(Position, Destination);
	if (D > StopRange)
	{
		if (Now >= NextPlan && (Route.empty() || Distance(RouteGoal, Destination) > 350 || Waypoint >= Route.size()))
		{
			Route = Run->Path(Position, Destination);
			Waypoint = 0;
			RouteGoal = Destination;
			NextPlan = Now + 2000;
			if (Route.empty())
			{
				++Run->PathFailures;
				UnreachableUntil[Target] = Now + 30000;
				Target = 0;
				if (Moving)
					SendMove(Now, false);
				return;
			}
		}
		if (Route.empty())
		{
			if (Moving)
				SendMove(Now, false);
			return;
		}
		while (Waypoint + 1 < Route.size() && Distance(Position, Run->World.nodes(Route[Waypoint]).pos()) < 20)
			++Waypoint;
		auto Goal = Run->World.nodes(Route[std::min(Waypoint, Route.size() - 1)]).pos();
		if (Waypoint + 1 >= Route.size() && Distance(Goal, Destination) < 400)
		{
			Goal.set_x(Destination.x());
			Goal.set_y(Destination.y());
		}
		const float Length = Distance(Position, Goal);
		if (Length > 1)
		{
			const float Step = std::min(420.f * Delta, Length);
			float X = Position.x() + (Goal.x() - Position.x()) * Step / Length,
				  Y = Position.y() + (Goal.y() - Position.y()) * Step / Length;
			float AwayX = 0, AwayY = 0;
			for (const auto& Peer : PeerPositions)
			{
				float DX = Position.x() - Peer.second.x(), DY = Position.y() - Peer.second.y();
				float D = std::hypot(DX, DY);
				if (D >= 160.f)
					continue;
				if (D < 1.f)
				{
					float Angle = float(Index) * 2.39996f;
					DX = std::cos(Angle);
					DY = std::sin(Angle);
					D = 1.f;
				}
				const float Strength = (160.f - D) / 160.f;
				AwayX += DX / D * Strength;
				AwayY += DY / D * Strength;
			}
			const float Force = std::hypot(AwayX, AwayY);
			if (Force > 0.f)
			{
				const float Scale = 100.f * Delta / (std::max)(1.f, Force);
				const float SX = X + AwayX * Scale, SY = Y + AwayY * Scale;
				if (Run->Ground.Segment(Position.x(), Position.y(), SX, SY))
				{
					X = SX;
					Y = SY;
				}
			}
			float Z = 0;
			if (!Run->Ground.Height(X, Y, Z) || !Run->Ground.Segment(Position.x(), Position.y(), X, Y))
			{
				++Run->GroundBlocked;
				UnreachableUntil[Target] = Now + 10000;
				Target = 0;
				Route.clear();
				NextPlan = 0;
				if (Moving)
					SendMove(Now, false);
				return;
			}
			// Derive facing from the step before updating position; arrival at a waypoint is not a zero direction.
			Position.set_yaw(std::atan2(Y - Position.y(), X - Position.x()) * 57.29578f);
			Position.set_x(X);
			Position.set_y(Y);
			Position.set_z(Z);
			++Run->GroundUpdates;
			if (Now >= NextMove)
				SendMove(Now, true);
		}
		return;
	}
	if (!HasTarget)
	{
		Route.clear();
		if (Moving)
			SendMove(Now, false);
		return;
	}
	const auto& Enemy = It->second;
	const float PreviousYaw = Position.yaw();
	Position.set_yaw(std::atan2(Enemy.pos().y() - Position.y(), Enemy.pos().x() - Position.x()) * 57.29578f);
	if (Moving || std::abs(std::remainder(Position.yaw() - PreviousYaw, 360.f)) > .5f)
		SendMove(Now, false);
	if (Now < NextAction || Now < Ready[0])
		return;
	for (uint32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		uint32 Skill = (NextSkill + Attempt) % 8 + 1;
		if (Now < Ready[Skill] || Mana < 12 + (Skill - 1) * 6 || D > ProfessionRules::Range(Index % 4, Skill))
			continue;
		Protocol::C_PVE_REQUEST P;
		P.set_action(1);
		P.set_room_id(RoomId);
		P.set_actor_id(Id);
		P.set_target_id(Target);
		P.set_skill(Skill);
		SendMessage(P);
		++Run->Requests;
		RequestedAt = Now;
		PendingSkill = Skill;
		Awaiting = true;
		NextSkill = Skill % 8;
		NextAction = Now + 300;
		break;
	}
}

void BotSession::Leave()
{
	Run->HuntTargets.erase(Id);
	if (!IsConnected())
		return;
	if (InGame)
	{
		Protocol::C_LEAVE_GAME P;
		SendMessage(P);
	}
	InGame = false;
}

void BotSession::Receive(const Protocol::S_CHAT& InPacket)
{
	std::istringstream Input(InPacket.msg());
	std::string Prefix, Action;
	Input >> Prefix >> Action;
	if (Prefix != "ARENA1")
		return;
	const uint64 Now = GetTickCount64();
	if (Action == "CAST")
	{
		uint64 Actor = 0;
		uint32 Slot = 0;
		if (!(Input >> Actor >> Slot) || Actor != Id || Slot > 8)
			return;
		if (!Slot)
		{
			ArenaCastEnd = 0;
			return;
		}
		const uint64 Duration = Slot >= 7 ? 3000 : (Index % 4 == Protocol::PROFESSION_WARRIOR ? 700 : 420);
		ArenaCastEnd = Now + Duration + 120;
		ArenaReady[Slot] = Now + Duration + Cooldowns[Slot - 1];
		ArenaReady[0] = Now + Duration + 1150;
		return;
	}
	if (Action != "STATE")
		return;
	uint64 Serial = 0, Winner = 0;
	int Phase = 0;
	long long Remaining = 0;
	if (!(Input >> Serial >> Phase >> Remaining >> Winner))
		return;

	struct Fighter
	{
		uint64 Id = 0;
		int AI = 0, Skin = 0;
		float HP = 0, MP = 0;
		Protocol::PosInfo Pos;
	};

	Fighter Fighters[2];
	for (auto& F : Fighters)
	{
		float X, Y, Z, Yaw;
		if (!(Input >> F.Id >> F.AI >> F.Skin >> F.HP >> F.MP >> X >> Y >> Z >> Yaw))
			return;
		F.Pos.set_object_id(F.Id);
		F.Pos.set_x(X);
		F.Pos.set_y(Y);
		F.Pos.set_z(Z);
		F.Pos.set_yaw(Yaw);
	}
	int Side = Fighters[0].Id == Id ? 0 : Fighters[1].Id == Id ? 1 : -1;
	if (Side < 0)
		return;
	const bool Transition = Serial != ArenaSerial || Phase != ArenaPhase;
	if (Transition)
	{
		Run->HuntTargets.erase(Id);
		NextPlan = 0;
		NextMove = 0;
		NextAction = Now + 500;
		if (Phase == 0)
		{
			ScatterOrigin = Fighters[Side].Pos;
			ScatterUntil = Now + 12000;
		}
		Position = Fighters[Side].Pos;
		Route.clear();
		PendingMoves.clear();
		Target = 0;
		Moving = false;
		Awaiting = false;
		CastUntil = 0;
		ArenaCastEnd = 0;
		ArenaNextRequest = Now + 500;
		if (Serial != ArenaSerial)
		{
			ArenaReady.fill(0);
			Ready.fill(0);
		}
	}
	ArenaSerial = Serial;
	ArenaPhase = Phase;
	ArenaEnemy = Fighters[1 - Side].Pos;
	Health = Fighters[Side].HP;
	Mana = Fighters[Side].MP;
}

void BotSession::TickArena(uint64 Now, float Delta)
{
	// The dummy owns decisions and sends the same move/cast requests as a human.
	if (ArenaPhase != 3 || Health <= 0 || Now < ArenaCastEnd)
		return;
	const float D = Distance(Position, ArenaEnemy);
	Position.set_yaw(std::atan2(ArenaEnemy.y() - Position.y(), ArenaEnemy.x() - Position.x()) * 57.29578f);
	const float Stop = ProfessionRules::IsMelee(Index % 4) ? 170.f : 700.f;
	// Stop within a small arrival band; floating-point residue must not starve casting.
	if (D > Stop + 5.f)
	{
		const float Step = std::min(420.f * Delta, D - Stop);
		Position.set_x(Position.x() + (ArenaEnemy.x() - Position.x()) * Step / D);
		Position.set_y(Position.y() + (ArenaEnemy.y() - Position.y()) * Step / D);
		Position.set_z(744.f); // Server arena floor/capsule height, not field navigation.
		if (Now >= NextMove)
			SendMove(Now, true);
		return;
	}
	if (Moving)
		SendMove(Now, false);
	if (Now < ArenaReady[0] || Now < ArenaNextRequest)
		return;
	for (uint32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		uint32 Slot = (NextSkill + Attempt) % 8 + 1;
		if (Now < ArenaReady[Slot] || Mana < 12 + (Slot - 1) * 6 || D > ProfessionRules::Range(Index % 4, Slot))
			continue;
		Protocol::C_CHAT Packet;
		Packet.set_msg("ARENA1 CAST " + std::to_string(Slot));
		SendMessage(Packet);
		NextSkill = Slot % 8;
		ArenaNextRequest = Now + 700;
		break;
	}
}
