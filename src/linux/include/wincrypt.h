#pragma once
#include <windows.h>
typedef ULONG_PTR HCRYPTPROV, HCRYPTHASH;      /* MD5 only */
#define CryptAcquireContextA(p, a, b, c, d) (*(p) = 1, 1)
#define CryptReleaseContext(p, f) ((void)(p))
BOOL WINAPI CryptCreateHash(HCRYPTPROV p, UINT alg, ULONG_PTR key, DWORD f, HCRYPTHASH* h); BOOL WINAPI CryptHashData(HCRYPTHASH h, const BYTE* d, DWORD n, DWORD f);
BOOL WINAPI CryptGetHashParam(HCRYPTHASH h, DWORD what, BYTE* out, DWORD* n, DWORD f); BOOL WINAPI CryptDestroyHash(HCRYPTHASH h);
