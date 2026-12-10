#include "pch.h"
#include "RoomManager.h"
#include "Room.h"
#include <algorithm>
#include <mutex>

RoomManager GRoomManager;

void RoomManager::Initialize(std::shared_ptr<IocpCore> InCore)
{
	if (!InCore)
		return;
	{
		std::unique_lock Guard(RoomsMutex);
		if (!Core)
			Core = std::move(InCore);
	}
	CreateRoom(EMapRoom::DesertField);
	CreateRoom(EMapRoom::SunTemple);
}

std::shared_ptr<Room> RoomManager::CreateRoom(EMapRoom InMap)
{
	// Current map definitions still use the existing three streamed regions.
	// Additional map types need their spawn/routing definition before becoming playable.
	if (InMap != EMapRoom::DesertField && InMap != EMapRoom::SunTemple)
		return nullptr;
	const uint32_t RoomId = static_cast<uint32_t>(InMap);
	std::shared_ptr<Room> Created;
	{
		std::unique_lock Guard(RoomsMutex);
		if (auto Found = Rooms.find(RoomId); Found != Rooms.end())
			return Found->second;
		if (!Core)
			return nullptr;
		Created = std::make_shared<Room>(RoomId, InMap);
		Created->InitializeAI(Core);
		Rooms.emplace(RoomId, Created);
	}
	// Never execute a room job while holding the registry lock.
	Created->DoAsync(&Room::UpdateTick);
	return Created;
}

std::shared_ptr<Room> RoomManager::FindRoom(uint32_t InRoomId) const
{
	std::shared_lock Guard(RoomsMutex);
	const auto Found = Rooms.find(InRoomId);
	return Found != Rooms.end() ? Found->second : nullptr;
}

std::vector<std::shared_ptr<Room>> RoomManager::GetRoomsSnapshot() const
{
	std::vector<std::shared_ptr<Room>> Result;
	{
		std::shared_lock Guard(RoomsMutex);
		Result.reserve(Rooms.size());
		for (const auto& Entry : Rooms)
			Result.push_back(Entry.second);
	}
	std::sort(Result.begin(), Result.end(),
			  [](const auto& A, const auto& B)
			  {
				  return A->GetId() < B->GetId();
			  });
	return Result;
}

std::shared_ptr<Room> RoomManager::AcquireDestination(EMapRoom InMap, uint64_t InPartyKey)
{
	if (InMap != EMapRoom::FinalSanctum)
		return FindRoom(static_cast<uint32_t>(InMap));
	if (!InPartyKey)
		return nullptr;
	std::shared_ptr<Room> Result;
	{
		std::unique_lock Guard(RoomsMutex);
		if (auto It = BossRoomsByParty.find(InPartyKey); It != BossRoomsByParty.end())
		{
			Result = Rooms.at(It->second);
			++PendingArrivals[It->second];
			return Result;
		}
		if (!Core || NextInstanceId == UINT32_MAX)
			return nullptr;
		const auto Id = NextInstanceId++;
		Result = std::make_shared<Room>(Id, InMap, InPartyKey);
		Result->InitializeAI(Core);
		Rooms.emplace(Id, Result);
		BossRoomsByParty.emplace(InPartyKey, Id);
		PendingArrivals.emplace(Id, 1);
	}
	Result->DoAsync(&Room::UpdateTick);
	std::cout << "INSTANCE created id=" << Result->GetId() << std::endl;
	return Result;
}

void RoomManager::CompleteArrival(uint32_t InRoomId)
{
	std::unique_lock Guard(RoomsMutex);
	auto It = PendingArrivals.find(InRoomId);
	if (It != PendingArrivals.end() && It->second > 0)
		--It->second;
}

bool RoomManager::TryRetire(const std::shared_ptr<Room>& InRoom)
{
	if (!InRoom || !InRoom->GetInstanceKey())
		return false;
	std::unique_lock Guard(RoomsMutex);
	auto It = Rooms.find(InRoom->GetId());
	if (It == Rooms.end() || It->second != InRoom || PendingArrivals.at(It->first) != 0)
		return false;
	BossRoomsByParty.erase(InRoom->GetInstanceKey());
	PendingArrivals.erase(It->first);
	Rooms.erase(It);
	return true;
}
