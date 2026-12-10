#include "pch.h"
#include "AIBrain.h"
#include "ProfessionRules.h"
#include "MapRoom.h"
#include <unordered_set>
#include <algorithm>
#include <cmath>
#undef min
#undef max

namespace
{
	float Dist(const Protocol::PosInfo& A, const Protocol::PosInfo& B)
	{
		return std::hypot(A.x() - B.x(), A.y() - B.y());
	}

	bool Safe(const Protocol::PosInfo& P)
	{
		return std::hypot(P.x() - 10400.f, P.y()) < 6200;
	}

	Protocol::PosInfo Point(float X, float Y, float Z = 0)
	{
		Protocol::PosInfo P;
		P.set_x(X);
		P.set_y(Y);
		P.set_z(Z);
		return P;
	}

	void Face(Protocol::PosInfo& P, const Protocol::PosInfo& Target)
	{
		if (Dist(P, Target) > 1)
			P.set_yaw(std::atan2(Target.y() - P.y(), Target.x() - P.x()) * 57.29578f);
	}
}

AIBrain::AIBrain()
{
	std::ifstream F(AIWire::DataPath(L"PveWorld.pb"), std::ios::binary);
	World.ParseFromIstream(&F);
	std::ifstream N(AIWire::DataPath(L"TownAI.pb"), std::ios::binary);
	Town.ParseFromIstream(&N);
	std::vector<int> Indices(World.nodes_size());
	for (int i = 0; i < World.nodes_size(); ++i)
		Indices[i] = i;
	SpatialNodes.reserve(Indices.size());
	SpatialRoot = BuildSpatialIndex(Indices, 0, static_cast<int>(Indices.size()), 0);
}

int AIBrain::BuildSpatialIndex(std::vector<int>& InIndices, int InBegin, int InEnd, int InDepth)
{
	if (InBegin >= InEnd)
		return -1;
	const int Axis = InDepth % 2, Middle = (InBegin + InEnd) / 2;
	auto Coordinate = [&](int Index)
	{
		const auto& P = World.nodes(Index).pos();
		return Axis ? P.y() : P.x();
	};
	std::nth_element(InIndices.begin() + InBegin, InIndices.begin() + Middle, InIndices.begin() + InEnd,
					 [&](int A, int B)
					 {
						 return Coordinate(A) == Coordinate(B) ? A < B : Coordinate(A) < Coordinate(B);
					 });
	const int NodeIndex = static_cast<int>(SpatialNodes.size());
	SpatialNodes.push_back({InIndices[Middle], -1, -1, Axis});
	const int Left = BuildSpatialIndex(InIndices, InBegin, Middle, InDepth + 1);
	const int Right = BuildSpatialIndex(InIndices, Middle + 1, InEnd, InDepth + 1);
	SpatialNodes[NodeIndex].Left = Left;
	SpatialNodes[NodeIndex].Right = Right;
	return NodeIndex;
}

void AIBrain::FindNearest(int InNode, const Protocol::PosInfo& InPosition, int& OutBest, float& OutDistance) const
{
	if (InNode < 0)
		return;
	const auto& Entry = SpatialNodes[InNode];
	const auto& P = World.nodes(Entry.Index).pos();
	const float Distance = Dist(P, InPosition) + std::abs(InPosition.z() - P.z()) * .3f;
	if (Distance < OutDistance || (Distance == OutDistance && (OutBest < 0 || Entry.Index < OutBest)))
	{
		OutDistance = Distance;
		OutBest = Entry.Index;
	}
	const float Delta = Entry.Axis ? InPosition.y() - P.y() : InPosition.x() - P.x();
	FindNearest(Delta < 0 ? Entry.Left : Entry.Right, InPosition, OutBest, OutDistance);
	// Axis distance is a lower bound on the original XY distance + weighted height metric.
	// Include ties to retain the old linear search's lowest-index result.
	if (std::abs(Delta) <= OutDistance)
		FindNearest(Delta < 0 ? Entry.Right : Entry.Left, InPosition, OutBest, OutDistance);
}

int AIBrain::Node(const Protocol::PosInfo& P) const
{
	int Best = -1;
	float Distance = 1e20f;
	FindNearest(SpatialRoot, P, Best, Distance);
	return Best;
}

Protocol::PosInfo AIBrain::Move(Memory& M, const Protocol::PosInfo& P, const Protocol::PosInfo& Target, float Speed,
								float Height, float Dt, uint64 Now)
{
	if (MapRoomForX(P.x()) != MapRoomForX(Target.x()))
		return P;
	if (MapRoomForX(P.x()) != 1)
	{
		auto Result = P;
		const float Distance = Dist(P, Target);
		if (Distance < 1)
			return Result;
		const float Alpha = std::min(1.f, Speed * Dt / Distance);
		Face(Result, Target);
		Result.set_x(P.x() + (Target.x() - P.x()) * Alpha);
		Result.set_y(P.y() + (Target.y() - P.y()) * Alpha);
		return Result;
	}
	const int Goal = Node(Target);
	if (Goal < 0)
		return P;
	if (Goal != M.Goal || (M.Path.empty() && Now >= M.PathAt))
	{
		M.PathAt = Now + 1000;
		M.Goal = Goal;
		M.Path.clear();
		M.Waypoint = 0;
		M.PathValid = false;
		int Origin = Node(P);
		if (Origin < 0)
			return P;
		auto& Cost = SearchCosts;
		auto& Parent = SearchParents;
		auto& Closed = SearchClosed;
		Cost.assign(World.nodes_size(), 1e20f);
		Parent.assign(World.nodes_size(), -1);
		Closed.assign(World.nodes_size(), false);
		SearchHeap.clear();
		const auto Compare = std::greater<std::pair<float, int>>{};
		auto Push = [&](float Priority, int Index)
		{
			SearchHeap.emplace_back(Priority, Index);
			std::push_heap(SearchHeap.begin(), SearchHeap.end(), Compare);
		};
		Cost[Origin] = 0;
		Push(0, Origin);
		int Examined = 0;
		while (!SearchHeap.empty() && Examined < 6000)
		{
			std::pop_heap(SearchHeap.begin(), SearchHeap.end(), Compare);
			const int N = SearchHeap.back().second;
			SearchHeap.pop_back();
			if (Closed[N])
				continue;
			++Examined;
			Closed[N] = true;
			if (N == Goal)
				break;
			for (uint32 Next : World.nodes(N).neighbors())
			{
				if (Next >= static_cast<uint32>(World.nodes_size()))
					continue;
				float C = Cost[N] + Dist(World.nodes(N).pos(), World.nodes(Next).pos());
				if (C >= Cost[Next])
					continue;
				Cost[Next] = C;
				Parent[Next] = N;
				Push(C + Dist(World.nodes(Next).pos(), World.nodes(Goal).pos()), Next);
			}
		}
		if (!Closed[Goal])
			return P;
		for (int N = Goal; N != Origin && N >= 0; N = Parent[N])
			M.Path.push_back(N);
		std::reverse(M.Path.begin(), M.Path.end());
		M.PathValid = true;
	}
	if (!M.PathValid)
		return P;
	auto Result = P;
	float Remaining = std::max(0.f, Speed * Dt);
	// Consume the full movement budget across short edges, without a stopped tick at each node.
	for (size_t Step = 0; Step <= M.Path.size() && Remaining > 0.f; ++Step)
	{
		const bool OnPath = M.Waypoint < M.Path.size();
		const int Ground = OnPath ? M.Path[M.Waypoint] : Goal;
		auto Destination = World.nodes(Ground).pos();
		if (!OnPath && Dist(Target, Destination) < 290)
		{
			Destination.set_x(Target.x());
			Destination.set_y(Target.y());
		}
		Destination.set_z(World.nodes(Ground).pos().z() + Height);
		const float Distance = Dist(Result, Destination);
		if (Distance < .01f)
		{
			if (OnPath)
			{
				++M.Waypoint;
				continue;
			}
			break;
		}
		Face(Result, Destination);
		const float Travel = std::min(Remaining, Distance), Alpha = Travel / Distance;
		Result.set_x(Result.x() + (Destination.x() - Result.x()) * Alpha);
		Result.set_y(Result.y() + (Destination.y() - Result.y()) * Alpha);
		// Height must progress along the same segment as XY, not approach a distant node early.
		Result.set_z(Result.z() + (Destination.z() - Result.z()) * Alpha);
		Remaining -= Travel;
		if (Travel >= Distance && OnPath)
			++M.Waypoint;
		else
			break;
	}
	return Result;
}

void AIBrain::ThinkMonster(const AIProtocol::MonsterInput& In, const AIProtocol::WorldFrame& F,
						   AIProtocol::Decision& Out)
{
	const auto& S = In.state();
	const auto& C = In.config();
	auto& M = Monsters[S.id()];
	Out.set_id(S.id());
	Out.set_kind(0);
	Out.set_generation(S.generation());
	Out.mutable_pos()->CopyFrom(S.pos());
	if (M.Generation != S.generation())
	{
		M = Memory{};
		M.Generation = S.generation();
	}
	if (S.hp() <= 0 || In.charging())
		return;
	const Protocol::PartyActor* Target = nullptr;
	float Best = 1e20f;
	for (const auto& Entry : F.actors())
	{
		const auto& A = Entry.actor();
		if (A.hp() <= 0 || Entry.arena() || Safe(A.pos()) || (A.ai() && !A.leader_id()))
			continue;
		float D = Dist(A.pos(), S.pos());
		if (Dist(A.pos(), C.entity().pos()) > (C.boss() ? C.arena() : C.leash()))
			continue;
		if (D < (C.boss() ? C.arena() : C.detection()) && D < Best)
		{
			Best = D;
			Target = &A;
		}
	}
	if (!Target)
	{
		if (!M.Empty)
			M.Empty = F.now();
		if (C.boss())
		{
			if (F.now() > M.Empty + 4000)
				Out.set_action(AIProtocol::RESET);
			return;
		}
		bool Visible = false;
		for (const auto& A : F.actors())
			if (!A.actor().ai() && Dist(A.actor().pos(), C.entity().pos()) < 5000)
				Visible = true;
		if (Visible && F.now() >= M.Next)
		{
			const float Angle = (Random() % 6283) / 1000.f, Radius = 250.f + Random() % 650;
			auto Desired = Point(C.entity().pos().x() + std::cos(Angle) * Radius,
								 C.entity().pos().y() + std::sin(Angle) * Radius, C.entity().pos().z());
			int N = Node(Desired);
			M.Destination = C.entity().pos();
			if (N >= 0 && Dist(World.nodes(N).pos(), C.entity().pos()) < 1000 && !Safe(World.nodes(N).pos()))
				M.Destination = World.nodes(N).pos();
			M.Next = F.now() + 5000 + Random() % 4000;
		}
		const auto& Destination = Visible && M.Next ? M.Destination : C.entity().pos();
		if (Dist(S.pos(), Destination) > 80)
		{
			Out.mutable_pos()->CopyFrom(Move(M, S.pos(), Destination, C.speed(), C.capsule() + 4, F.dt(), F.now()));
			Out.set_action(AIProtocol::MOVE);
		}
		return;
	}
	M.Empty = 0;
	Out.set_target(Target->actor_id());
	if (F.now() < In.ready())
		return;
	float Reach = C.boss() == 1 ? 900 : C.boss() == 2 ? 580 : C.reach();
	bool Melee = !C.boss() || (C.boss() != 3 && In.step() % 2 == 0);
	if (Melee && Best > Reach)
	{
		Out.mutable_pos()->CopyFrom(Move(M, S.pos(), Target->pos(), C.speed(), C.capsule() + 4, F.dt(), F.now()));
		Out.set_action(AIProtocol::MOVE);
	}
	else
	{
		Out.set_action(AIProtocol::ATTACK);
		Out.set_skill(C.boss() == 3 ? 10 + In.step() % 5
					  : C.boss()	? (In.step() % 6 % 2 == 0 ? 1
									   : In.step() % 6 == 1	  ? 2
									   : In.step() % 6 == 3	  ? 3
															  : 4)
									: 0);
		Face(*Out.mutable_pos(), Target->pos());
	}
}

void AIBrain::ThinkActor(const AIProtocol::ActorInput& In, const AIProtocol::WorldFrame& F, AIProtocol::Decision& Out)
{
	const auto& A = In.actor();
	auto& M = Actors[A.actor_id()];
	Out.set_id(A.actor_id());
	Out.set_kind(1);
	Out.mutable_pos()->CopyFrom(A.pos());
	if (A.hp() <= 0)
		return;
	if (!M.Generation || MapRoomForX(M.Home.x()) != MapRoomForX(A.pos().x()))
	{
		M = Memory{};
		M.Generation = 1;
		M.Home = A.pos();
		int N = MapRoomForX(A.pos().x()) == 1 ? Node(A.pos()) : -1;
		if (N >= 0)
		{
			M.Home = World.nodes(N).pos();
			M.Home.set_z(M.Home.z() + 100);
		}
		M.Destination = M.Home;
	}
	if (In.casting())
		return;
	const Protocol::PartyActor* Leader = nullptr;
	const Protocol::PosInfo* Enemy = nullptr;
	uint64 TargetId = 0;
	float Best = 1e20f;
	float Radius = 0;
	for (const auto& P : F.actors())
		if (P.actor().actor_id() == (In.arena() ? In.opponent() : A.leader_id()))
		{
			if (In.arena())
			{
				Enemy = &P.actor().pos();
				TargetId = P.actor().actor_id();
				Best = Dist(A.pos(), *Enemy);
			}
			else
				Leader = &P.actor();
		}
	if (In.arena() && !In.can_act())
		return;
	if (Leader)
	{
		for (const auto& Mob : F.monsters())
			if (Mob.state().hp() > 0 && Dist(Leader->pos(), Mob.state().pos()) < 1800)
			{
				float D = Dist(A.pos(), Mob.state().pos()) + float((Mob.state().id() + A.skin()) % 3) * 120;
				if (D < Best)
				{
					Best = D;
					Enemy = &Mob.state().pos();
					TargetId = Mob.state().id();
					Radius = Mob.config().capsule() * .6f;
				}
			}
	}
	auto Anchor = Leader ? Leader->pos() : M.Home;
	if (Leader && Dist(A.pos(), Anchor) > 2200)
	{
		Enemy = nullptr;
		M.Destination = Anchor;
	}
	if (Enemy)
	{
		Face(*Out.mutable_pos(), *Enemy);
		float Range = A.skin() == 2 ? 210.f : A.skin() == 3 ? 175.f : 1000.f;
		if (Dist(A.pos(), *Enemy) > Range + Radius)
		{
			auto Goal = *Enemy;
			if (In.arena())
			{
				float D = Dist(A.pos(), Goal), Step = std::min(300.f * F.dt(), std::max(0.f, D - Range));
				auto P = A.pos();
				P.set_x(P.x() + (Goal.x() - P.x()) * Step / std::max(1.f, D));
				P.set_y(P.y() + (Goal.y() - P.y()) * Step / std::max(1.f, D));
				Face(P, Goal);
				Out.mutable_pos()->CopyFrom(P);
			}
			else
				Out.mutable_pos()->CopyFrom(Move(M, A.pos(), Goal, 420.f, 100, F.dt(), F.now()));
			Out.set_action(AIProtocol::MOVE);
			return;
		}
		if (F.now() >= M.Next)
		{
			for (int Attempt = 0; Attempt < 8; ++Attempt)
			{
				uint32 Skill = (M.Skill + Attempt) % 8 + 1;
				if (In.ready_size() > int(Skill) && In.ready(Skill) > F.now())
					continue;
				if (In.ready_size() > 0 && In.ready(0) > F.now())
					continue;
				if (A.mp() < 12 + (Skill - 1) * 6 ||
					Dist(A.pos(), *Enemy) > ProfessionRules::Range(A.skin(), Skill) + Radius)
					continue;
				Out.set_action(AIProtocol::ATTACK);
				Out.set_target(TargetId);
				Out.set_skill(Skill);
				M.Skill = Skill % 8;
				M.Next = F.now() + 1600;
				break;
			}
		}
		return;
	}
	if (In.arena())
		return;
	if (F.now() >= M.Next || (Leader && Dist(M.Destination, Anchor) > 900))
	{
		float Angle = (Random() % 6283) / 1000.f, RadiusW = Leader ? 350.f : float(600 + Random() % 2000);
		M.Destination =
			Point(Anchor.x() + std::cos(Angle) * RadiusW, Anchor.y() + std::sin(Angle) * RadiusW, Anchor.z());
		M.Next = F.now() + 4000 + Random() % 4000;
	}
	if (Leader && Dist(A.pos(), Anchor) > 2200)
		M.Destination = Anchor;
	auto P = Move(M, A.pos(), M.Destination, Leader ? 420.f : 260.f, 100, F.dt(), F.now());
	if (std::hypot(P.x() - 13200.f, P.y() - 1100.f) < 2500)
		return;
	Out.mutable_pos()->CopyFrom(P);
	Out.set_action(AIProtocol::MOVE);
}

void AIBrain::ThinkResident(const Protocol::NpcEntity& N, const AIProtocol::WorldFrame& F, AIProtocol::Decision& Out)
{
	Out.set_id(N.id());
	Out.set_kind(2);
	Out.mutable_pos()->CopyFrom(N.pos());
	if (!N.id() || N.id() > uint64(Town.residents_size()))
		return;
	const auto& Def = Town.residents(int(N.id() - 1));
	if (!Def.routes_size())
		return;
	auto& M = Residents[N.id()];
	if (!M.Generation)
	{
		M.Generation = 1;
		float Best = 1e20f;
		for (int r = 0; r < Def.routes_size(); ++r)
			for (int i = 0; i < Def.routes(r).points_size(); ++i)
			{
				float D = Dist(N.pos(), Def.routes(r).points(i));
				if (D < Best)
				{
					Best = D;
					M.Route = r;
					M.Waypoint = i;
				}
			}
	}
	if (F.now() < M.Next)
		return;
	const auto& Route = Def.routes(M.Route % Def.routes_size());
	if (!Route.points_size())
		return;
	if (M.Waypoint >= size_t(Route.points_size()))
	{
		M.Waypoint = 0;
		M.Route = int(Random() % Def.routes_size());
		M.Skill = Random() % 5;
		M.Next = F.now() + 2000 + Random() % 5000;
		return;
	}
	const auto& Goal = Route.points(int(M.Waypoint));
	float D = Dist(N.pos(), Goal);
	if (D < 12)
	{
		++M.Waypoint;
		return;
	}
	float Alpha = std::min(1.f, (N.role() == 1 ? 150.f : M.Skill == 1 ? 330.f : 135.f) * F.dt() / D);
	auto P = N.pos();
	Face(P, Goal);
	P.set_x(P.x() + (Goal.x() - P.x()) * Alpha);
	P.set_y(P.y() + (Goal.y() - P.y()) * Alpha);
	P.set_z(P.z() + (Goal.z() - P.z()) * Alpha);
	Out.mutable_pos()->CopyFrom(P);
	Out.set_action(AIProtocol::MOVE);
}

AIProtocol::DecisionFrame AIBrain::Think(const AIProtocol::WorldFrame& F)
{
	std::unordered_set<uint64> Present;
	for (const auto& A : F.actors())
		if (A.actor().ai())
			Present.insert(A.actor().actor_id());
	for (auto It = Actors.begin(); It != Actors.end();)
		if (!Present.count(It->first))
			It = Actors.erase(It);
		else
			++It;
	AIProtocol::DecisionFrame Result;
	Result.set_frame(F.frame());
	for (uint32 RoomId = 1; RoomId <= 3; ++RoomId)
	{
		AIProtocol::WorldFrame Local;
		Local.set_frame(F.frame());
		Local.set_now(F.now());
		Local.set_dt(F.dt());
		for (const auto& M : F.monsters())
			if (MapRoomForX(M.config().entity().pos().x()) == RoomId)
				Local.add_monsters()->CopyFrom(M);
		for (const auto& A : F.actors())
			if (MapRoomForX(A.actor().pos().x()) == RoomId)
				Local.add_actors()->CopyFrom(A);
		for (const auto& M : Local.monsters())
		{
			auto* Decision = Result.add_decisions();
			ThinkMonster(M, Local, *Decision);
			if (Decision->action() == AIProtocol::MOVE &&
				(MapRoomForX(Decision->pos().x()) != RoomId || Safe(Decision->pos())))
			{
				Decision->mutable_pos()->CopyFrom(M.state().pos());
				Decision->clear_action();
			}
		}
		for (const auto& A : Local.actors())
			if (A.actor().ai())
				ThinkActor(A, Local, *Result.add_decisions());
	}
	for (const auto& N : F.npcs())
		ThinkResident(N, F, *Result.add_decisions());
	ThinkProjectiles(F, Result);
	return Result;
}

void AIBrain::ThinkProjectiles(const AIProtocol::WorldFrame& F, AIProtocol::DecisionFrame& Out)
{
	std::unordered_set<uint64> Present;
	for (const auto& Input : F.projectiles())
	{
		if (!Input.id() || !Present.insert(Input.id()).second)
			continue;
		auto [It, Inserted] = Projectiles.try_emplace(Input.id());
		auto& Shot = It->second;
		if (Inserted)
		{
			Shot.position = Input.origin();
			Shot.target = Input.target();
			Shot.updated = Input.launched();
		}
		if (Shot.result == AIProtocol::MOVE)
		{
			if (F.now() >= Input.expires() || F.now() < Shot.updated)
				Shot.result = AIProtocol::RESET;
			else
			{
				const auto Start = Shot.position;
				const auto& Target = Input.target();
				const double DX = Target.x() - Start.x(), DY = Target.y() - Start.y(), DZ = Target.z() - Start.z();
				const double Length = std::sqrt(DX * DX + DY * DY + DZ * DZ);
				const double Step = std::max(0.f, Input.speed()) * double(F.now() - Shot.updated) * .001;
				const double Alpha = Input.travel_ms()
										 ? std::clamp(double(F.now() - Input.launched()) / Input.travel_ms(), 0., 1.)
									 : Length > 0 ? std::min(1., Step / Length)
												  : 1.;
				auto End = Start;
				if (Input.travel_ms())
				{
					End.set_x(Input.origin().x() + (Target.x() - Input.origin().x()) * Alpha);
					End.set_y(Input.origin().y() + (Target.y() - Input.origin().y()) * Alpha);
					End.set_z(Input.origin().z() + (Target.z() - Input.origin().z()) * Alpha);
				}
				else
				{
					End.set_x(Start.x() + DX * Alpha);
					End.set_y(Start.y() + DY * Alpha);
					End.set_z(Start.z() + DZ * Alpha);
				}
				// Swept relative segment against the moving target sphere; no endpoint tunnelling.
				const double AX = Start.x() - Shot.target.x(), AY = Start.y() - Shot.target.y(),
							 AZ = Start.z() - Shot.target.z();
				const double VX = (End.x() - Target.x()) - AX, VY = (End.y() - Target.y()) - AY,
							 VZ = (End.z() - Target.z()) - AZ;
				const double V2 = VX * VX + VY * VY + VZ * VZ;
				const double T = V2 > 1e-9 ? std::clamp(-(AX * VX + AY * VY + AZ * VZ) / V2, 0., 1.) : 0.;
				const double X = AX + VX * T, Y = AY + VY * T, Z = AZ + VZ * T;
				if (X * X + Y * Y + Z * Z <= Input.radius() * Input.radius())
				{
					Shot.result = AIProtocol::ATTACK;
					End.set_x(Start.x() + (End.x() - Start.x()) * T);
					End.set_y(Start.y() + (End.y() - Start.y()) * T);
					End.set_z(Start.z() + (End.z() - Start.z()) * T);
				}
				Shot.position = End;
				Shot.target = Target;
				Shot.updated = F.now();
			}
		}
		auto* D = Out.add_decisions();
		D->set_id(Input.id());
		D->set_kind(3);
		D->set_action(Shot.result);
		D->mutable_pos()->CopyFrom(Shot.position);
	}
	for (auto It = Projectiles.begin(); It != Projectiles.end();)
		if (!Present.count(It->first))
			It = Projectiles.erase(It);
		else
			++It;
}
