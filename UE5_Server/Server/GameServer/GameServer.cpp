#include "pch.h"

#include <iostream>

#include "ThreadManager.h"

#include "Service.h"

#include "Session.h"

#include "GameSession.h"

#include "GameSessionManager.h"


#include <tchar.h>

#include "Job.h"

#include "Protocol.pb.h"

#include "Room.h"
#include "RoomManager.h"



enum

{

	WORKER_TICK = 64

};



void DoWorkerJob(ServerServiceRef& service)

{

	while (true)

	{

		LEndTickCount = ::GetTickCount64() + WORKER_TICK;



		// 네트워크 입출력 처리 -> 인게임 로직까지 (패킷 핸들러에 의해)

		service->GetIocpCore()->Dispatch(10);



		// 예약된 일감 처리

		ThreadManager::DistributeReservedJobs();



		// 글로벌 큐

		ThreadManager::DoGlobalQueueWork();
  // Bounded assistance keeps IOCP/timers responsive under a busy region.
  const uint64 HelpUntil = GetTickCount64() + 2;
  while (RegionWorkers::Get().TryHelp() && GetTickCount64() < HelpUntil) {}

	}

}



int main()

{

	ServerPacketHandler::Init();
 const unsigned Cores = RegionWorkers::PhysicalCores();
 const unsigned Budget = (std::max)(2u, (Cores * 3u + 1u) / 2u);
 const unsigned RegionCount = (std::min)(unsigned(RegionGrid::Count), Budget - 1u);
 const unsigned SharedCount = Budget - RegionCount;
 RegionWorkers::Get().Start(RegionCount);
 std::cout << "[Workers] physical=" << Cores << " logical=" << std::thread::hardware_concurrency()
  << " region=" << RegionCount << " shared=" << SharedCount << " total=" << Budget << std::endl;



	ServerServiceRef service = make_shared<ServerService>(

		NetAddress(L"127.0.0.1", 7777),

		make_shared<IocpCore>(),

		[=]() { return make_shared<GameSession>(); }, // TODO : SessionManager 등

		100);



	GRoomManager.Initialize(service->GetIocpCore());
	ASSERT_CRASH(service->Start());



	for (int32 i = 0; i < static_cast<int32>(SharedCount); i++)

	{

		GThreadManager->Launch([&service]()

			{

				DoWorkerJob(service);

			});

	}



	// Main Thread

	//DoWorkerJob(service);



	
	



	while (true)

	{

		//Protocol::S_CHAT pkt;

		//pkt.set_msg("HelloWorld");

		//auto sendBuffer = ServerPacketHandler::MakeSendBuffer(pkt);



		//GSessionManager.Broadcast(sendBuffer);

		this_thread::sleep_for(0.1s);
  static uint64 LastReport = 0;
  const uint64 Now = GetTickCount64();
  if (Now - LastReport >= 10000)
  {
   LastReport = Now;
   std::cout << "[RegionWorkers] helper_jobs=" << RegionWorkers::Get().Helped.load() << " player_commands=" << RegionWorkers::Get().PlayerCommands.load() << " boundary_handoffs=" << RegionWorkers::Get().BoundaryHandoffs.load() << std::endl;
  }

	}



	GThreadManager->Join();

}