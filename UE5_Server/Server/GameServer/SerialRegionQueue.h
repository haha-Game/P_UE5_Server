#pragma once
#include "JobQueue.h"
#include "RegionWorkers.h"
#include "CoreTLS.h"

// Queue execution ownership, not a lock around game state. Room and region
// queues each have one runnable job at a time, including when helpers steal work.
class SerialRegionQueue : public JobQueue
{
public:
	explicit SerialRegionQueue(int InRegion = 0) : DefaultRegion(InRegion)
	{
	}

	void Push(JobRef InJob, bool = false) override
	{
		PushRegion(std::move(InJob), DefaultRegion);
	}

	void PushRegion(JobRef InJob, int InRegion)
	{
		Pending.Push(std::make_shared<Entry>(Entry{std::move(InJob), InRegion}));
		Wake();
	}

	std::atomic<uint64> Completed{0};

private:
	struct Entry
	{
		JobRef Job;
		int Region;
	};

	void Wake()
	{
		bool Idle = false;
		if (!Running.compare_exchange_strong(Idle, true))
			return;
		auto Work = Pending.Pop();
		if (!Work)
		{
			Running.store(false);
			// A producer that raced with the empty pop either observes false itself,
			// or leaves an item which this recheck schedules.
			if (PendingCountProbe())
				Wake();
			return;
		}
		auto Self = std::static_pointer_cast<SerialRegionQueue>(shared_from_this());
		RegionWorkers::Get().Submit(Work->Region,
									[Self, Work]
									{
										auto* Previous = LCurrentJobQueue;
										LCurrentJobQueue = Self.get();
										Work->Job->Execute();
										++Self->Completed;
										LCurrentJobQueue = Previous;
										Self->Running.store(false);
										Self->Wake();
									});
	}

	bool PendingCountProbe()
	{
		return !Pending.Empty();
	}

	const int DefaultRegion;
	LockQueue<std::shared_ptr<Entry>> Pending;
	std::atomic<bool> Running{false};
};
