#include "pch.h"
#include "AISession.h"
#include <chrono>

void AISession::OnConnected()
{
	World = std::make_shared<AIWorld>();
	std::cout << "GameServer connected" << std::endl;
}

void AISession::OnDisconnected()
{
	std::cout << "GameServer disconnected; world session discarded" << std::endl;
}

void AISession::OnRecvPacket(BYTE* B, int32 Size)
{
	const uint16 Id = reinterpret_cast<PacketHeader*>(B)->id;
	if (Id == AIWire::HelloId && !Verified)
	{
		AIProtocol::Hello H;
		if (!AIWire::Read(B, Size, H) || H.version() != AIWire::Version || !H.world_hash() ||
			H.world_hash() != AIWire::DataHash())
		{
			Disconnect(L"AI data/version mismatch");
			return;
		}
		Verified = true;
		Send(AIWire::Pack(AIWire::HelloId, H));
		return;
	}
	AIProtocol::WorldFrame Frame;
	if (!Verified || Id != AIWire::FrameId || !AIWire::Read(B, Size, Frame))
	{
		Disconnect(L"Invalid AI packet");
		return;
	}
	World->DoAsync(&AIWorld::Receive, std::static_pointer_cast<AISession>(shared_from_this()), Frame);
}

void AIWorld::Receive(std::shared_ptr<AISession> Peer, AIProtocol::WorldFrame F)
{
	if (!Peer->IsConnected())
		return;
	if (F.frame() <= LastFrame || F.chunk() > 128 || F.monsters_size() > 64 || F.actors_size() > 128 ||
		F.npcs_size() > 64 || F.projectiles_size() > 64 || F.dt() <= 0 || F.dt() > .25f)
	{
		Peer->Disconnect(L"Invalid AI frame");
		return;
	}
	if (F.chunk() == 0)
	{
		Pending.Clear();
		Pending.set_frame(F.frame());
		Pending.set_now(F.now());
		Pending.set_dt(F.dt());
		NextChunk = 0;
	}
	if (F.frame() != Pending.frame() || F.chunk() != NextChunk++)
	{
		Peer->Disconnect(L"AI frame order");
		return;
	}
	for (const auto& M : F.monsters())
		Pending.add_monsters()->CopyFrom(M);
	for (const auto& A : F.actors())
		Pending.add_actors()->CopyFrom(A);
	for (const auto& N : F.npcs())
		Pending.add_npcs()->CopyFrom(N);
	for (const auto& P : F.projectiles())
		Pending.add_projectiles()->CopyFrom(P);
	if (Pending.projectiles_size() > 4096)
	{
		Peer->Disconnect(L"Too many projectiles");
		return;
	}
	if (!F.final_chunk())
		return;
	if (!Brain.Ready())
	{
		Peer->Disconnect(L"AI world unavailable");
		return;
	}
	auto Begin = std::chrono::steady_clock::now();
	auto Decisions = Brain.Think(Pending);
	double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Begin).count();
	LastFrame = F.frame();
	for (int Start = 0, Chunk = 0; Start < Decisions.decisions_size() || Start == 0; Start += 64, ++Chunk)
	{
		AIProtocol::DecisionFrame Packet;
		Packet.set_frame(F.frame());
		Packet.set_chunk(Chunk);
		Packet.set_final_chunk(Start + 64 >= Decisions.decisions_size());
		Packet.set_compute_ms(Ms);
		for (int i = Start; i < std::min(Start + 64, Decisions.decisions_size()); ++i)
			Packet.add_decisions()->CopyFrom(Decisions.decisions(i));
		if (auto Buffer = AIWire::Pack(AIWire::DecisionId, Packet))
			Peer->Send(Buffer);
		else
			Peer->Disconnect(L"Oversize AI reply");
	}
	if (LastFrame % 100 == 0)
		std::cout << "AI frame=" << LastFrame << " monsters=" << Pending.monsters_size()
				  << " actors=" << Pending.actors_size() << " residents=" << Pending.npcs_size() << " compute_ms=" << Ms
				  << std::endl;
	Pending.Clear();
}
