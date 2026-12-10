#pragma once
#include "CoreMinimal.h"
#include "Enum.pb.h"
#include "S1Profession.generated.h"
UENUM(BlueprintType)
enum class ES1Profession : uint8
{
	Mage = 0,
	Archer = 1,
	Warrior = 2,
	Rogue = 3
};

inline int32 S1ProfessionIndex(ES1Profession InProfession)
{
	return static_cast<int32>(InProfession);
}

inline ES1Profession S1ProfessionFromId(int32 InId)
{
	return static_cast<ES1Profession>(FMath::Clamp(InId, 0, 3));
}

inline bool S1IsMeleeProfession(ES1Profession InProfession)
{
	return InProfession == ES1Profession::Warrior || InProfession == ES1Profession::Rogue;
}

static_assert(static_cast<int32>(ES1Profession::Mage) == Protocol::PROFESSION_MAGE);
static_assert(static_cast<int32>(ES1Profession::Archer) == Protocol::PROFESSION_ARCHER);
static_assert(static_cast<int32>(ES1Profession::Warrior) == Protocol::PROFESSION_WARRIOR);
static_assert(static_cast<int32>(ES1Profession::Rogue) == Protocol::PROFESSION_ROGUE);
