#pragma once
#include "CoreMinimal.h"

namespace S1ArcherVisuals
{
	inline FLinearColor Color(int32 InSlot)
	{
		const FLinearColor Colors[] = {{.03f, 1.6f, 2.5f}, {.8f, 1.8f, 2.5f}, {.05f, 2.2f, 1.4f}, {.2f, 2.f, .01f},
									   {.3f, 1.5f, 3.f},   {.05f, 2.5f, 2.f}, {.15f, .7f, 3.f},	  {.35f, .3f, 3.f}};
		return Colors[FMath::Clamp(InSlot - 1, 0, 7)];
	}

	constexpr float ArrowScale = .8f;
	constexpr float SpreadDegrees = 12.f;
	constexpr float NockSpacing = 8.f;
}
