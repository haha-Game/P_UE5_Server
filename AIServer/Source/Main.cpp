#include "pch.h"
#include "AISession.h"
#include "Service.h"
#include "ThreadManager.h"
#include <atomic>

namespace
{
	std::atomic<bool> Stopping = false;

	BOOL WINAPI Stop(DWORD Type)
	{
		if (Type == CTRL_C_EVENT || Type == CTRL_BREAK_EVENT || Type == CTRL_CLOSE_EVENT)
		{
			Stopping = true;
			return TRUE;
		}
		return FALSE;
	}
}

int main()
{
	SetConsoleCtrlHandler(Stop, TRUE);
	if (!AIWire::DataHash())
	{
		std::cerr << "Missing AI data beside executable" << std::endl;
		return 1;
	}
	auto Core = std::make_shared<IocpCore>();
	auto Service = std::make_shared<ServerService>(
		NetAddress(L"127.0.0.1", 7778), Core,
		[]
		{
			return std::make_shared<AISession>();
		},
		256);
	if (!Service->Start())
		return 2;
	std::cout << "AIServer ready 127.0.0.1:7778 IOCP / JobQueue / protobuf" << std::endl;
	for (int i = 0; i < 2; ++i)
		GThreadManager->Launch(
			[Core]
			{
				while (!Stopping)
				{
					LEndTickCount = GetTickCount64() + 32;
					Core->Dispatch(10);
					ThreadManager::DistributeReservedJobs();
					ThreadManager::DoGlobalQueueWork();
				}
			});
	while (!Stopping)
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
	GThreadManager->Join();
	return 0;
}
