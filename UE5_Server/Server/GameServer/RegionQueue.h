#pragma once
#include "SerialRegionQueue.h"

class RegionQueue : public SerialRegionQueue
{
public:
	explicit RegionQueue(int InIndex) : SerialRegionQueue(InIndex), Index(InIndex)
	{
	}

	void Run(CallbackType InJob)
	{
		LastWorker.store(GetCurrentThreadId());
		++Executed;
		InJob();
	}

	const int Index;
	std::atomic<uint32> LastWorker{0};
	std::atomic<uint64> Executed{0};
};
