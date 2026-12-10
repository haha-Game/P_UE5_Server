#pragma once

#include "MapRoom.h"
#include <memory>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

class Room;
class IocpCore;

// Owns persistent maps and party instances. Gameplay state is accessed only through each Room's JobQueue.
class RoomManager
{
public:
	void Initialize(std::shared_ptr<IocpCore> InCore);
	std::shared_ptr<Room> CreateRoom(EMapRoom InMap);
	std::shared_ptr<Room> FindRoom(uint32_t InRoomId) const;
	std::vector<std::shared_ptr<Room>> GetRoomsSnapshot() const;

	std::shared_ptr<Room> AcquireDestination(EMapRoom InMap, uint64_t InPartyKey);
	void CompleteArrival(uint32_t InRoomId);
	// Called only by the owning room queue after checking it has no human occupants.
	bool TryRetire(const std::shared_ptr<Room>& InRoom);

private:
	uint32_t NextInstanceId = 100;
	std::unordered_map<uint64_t, uint32_t> BossRoomsByParty;
	std::unordered_map<uint32_t, size_t> PendingArrivals;
	mutable std::shared_mutex RoomsMutex;
	std::unordered_map<uint32_t, std::shared_ptr<Room>> Rooms;
	std::shared_ptr<IocpCore> Core;
};

extern RoomManager GRoomManager;
