#pragma once
#include "ThreadManager.h"
#include "../Common/RegionGrid.h"
#include <array>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

// Region lanes have one or more dedicated workers; serial queue tokens prevent concurrent writers.
// Never create another set of OS threads when a party Room is created.
class RegionWorkers
{
public:
	static RegionWorkers& Get()
	{
		static RegionWorkers Instance;
		return Instance;
	}

	static unsigned PhysicalCores()
	{
		DWORD Bytes = 0;
		GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &Bytes);
		std::vector<unsigned char> Buffer(Bytes);
		unsigned Count = 0;
		if (Bytes && GetLogicalProcessorInformationEx(
						 RelationProcessorCore,
						 reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(Buffer.data()), &Bytes))
			for (DWORD Offset = 0; Offset < Bytes;)
			{
				auto* Info = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(Buffer.data() + Offset);
				if (!Info->Size)
					break;
				++Count;
				Offset += Info->Size;
			}
		return Count ? Count : 1;
	}

	void Start(unsigned InCount)
	{
		if (InCount == RegionGrid::Count)
			std::cout
				<< "[RegionWorkers] 12 zones; Z11 town=3, Z10 boss2=2, Z12 boss1=2, others=1; Z05..08 merged into Z01..04"
				<< std::endl;
		for (unsigned i = 0; i < InCount; ++i)
			Workers.emplace_back(
				[this, i, InCount]
				{
					ThreadManager::InitTLS();
					const unsigned Assigned = InCount == RegionGrid::Count ? RegionGrid::WorkerLane(i) : i;
					auto& Lane = Lanes[Assigned];
					for (;;)
					{
						CallbackType Work;
						{
							std::unique_lock<std::mutex> Lock(Lane.Mutex);
							Lane.Ready.wait(Lock,
											[&Lane]
											{
												return Lane.Stopping || !Lane.Jobs.empty();
											});
							if (Lane.Jobs.empty() && Lane.Stopping)
								break;
							Work = std::move(Lane.Jobs.front());
							Lane.Jobs.pop_front();
						}
						Work();
					}
					ThreadManager::DestroyTLS();
				});
	}

	bool TryHelp()
	{
		static thread_local unsigned Cursor = 0;
		for (unsigned Attempt = 0; Attempt < Workers.size(); ++Attempt)
		{
			auto& Lane = Lanes[(Cursor++) % Workers.size()];
			CallbackType Work;
			{
				std::lock_guard<std::mutex> Lock(Lane.Mutex);
				if (Lane.Jobs.empty())
					continue;
				Work = std::move(Lane.Jobs.front());
				Lane.Jobs.pop_front();
			}
			++Helped;
			Work();
			return true;
		}
		return false;
	}

	std::atomic<uint64> Helped{0}, PlayerCommands{0}, BoundaryHandoffs{0};

	void Submit(int InRegion, CallbackType InWork)
	{
		ASSERT_CRASH(!Workers.empty());
		auto& Lane = Lanes[RegionGrid::Canonical(InRegion) % Workers.size()];
		{
			std::lock_guard<std::mutex> Lock(Lane.Mutex);
			ASSERT_CRASH(!Lane.Stopping);
			Lane.Jobs.emplace_back(std::move(InWork));
		}
		Lane.Ready.notify_one();
	}

	~RegionWorkers()
	{
		for (auto& Lane : Lanes)
		{
			{
				std::lock_guard<std::mutex> Lock(Lane.Mutex);
				Lane.Stopping = true;
			}
			Lane.Ready.notify_all();
		}
		for (auto& Worker : Workers)
			if (Worker.joinable())
				Worker.join();
	}

private:
	struct Lane
	{
		std::mutex Mutex;
		std::condition_variable Ready;
		std::deque<CallbackType> Jobs;
		bool Stopping = false;
	};

	std::array<Lane, RegionGrid::Count> Lanes;
	std::vector<std::thread> Workers;
};
