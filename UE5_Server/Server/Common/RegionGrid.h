#pragma once

// Non-uniform spatial cells keep each landmark inside one queue's region.
// Z10: boss 2; Z11: town/arena; Z12: boss 1. Coordinates are Unreal centimeters.
namespace RegionGrid
{
	constexpr int Columns = 4, Rows = 4, Count = Columns * Rows;
	constexpr int ActiveCount = 12;

	inline bool IsActive(int Region)
	{
		return Region >= 0 && Region < Count && (Region < 4 || Region >= 8);
	}

	inline int Canonical(int Region)
	{
		return Region >= 4 && Region < 8 ? Region - 4 : Region;
	}

	inline int WorkerLane(int Worker)
	{
		return Worker == 4 || Worker == 5 ? 10 : Worker == 6 ? 9 : Worker == 7 ? 11 : Worker;
	}

	inline int WorkerCount(int Region)
	{
		return Region == 10 ? 3 : (Region == 9 || Region == 11) ? 2 : IsActive(Region) ? 1 : 0;
	}

	constexpr float XEdges[Columns + 1] = {-36000.f, -18000.f, 0.f, 18500.f, 36000.f};
	constexpr float YEdges[Rows + 1] = {-28000.f, -16000.f, -8000.f, 18500.f, 28000.f};
	constexpr float MinX = XEdges[0], MaxX = XEdges[Columns], MinY = YEdges[0], MaxY = YEdges[Rows];

	inline int Index(float X, float Y)
	{
		int Column = 0, Row = 0;
		while (Column < Columns - 1 && X >= XEdges[Column + 1])
			++Column;
		while (Row < Rows - 1 && Y >= YEdges[Row + 1])
			++Row;
		return Canonical(Row * Columns + Column);
	}

	inline float CenterX(int Column)
	{
		return (XEdges[Column] + XEdges[Column + 1]) * .5f;
	}

	inline float CenterY(int Row)
	{
		return Row == 0 ? (YEdges[0] + YEdges[2]) * .5f : (YEdges[Row] + YEdges[Row + 1]) * .5f;
	}
}
