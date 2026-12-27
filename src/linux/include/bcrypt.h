#pragma once
#include <windows.h>
#define BCRYPT_SHA256_ALG_HANDLE ((void*)0x41)
LONG WINAPI BCryptHash(void* alg, BYTE* key, ULONG nkey, BYTE* in, ULONG n, BYTE* out, ULONG room);
LONG WINAPI BCryptGenRandom(void* alg, BYTE* out, ULONG n, ULONG flags);
