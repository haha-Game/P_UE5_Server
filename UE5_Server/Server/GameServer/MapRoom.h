#pragma once
#include <unordered_set>
#include <cstdint>

enum class EMapRoom : uint32_t
{
	DesertField = 1,
	SunTemple = 2,
	FinalSanctum = 3
};

// Owned by the world Room; all membership mutations run on its existing JobQueue.
struct MapRoom
{
	EMapRoom Id = EMapRoom::DesertField;
	const char* Name = "";
	std::unordered_set<uint64_t> Members;
	std::unordered_set<uint64_t> Monsters;
};

inline uint32_t MapRoomForX(float InX)
{
	return InX >= 130000.f ? 3u : InX >= 90000.f ? 2u : 1u;
}
