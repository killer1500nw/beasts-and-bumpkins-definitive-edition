/* DirectSound 1's structures and method order, as the game was built against them. */
#pragma once
#include <mmsystem.h>
typedef struct { DWORD dwSize, dwFlags, dwBufferBytes, dwReserved; WAVEFORMATEX* lpwfxFormat; } DSBUFFERDESC;
typedef struct { DWORD dwSize, dwFlags, dwBufferBytes, dwUnlockTransferRate, dwPlayCpuOverhead; } DSBCAPS;
