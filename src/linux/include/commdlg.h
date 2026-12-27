#pragma once
#include <windows.h>
typedef struct { DWORD lStructSize; LPCSTR lpstrFilter; LPSTR lpstrFile; DWORD nMaxFile; LPCSTR lpstrTitle; DWORD Flags; } OPENFILENAMEA;
BOOL WINAPI GetOpenFileNameA(OPENFILENAMEA* o);
