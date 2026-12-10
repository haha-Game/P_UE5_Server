#pragma once
#include "Session.h"
#include "SendBuffer.h"
#include "AIProtocol.pb.h"
#include <fstream>
#include <filesystem>

namespace AIWire
{
	constexpr uint16 HelloId = 30000, FrameId = 30001, DecisionId = 30002;
	constexpr uint32 Version = 2;

	template <class T> SendBufferRef Pack(uint16 Id, const T& Message)
	{
		const size_t Size = Message.ByteSizeLong() + sizeof(PacketHeader);
		if (Size > 60000)
			return nullptr;
		auto Buffer = std::make_shared<SendBuffer>(static_cast<int32>(Size));
		auto* Header = reinterpret_cast<PacketHeader*>(Buffer->Buffer());
		Header->size = static_cast<uint16>(Size);
		Header->id = Id;
		if (!Message.SerializeToArray(Header + 1, static_cast<int>(Size - sizeof(PacketHeader))))
			return nullptr;
		Buffer->Close(static_cast<uint32>(Size));
		return Buffer;
	}

	template <class T> bool Read(BYTE* Data, int32 Size, T& Out)
	{
		return Size >= sizeof(PacketHeader) && reinterpret_cast<PacketHeader*>(Data)->size == Size &&
			   Out.ParseFromArray(Data + sizeof(PacketHeader), Size - sizeof(PacketHeader));
	}

	inline std::filesystem::path DataPath(const wchar_t* Name)
	{
		wchar_t File[MAX_PATH] = {};
		GetModuleFileNameW(nullptr, File, MAX_PATH);
		return std::filesystem::path(File).parent_path() / Name;
	}

	inline uint64 DataHash()
	{
		uint64 Hash = 1469598103934665603ULL;
		for (auto Name : {L"PveWorld.pb", L"TownAI.pb"})
		{
			std::ifstream File(DataPath(Name), std::ios::binary);
			if (!File)
				return 0;
			char C;
			while (File.get(C))
			{
				Hash ^= static_cast<unsigned char>(C);
				Hash *= 1099511628211ULL;
			}
		}
		return Hash;
	}
}
