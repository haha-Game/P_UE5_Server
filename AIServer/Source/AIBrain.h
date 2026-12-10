#pragma once
#include "AIProtocol.pb.h"
#include <unordered_map>
#include <random>

class AIBrain
{
public:
	AIBrain();
	AIProtocol::DecisionFrame Think(const AIProtocol::WorldFrame& InFrame);

	bool Ready() const
	{
		return World.nodes_size() > 0 && Town.residents_size() > 0;
	}

private:
	struct Projectile
	{
		Protocol::PosInfo position, target;
		uint64 updated = 0;
		AIProtocol::Action result = AIProtocol::MOVE;
	};

	std::unordered_map<uint64, Projectile> Projectiles;
	void ThinkProjectiles(const AIProtocol::WorldFrame& InFrame, AIProtocol::DecisionFrame& Out);

	struct Memory
	{
		bool PathValid = false;
		uint64 Generation = 0, Next = 0, Empty = 0, PathAt = 0;
		uint32 Skill = 0;
		int Goal = -1;
		size_t Waypoint = 0;
		std::vector<int> Path;
		Protocol::PosInfo Home, Destination;
		int Route = 0;
	};

	Protocol::PveWorldData World;
	AIProtocol::TownData Town;
	std::unordered_map<uint64, Memory> Monsters, Actors, Residents;
	std::mt19937 Random{74193};

	struct SpatialNode
	{
		int Index = -1, Left = -1, Right = -1, Axis = 0;
	};

	std::vector<SpatialNode> SpatialNodes;
	// Reused only by this AIWorld's serialized job queue.
	std::vector<float> SearchCosts;
	std::vector<int> SearchParents;
	std::vector<bool> SearchClosed;
	std::vector<std::pair<float, int>> SearchHeap;
	int SpatialRoot = -1;
	int BuildSpatialIndex(std::vector<int>& InIndices, int InBegin, int InEnd, int InDepth);
	void FindNearest(int InNode, const Protocol::PosInfo& InPosition, int& OutBest, float& OutDistance) const;
	int Node(const Protocol::PosInfo& InPosition) const;
	Protocol::PosInfo Move(Memory& InMemory, const Protocol::PosInfo& InPosition, const Protocol::PosInfo& InTarget,
						   float InSpeed, float InHeight, float InDelta, uint64 InNow);
	void ThinkMonster(const AIProtocol::MonsterInput& InMonster, const AIProtocol::WorldFrame& InFrame,
					  AIProtocol::Decision& Out);
	void ThinkActor(const AIProtocol::ActorInput& InActor, const AIProtocol::WorldFrame& InFrame,
					AIProtocol::Decision& Out);
	void ThinkResident(const Protocol::NpcEntity& InNpc, const AIProtocol::WorldFrame& InFrame,
					   AIProtocol::Decision& Out);
};
