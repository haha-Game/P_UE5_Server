#include "pch.h"
#include "Room.h"
#include "Player.h"
#include "GameSession.h"
#include <cmath>

namespace
{
	constexpr float EnterRadius = 6000.f;
	constexpr float ExitRadius = 7000.f;
	constexpr float CellSize = 3500.f;

	uint64 Cell(int X, int Y)
	{
		return (uint64(uint32(X)) << 32) | uint32(Y);
	}

	int Coordinate(float Value)
	{
		return static_cast<int>(std::floor(Value / CellSize));
	}
}

bool Room::IsActorVisible(uint64 InObserver, uint64 InActor) const
{
	if (InObserver == InActor)
		return true;
	auto It = Interests.find(InObserver);
	return It != Interests.end() && (It->second.Players.count(InActor) || It->second.Actors.count(InActor));
}

bool Room::IsMonsterVisible(uint64 InObserver, uint64 InMonster) const
{
	auto It = Interests.find(InObserver);
	return It != Interests.end() && It->second.Monsters.count(InMonster) != 0;
}

void Room::BroadcastVisible(SendBufferRef InBuffer, uint64 InActor, uint64 InExcept)
{
	for (const auto& Pair : _objects)
	{
		if (Pair.first == InExcept || ActorMapRoom(Pair.first) != _roomId || !IsActorVisible(Pair.first, InActor))
			continue;
		if (auto Player = dynamic_pointer_cast<class Player>(Pair.second))
			if (auto Session = Player->session.lock())
				Session->Send(InBuffer);
	}
}

void Room::RemoveAoiPlayer(uint64 InId)
{
	Interests.erase(InId);
	Protocol::S_DESPAWN Gone;
	Gone.add_object_ids(InId);
	auto Buffer = ServerPacketHandler::MakeSendBuffer(Gone);
	for (auto& Pair : Interests)
		if (Pair.second.Players.erase(InId))
		{
			auto It = _objects.find(Pair.first);
			if (It == _objects.end())
				continue;
			if (auto Player = dynamic_pointer_cast<class Player>(It->second))
				if (auto Session = Player->session.lock())
					Session->Send(Buffer);
		}
}

struct RegionAoiRow
{
	uint64 Id = 0;
	Protocol::PosInfo Position;
	std::unordered_set<uint64> Players, Actors, Monsters;
};

struct RegionAoiResult
{
	uint64 Frame = 0;
	int Region = 0;
	std::vector<RegionAoiRow> Rows;
};

struct RegionAoiSnapshot
{
	struct Entity
	{
		uint64 Id;
		int Kind;
		Protocol::PosInfo Position;
	};

	uint64 Frame = 0;
	std::unordered_map<uint64, std::vector<Entity>> Grid;
	std::array<std::vector<RegionAoiRow>, RegionGrid::Count> Observers;
};

void Room::RefreshAoi()
{
	if (_stopping || AoiPending || _objects.empty())
		return;
	auto Snapshot = std::make_shared<RegionAoiSnapshot>();
	Snapshot->Frame = ++AoiFrame;
	auto Add = [&](uint64 Id, int Kind, const Protocol::PosInfo& P)
	{
		Snapshot->Grid[Cell(Coordinate(P.x()), Coordinate(P.y()))].push_back({Id, Kind, P});
	};
	for (const auto& Pair : _objects)
		if (ActorMapRoom(Pair.first) == _roomId)
			Add(Pair.first, 0, *Pair.second->posInfo);
	for (const auto& Pair : _partyActors)
		if (Pair.second.ai() && ActorMapRoom(Pair.first) == _roomId)
			Add(Pair.first, 1, Pair.second.pos());
	for (const auto& Monster : _pveMobs)
		if (Monster)
			Add(Monster->state.id(), 2, Monster->state.pos());
	for (const auto& Pair : _objects)
	{
		if (ActorMapRoom(Pair.first) != _roomId)
			continue;
		auto Player = dynamic_pointer_cast<class Player>(Pair.second);
		auto Session = Player ? Player->session.lock() : nullptr;
		if (!Session)
			continue;
		const auto& P = *Pair.second->posInfo;
		const int Region = _mapType == EMapRoom::DesertField ? RegionGrid::Index(P.x(), P.y()) : 0;
		RegionAoiRow Row;
		Row.Id = Pair.first;
		Row.Position = P;
		if (auto Old = Interests.find(Row.Id); Old != Interests.end())
		{
			Row.Players = Old->second.Players;
			Row.Actors = Old->second.Actors;
			Row.Monsters = Old->second.Monsters;
		}
		Snapshot->Observers[Region].push_back(std::move(Row));
	}
	AoiPending = Snapshot->Frame;
	AoiCompleted = 0;
	std::shared_ptr<const RegionAoiSnapshot> ReadOnly = Snapshot;
	std::weak_ptr<Room> Weak = GetRoomRef();
	for (int Region = 0; Region < RegionGrid::Count; ++Region)
	{
		if (!RegionGrid::IsActive(Region))
			continue;
		Regions[Region]->DoAsync(
			&RegionQueue::Run,
			CallbackType(
				[Weak, ReadOnly, Region]
				{
					auto Result = std::make_shared<RegionAoiResult>();
					Result->Frame = ReadOnly->Frame;
					Result->Region = Region;
					for (const auto& Observer : ReadOnly->Observers[Region])
					{
						RegionAoiRow Row;
						Row.Id = Observer.Id;
						Row.Position = Observer.Position;
						const auto& P = Observer.Position;
						// Region borders do not clip AOI: observers still query neighboring grid cells.
						for (int X = Coordinate(P.x() - ExitRadius); X <= Coordinate(P.x() + ExitRadius); ++X)
							for (int Y = Coordinate(P.y() - ExitRadius); Y <= Coordinate(P.y() + ExitRadius); ++Y)
							{
								auto It = ReadOnly->Grid.find(Cell(X, Y));
								if (It == ReadOnly->Grid.end())
									continue;
								for (const auto& Candidate : It->second)
								{
									if (Candidate.Kind == 0 && Candidate.Id == Observer.Id)
										continue;
									const auto& Previous = Candidate.Kind == 0	 ? Observer.Players
														   : Candidate.Kind == 1 ? Observer.Actors
																				 : Observer.Monsters;
									const float Radius = Previous.count(Candidate.Id) ? ExitRadius : EnterRadius;
									const auto& Q = Candidate.Position;
									const float DX = P.x() - Q.x(), DY = P.y() - Q.y(), DZ = P.z() - Q.z();
									if (DX * DX + DY * DY + DZ * DZ > Radius * Radius)
										continue;
									auto& Target = Candidate.Kind == 0	 ? Row.Players
												   : Candidate.Kind == 1 ? Row.Actors
																		 : Row.Monsters;
									Target.insert(Candidate.Id);
								}
							}
						Result->Rows.push_back(std::move(Row));
					}
					if (auto Owner = Weak.lock())
						Owner->DoAsync(&Room::ApplyRegionAoi, Result);
				}));
	}
}

void Room::ApplyRegionAoi(std::shared_ptr<RegionAoiResult> Result)
{
	if (_stopping || Result->Frame != AoiPending)
		return;
	AoiResults[Result->Region] = std::move(Result);
	if (++AoiCompleted != RegionGrid::ActiveCount)
		return;
	AoiPending = 0;
	for (auto& Region : AoiResults)
	{
		if (!Region)
			continue;
		for (auto& Row : Region->Rows)
		{
			auto It = _objects.find(Row.Id);
			if (It == _objects.end() || ActorMapRoom(Row.Id) != _roomId)
				continue;
			auto Player = dynamic_pointer_cast<class Player>(It->second);
			auto Session = Player ? Player->session.lock() : nullptr;
			if (!Session)
				continue;
			// Membership can change while the immutable snapshot is being processed.
			for (auto P = Row.Players.begin(); P != Row.Players.end();)
				if (!_objects.count(*P) || ActorMapRoom(*P) != _roomId)
					P = Row.Players.erase(P);
				else
					++P;
			for (auto P = Row.Actors.begin(); P != Row.Actors.end();)
				if (!_partyActors.count(*P) || ActorMapRoom(*P) != _roomId)
					P = Row.Actors.erase(P);
				else
					++P;
			auto& Old = Interests[Row.Id];
			Protocol::S_DESPAWN Gone;
			Protocol::S_SPAWN Spawn;
			for (uint64 Id : Old.Players)
				if (!Row.Players.count(Id))
					Gone.add_object_ids(Id);
			for (uint64 Id : Row.Players)
				if (!Old.Players.count(Id))
					Spawn.add_players()->CopyFrom(*_objects.at(Id)->objectInfo);
			std::vector<uint64> NewMonsters;
			for (uint64 Id : Row.Monsters)
				if (!Old.Monsters.count(Id))
					NewMonsters.push_back(Id);
			const bool Changed = Row.Monsters != Old.Monsters;
			Old.Players = std::move(Row.Players);
			Old.Actors = std::move(Row.Actors);
			Old.Monsters = std::move(Row.Monsters);
			if (Gone.object_ids_size())
				Session->Send(ServerPacketHandler::MakeSendBuffer(Gone));
			if (Spawn.players_size())
				Session->Send(ServerPacketHandler::MakeSendBuffer(Spawn));
			if (Changed && _pveSubscribers.count(Row.Id))
				SendPveSnapshot(Row.Id);
			if (_pveSubscribers.count(Row.Id))
				for (uint64 Id : NewMonsters)
					ReplayPveHazards(Row.Id, Id);
		}
		Region.reset();
	}
}
