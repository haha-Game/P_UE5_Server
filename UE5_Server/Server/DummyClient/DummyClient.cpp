#include "pch.h"
#include "BotSession.h"
#include "../Common/RegionGrid.h"
#include "Service.h"
#include "CoreGlobal.h"
#include "ThreadManager.h"
#include <filesystem>
#include <fstream>
#include <atomic>
#include <algorithm>
#include <sstream>
#undef min
#undef max

namespace
{
	std::atomic<bool> StopRequested = false;

	BOOL WINAPI Stop(DWORD Type)
	{
		if (Type == CTRL_C_EVENT || Type == CTRL_BREAK_EVENT || Type == CTRL_CLOSE_EVENT)
		{
			StopRequested = true;
			return TRUE;
		}
		return FALSE;
	}

	class CommandInput
	{
	public:
		CommandInput()
		{
			Console = GetConsoleMode(Handle, &Original) != FALSE;
			if (Console)
				SetConsoleMode(Handle, (Original & ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_QUICK_EDIT_MODE)) |
										   ENABLE_EXTENDED_FLAGS);
		}

		~CommandInput()
		{
			if (Console)
				SetConsoleMode(Handle, Original);
		}

		std::vector<std::string> Poll()
		{
			std::vector<std::string> Lines;
			auto Character = [&](char C)
			{
				if (C == '\r' || C == '\n')
				{
					if (!Line.empty())
					{
						Lines.push_back(Line);
						Line.clear();
						if (Console)
							std::cout << std::endl;
					}
				}
				else if (C == '\b')
				{
					if (!Line.empty())
					{
						Line.pop_back();
						if (Console)
							std::cout << "\b \b";
					}
				}
				else if (C >= 32 && C < 127 && Line.size() < 80)
				{
					Line += C;
					if (Console)
						std::cout << C << std::flush;
				}
			};
			DWORD Available = 0;
			if (Console)
			{
				GetNumberOfConsoleInputEvents(Handle, &Available);
				while (Available--)
				{
					INPUT_RECORD Record{};
					DWORD Read = 0;
					if (!ReadConsoleInputW(Handle, &Record, 1, &Read) || !Read)
						break;
					if (Record.EventType == KEY_EVENT && Record.Event.KeyEvent.bKeyDown)
						Character(static_cast<char>(Record.Event.KeyEvent.uChar.UnicodeChar));
				}
			}
			else if (PeekNamedPipe(Handle, nullptr, 0, nullptr, &Available, nullptr) && Available)
			{
				char Buffer[128];
				DWORD Read = 0;
				if (ReadFile(Handle, Buffer, std::min<DWORD>(Available, 128), &Read, nullptr))
					for (DWORD i = 0; i < Read; ++i)
						Character(Buffer[i]);
			}
			return Lines;
		}

	private:
		HANDLE Handle = GetStdHandle(STD_INPUT_HANDLE);
		DWORD Original = 0;
		bool Console = false;
		std::string Line;
	};

	void Menu()
	{
		std::cout
			<< "\n=== Region player operator (max 1000 total) ===\nzone <1..16> <count> : ADD players scattered in that zone\nExample: zone 11 20, then zone 10 10. Z05..08 redirect to Z01..04.\nstatus : current population per zone / pending connections\n2..1000 : ADD players at the original entry\n1 : kick ALL dummy players (real players unchanged)\n0 : kick all and exit\nActive zones: Z01..04 and Z09..16.\n> "
			<< std::flush;
	}

}

int main(int Argc, char** Argv)
{
	const bool Interactive = Argc == 1 || (Argc == 2 && std::string(Argv[1]) == "--interactive");
	int Count = 10, Seconds = 90;
	std::string Report = "Saved/DummyLoad/result.json";
	try
	{
		if (!Interactive)
			for (int i = 1; i < Argc; ++i)
			{
				std::string Key = Argv[i];
				if (i + 1 >= Argc)
					throw std::runtime_error("Missing option value");
				if (Key == "--count")
					Count = std::stoi(Argv[++i]);
				else if (Key == "--seconds")
					Seconds = std::stoi(Argv[++i]);
				else if (Key == "--report")
					Report = Argv[++i];
				else
					throw std::runtime_error("Unknown option");
			}
		if (Count < 1 || Count > RunData::MaxClients || Seconds < 10 || Seconds > 3600)
			throw std::runtime_error("Use --count 1..1000 --seconds 10..3600 --report PATH");
	}
	catch (const std::exception& E)
	{
		std::cerr << E.what() << std::endl;
		return 2;
	}
	if (!std::filesystem::path(Report).parent_path().empty())
		std::filesystem::create_directories(std::filesystem::path(Report).parent_path());
	auto Run = std::make_shared<RunData>();
	Run->Count = Count;
	Run->Prefix = "Load" + std::to_string(Count);
	wchar_t Exe[MAX_PATH] = {};
	GetModuleFileNameW(nullptr, Exe, MAX_PATH);
	std::ifstream Data(std::filesystem::path(Exe).parent_path() / "PveWorld.pb", std::ios::binary);
	if (!Run->World.ParseFromIstream(&Data) || !Run->World.nodes_size())
	{
		std::cerr << "Missing PveWorld.pb beside DummyClient.exe" << std::endl;
		return 2;
	}
	if (!Run->Ground.Load((std::filesystem::path(Exe).parent_path() / "DummyGround.bin").string()))
	{
		std::cerr << "Missing or invalid DummyGround.bin; refusing unsafe waypoint-height movement" << std::endl;
		return 2;
	}
	Run->AddTownNavigation();
	Run->BuildNavigation();
	// Keep the shared core runtime's Winsock/TLS initializer linked in Release.
	if (!GThreadManager)
	{
		std::cerr << "ServerCore runtime initialization failed" << std::endl;
		return 2;
	}
	SetConsoleCtrlHandler(Stop, TRUE);
	ClientPacketHandler::Init();
	auto Core = std::make_shared<IocpCore>();
	auto Service = std::make_shared<ClientService>(
		NetAddress(L"127.0.0.1", 7777), Core,
		[Run]
		{
			return std::make_shared<BotSession>(Run, Run->NextSession++);
		},
		RunData::MaxClients);
	std::vector<std::shared_ptr<BotSession>> Sessions;
	uint64 Start = GetTickCount64(), End = Start + uint64(Seconds) * 1000 + Count * 100;
	uint64 NextConnect = Start, PreviousTick = Start, NextLog = Start + 10000, KickAt = 0;
	int Desired = Interactive ? 0 : Count;
	bool Kicking = false, DisconnectSent = false, Quit = false;
	CommandInput Input;
	if (Interactive)
	{
		SetConsoleTitleW(L"Region Player Operator - zone 11 20 / status / 1: kick all");
		Menu();
	}
	else
		std::cout << "DummyClient players=" << Count << " seconds=" << Seconds
				  << " ordinary accounts; IOCP single-owner simulation" << std::endl;
	auto BeginKick = [&](bool InQuit)
	{
		Quit |= InQuit;
		if (Kicking)
			return;
		Run->Stopping = true;
		Desired = 0;
		Kicking = true;
		DisconnectSent = false;
		KickAt = GetTickCount64();
		for (const auto& Session : Sessions)
			Session->Leave();
		std::cout << "Kicking " << Sessions.size() << " dummy players..." << std::endl;
	};
	while (true)
	{
		Core->Dispatch(1);
		const uint64 Now = GetTickCount64();
		if (StopRequested || (!Interactive && Now >= End))
			BeginKick(true);
		if (Interactive)
			for (const auto& Line : Input.Poll())
			{
				if (Line == "status")
				{
					std::array<int, 17> Population{};
					int Closed = 0;
					for (const auto& S : Sessions)
					{
						if (S->Closed)
						{
							++Closed;
							continue;
						}
						++Population[S->CurrentRegion()];
					}
					for (int Zone = 1; Zone <= 16; ++Zone)
						std::cout << "Z" << Zone << "=" << Population[Zone] << ((Zone % 4) == 0 ? "\n" : "  ");
					std::cout << "outside field / entering=" << Population[0] << " closed=" << Closed
							  << " pending=" << Desired - int(Sessions.size()) << " reserved=" << Desired << "/1000\n> "
							  << std::flush;
					continue;
				}
				int Number = -1, Zone = 0;
				std::istringstream Parse(Line);
				std::string Command, Extra;
				Parse >> Command;
				if (Command == "zone")
				{
					if (!(Parse >> Zone >> Number) || (Parse >> Extra) || Zone < 1 || Zone > 16 || Number < 1)
					{
						std::cout << "Use: zone <1..16> <1..1000>\n> " << std::flush;
						continue;
					}
				}
				else
				{
					try
					{
						size_t Used = 0;
						Number = std::stoi(Line, &Used);
						if (Used != Line.size())
							Number = -1;
					}
					catch (...)
					{
					}
					if (Number == 0)
					{
						BeginKick(true);
						continue;
					}
					if (Number == 1)
					{
						BeginKick(false);
						continue;
					}
					if (Number < 2)
					{
						Menu();
						continue;
					}
				}
				if (Zone >= 5 && Zone <= 8)
				{
					Zone -= 4;
					std::cout << "Merged zone: using Z" << Zone << std::endl;
				}
				if (Kicking)
				{
					std::cout << "Wait until kick completes.\n> " << std::flush;
					continue;
				}
				if (Number > RunData::MaxClients - Desired)
				{
					std::cout << "Total limit 1000; available=" << RunData::MaxClients - Desired << "\n> "
							  << std::flush;
					continue;
				}
				if (Sessions.empty() && Desired == 0)
				{
					auto World = std::move(Run->World);
					auto Ground = std::move(Run->Ground);
					auto AllowedNodes = std::move(Run->AllowedNodes);
					auto Neighbors = std::move(Run->WalkableNeighbors);
					auto Components = std::move(Run->NavigationComponents);
					*Run = RunData{};
					Run->World = std::move(World);
					Run->Ground = std::move(Ground);
					Run->AllowedNodes = std::move(AllowedNodes);
					Run->WalkableNeighbors = std::move(Neighbors);
					Run->NavigationComponents = std::move(Components);
					Run->Prefix = "Load" + std::to_string(Now);
					Start = Now;
					NextConnect = Now;
					PreviousTick = Now;
					NextLog = Now + 10000;
				}
				if (Zone)
				{
					if (!Run->PlanSpawn(Zone - 1, Number))
					{
						std::cout << "> " << std::flush;
						continue;
					}
				}
				else
					Run->SpawnNodes.insert(Run->SpawnNodes.end(), Number, -1);
				Desired += Number;
				Run->Count = Desired;
				std::cout << "Adding " << Number << " players to "
						  << (Zone ? "zone " + std::to_string(Zone) : "original entry")
						  << "; total reserved=" << Desired << " (100ms apart).\n> " << std::flush;
			}
		if (Kicking)
		{
			if (!DisconnectSent && Now >= KickAt + 300)
			{
				for (const auto& S : Sessions)
					if (S->IsConnected())
						S->Disconnect(L"Dummy kick all");
				DisconnectSent = true;
			}
			const bool Closed = std::all_of(Sessions.begin(), Sessions.end(),
											[](const auto& S)
											{
												return S->Closed;
											});
			if (DisconnectSent && Closed && Now >= KickAt + 500)
			{
				const std::string File =
					Interactive ? "Saved/DummyLoad/interactive-" + std::to_string(KickAt) + ".json" : Report;
				Run->Report(File, double(Now - Start) / 1000);
				Sessions.clear();
				Kicking = false;
				std::cout << "All dummy players left. Real clients and field AI are unchanged.\nReport: " << File
						  << std::endl;
				if (Quit)
					break;
				Menu();
			}
			else if (Now > KickAt + 10000)
			{
				std::cerr << "Disconnect completion timeout" << std::endl;
				return 1;
			}
			continue;
		}
		if (Sessions.size() < static_cast<size_t>(Desired) && Now >= NextConnect)
		{
			auto Session = std::static_pointer_cast<BotSession>(Service->CreateSession());
			if (!Session)
			{
				++Run->Invalid;
				BeginKick(!Interactive);
				continue;
			}
			Sessions.push_back(Session);
			if (!Session->Connect())
			{
				Session->Closed = true;
				++Run->Invalid;
				std::cerr << "Connect setup failed: " << WSAGetLastError() << std::endl;
			}
			NextConnect = Now + 100;
		}
		if (Now >= PreviousTick + 50)
		{
			if (!Sessions.empty())
				Run->LoopMs.push_back(double(Now - PreviousTick));
			float Delta = std::min(.1f, float(Now - PreviousTick) / 1000);
			PreviousTick = Now;
			for (const auto& Session : Sessions)
				Session->Tick(Now, Delta);
		}
		if (!Sessions.empty() && Now >= NextLog)
		{
			std::cout << "elapsed=" << (Now - Start) / 1000 << " entered=" << Run->Entered
					  << " move_ack=" << Run->MoveMs.size() << " casts=" << Run->Released
					  << " monster_deaths=" << Run->Deaths.size() << " consensus=" << Run->Consensus
					  << " mismatches=" << Run->Mismatch << std::endl;
			NextLog = Now + 10000;
		}
	}
	if (Interactive)
		return 0;
	return Run->Entered == static_cast<uint64>(Count) && Run->Invalid == 0 && Run->Mismatch == 0 &&
				   Run->UnexpectedDisconnects == 0 && Run->Released > 0 && Run->Consensus > 0
			   ? 0
			   : 1;
}
