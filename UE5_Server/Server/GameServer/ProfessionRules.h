#pragma once
#include "Enum.pb.h"
#include <cstdint>

namespace ProfessionRules
{
	inline Protocol::Profession FromId(uint32_t InId)
	{
		return InId <= Protocol::PROFESSION_ROGUE ? static_cast<Protocol::Profession>(InId) : Protocol::PROFESSION_MAGE;
	}

	inline bool IsMelee(uint32_t InId)
	{
		auto Profession = FromId(InId);
		return Profession == Protocol::PROFESSION_WARRIOR || Profession == Protocol::PROFESSION_ROGUE;
	}

	inline float Range(uint32_t InId, uint32_t InSlot)
	{
		switch (FromId(InId))
		{
		case Protocol::PROFESSION_MAGE:
			return 1800.f;
		case Protocol::PROFESSION_ARCHER:
			return 1500.f;
		case Protocol::PROFESSION_WARRIOR:
			return InSlot >= 7 ? 650.f : 270.f;
		case Protocol::PROFESSION_ROGUE:
			return InSlot >= 7 ? 650.f : 230.f;
		default:
			return 0.f;
		}
	}

	inline float Damage(uint32_t InId, uint32_t InSlot)
	{
		static constexpr float Values[4][8] = {{65, 96, 95, 75, 45, 110, 100, 180},
											   {55, 95, 114, 135, 85, 145, 210, 285},
											   {70, 95, 130, 140, 100, 155, 230, 310},
											   {60, 105, 150, 150, 115, 160, 220, 290}};
		return InSlot >= 1 && InSlot <= 8 ? Values[static_cast<int>(FromId(InId))][InSlot - 1] : 0.f;
	}
}
