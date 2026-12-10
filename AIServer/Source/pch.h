#pragma once
#define WIN32_LEAN_AND_MEAN
#include "CorePch.h"
#include "AIWire.h"
#ifdef _DEBUG
#pragma comment(lib, "Protobuf/Debug/libprotobufd.lib")
#else
#pragma comment(lib, "Protobuf/Release/libprotobuf.lib")
#endif
