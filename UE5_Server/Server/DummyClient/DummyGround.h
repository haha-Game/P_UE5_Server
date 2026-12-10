#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <string>
#include <unordered_map>

// Read-only capsule-center height samples baked from the map's actual static collision.
// Missing/steep cells are blocked: never substitute a distant waypoint's elevation.
class DummyGround
{
public:
	bool Load(const std::string& Path)
	{
		std::ifstream In(Path, std::ios::binary);
		char Magic[4]{};
		uint32_t Version = 0, Count = 0;
		In.read(Magic, 4);
		In.read(reinterpret_cast<char*>(&Version), 4);
		In.read(reinterpret_cast<char*>(&Spacing), 4);
		In.read(reinterpret_cast<char*>(&Count), 4);
		if (!In || std::string(Magic, 4) != "DGR1" || Version != 1 || Spacing != 50.f || Count > 2000000)
			return false;
		Heights.clear();
		Heights.reserve(Count);
		for (uint32_t i = 0; i < Count; ++i)
		{
			int32_t X = 0, Y = 0;
			float Z = 0;
			In.read(reinterpret_cast<char*>(&X), 4);
			In.read(reinterpret_cast<char*>(&Y), 4);
			In.read(reinterpret_cast<char*>(&Z), 4);
			if (!In || !std::isfinite(Z))
				return false;
			Heights.emplace(Key(X, Y), Z);
		}
		return !Heights.empty();
	}

	bool Height(float X, float Y, float& OutZ) const
	{
		if (!std::isfinite(X) || !std::isfinite(Y) || std::abs(X) > 1000000 || std::abs(Y) > 1000000)
			return false;
		const int32_t IX = static_cast<int32_t>(std::floor(X / Spacing)),
					  IY = static_cast<int32_t>(std::floor(Y / Spacing));
		float Z[4];
		const int32_t DX[4] = {0, 1, 0, 1}, DY[4] = {0, 0, 1, 1};
		for (int i = 0; i < 4; ++i)
		{
			auto It = Heights.find(Key(IX + DX[i], IY + DY[i]));
			if (It == Heights.end())
				return false;
			Z[i] = It->second;
		}
		// Reject discontinuities/steps rather than blending through a ledge or wall.
		if (std::abs(Z[0] - Z[1]) > Spacing || std::abs(Z[0] - Z[2]) > Spacing || std::abs(Z[1] - Z[3]) > Spacing ||
			std::abs(Z[2] - Z[3]) > Spacing)
			return false;
		const float U = X / Spacing - IX, V = Y / Spacing - IY;
		OutZ = (Z[0] * (1 - U) + Z[1] * U) * (1 - V) + (Z[2] * (1 - U) + Z[3] * U) * V;
		return true;
	}

	bool Segment(float AX, float AY, float BX, float BY) const
	{
		const int Steps = static_cast<int>(std::ceil(std::hypot(BX - AX, BY - AY) / 25.f));
		float Previous = 0;
		for (int i = 0; i <= Steps; ++i)
		{
			const float T = Steps ? float(i) / Steps : 0;
			float Z = 0;
			if (!Height(AX + (BX - AX) * T, AY + (BY - AY) * T, Z))
				return false;
			if (i && std::abs(Z - Previous) > 30.f)
				return false;
			Previous = Z;
		}
		return true;
	}

private:
	static uint64_t Key(int32_t X, int32_t Y)
	{
		return (uint64_t(static_cast<uint32_t>(X)) << 32) | static_cast<uint32_t>(Y);
	}

	float Spacing = 50.f;
	std::unordered_map<uint64_t, float> Heights;
};
