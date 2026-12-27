/* What the game imports and no shim of the host answers. */
void OutputDebugStringA(void);
void SetEnvironmentVariableA(void);
void CompareStringW(void);
void CompareStringA(void);
void IsBadCodePtr(void);
void GetStringTypeW(void);
void GetStringTypeA(void);
void LCMapStringW(void);
void LCMapStringA(void);
void SetStdHandle(void);
void RaiseException(void);
void GetOEMCP(void);
void GetACP(void);
void GetCPInfo(void);
void WideCharToMultiByte(void);
void GetEnvironmentStringsW(void);
void RtlUnwind(void);
void DebugBreak(void);
void IsBadWritePtr(void);
void GetVersion(void);
void IsBadReadPtr(void);
void GetStartupInfoA(void);
void GetTimeZoneInformation(void);
void FreeEnvironmentStringsW(void);
void GetEnvironmentStrings(void);
void MultiByteToWideChar(void);
void FreeEnvironmentStringsA(void);
void UnhandledExceptionFilter(void);
void SetHandleCount(void);
void LoadLibraryA(void);
void GetProcAddress(void);
void DirectSoundCreate(void);
static const struct { const char* name; void* fn; } k_imports[] = {
    { "OutputDebugStringA", (void*)OutputDebugStringA },
    { "Sleep", (void*)Sleep },
    { "LockResource", (void*)LockResource },
    { "InterlockedExchange", (void*)lx_xchg },
    { "InterlockedIncrement", (void*)lx_inc },
    { "InterlockedDecrement", (void*)lx_dec },
    { "SetThreadPriority", (void*)SetThreadPriority },
    { "GetCurrentThread", (void*)GetCurrentThread },
    { "CreateThread", (void*)CreateThread },
    { "SetEnvironmentVariableA", (void*)SetEnvironmentVariableA },
    { "CompareStringW", (void*)CompareStringW },
    { "CompareStringA", (void*)CompareStringA },
    { "IsBadCodePtr", (void*)IsBadCodePtr },
    { "GetStringTypeW", (void*)GetStringTypeW },
    { "GetStringTypeA", (void*)GetStringTypeA },
    { "LCMapStringW", (void*)LCMapStringW },
    { "LCMapStringA", (void*)LCMapStringA },
    { "SetStdHandle", (void*)SetStdHandle },
    { "RaiseException", (void*)RaiseException },
    { "GetOEMCP", (void*)GetOEMCP },
    { "GetACP", (void*)GetACP },
    { "GetCPInfo", (void*)GetCPInfo },
    { "WideCharToMultiByte", (void*)WideCharToMultiByte },
    { "GetEnvironmentStringsW", (void*)GetEnvironmentStringsW },
    { "GetLastError", (void*)GetLastError },
    { "RtlUnwind", (void*)RtlUnwind },
    { "DebugBreak", (void*)DebugBreak },
    { "IsBadWritePtr", (void*)IsBadWritePtr },
    { "GetVersion", (void*)GetVersion },
    { "IsBadReadPtr", (void*)IsBadReadPtr },
    { "GetStartupInfoA", (void*)GetStartupInfoA },
    { "GetLocalTime", (void*)GetLocalTime },
    { "GetTimeZoneInformation", (void*)GetTimeZoneInformation },
    { "GetCurrentProcess", (void*)GetCurrentProcess },
    { "GetSystemTime", (void*)GetSystemTime },
    { "WaitForSingleObject", (void*)WaitForSingleObject },
    { "TerminateProcess", (void*)TerminateProcess },
    { "FreeEnvironmentStringsW", (void*)FreeEnvironmentStringsW },
    { "GetEnvironmentStrings", (void*)GetEnvironmentStrings },
    { "MultiByteToWideChar", (void*)MultiByteToWideChar },
    { "FreeEnvironmentStringsA", (void*)FreeEnvironmentStringsA },
    { "UnhandledExceptionFilter", (void*)UnhandledExceptionFilter },
    { "SetHandleCount", (void*)SetHandleCount },
    { "SystemTimeToFileTime", (void*)SystemTimeToFileTime },
    { "CreateEventA", (void*)CreateEventA },
    { "LoadLibraryA", (void*)LoadLibraryA },
    { "GetProcAddress", (void*)GetProcAddress },
    { "FileTimeToSystemTime", (void*)FileTimeToSystemTime },
    { "PostQuitMessage", (void*)PostQuitMessage },
    { "BeginPaint", (void*)BeginPaint },
    { "UpdateWindow", (void*)UpdateWindow },
    { "WaitMessage", (void*)WaitMessage },
    { "DispatchMessageA", (void*)DispatchMessageA },
    { "TranslateMessage", (void*)TranslateMessage },
    { "GetMessageA", (void*)GetMessageA },
    { "LoadIconA", (void*)LoadIconA },
    { "LoadCursorA", (void*)LoadCursorA },
    { "RegisterClassA", (void*)RegisterClassA },
    { "GetSystemMetrics", (void*)GetSystemMetrics },
    { "PostMessageA", (void*)PostMessageA },
    { "EndPaint", (void*)EndPaint },
    { "DefWindowProcA", (void*)DefWindowProcA },
    { "GetStockObject", (void*)GetStockObject },
    { "GetPixel", (void*)GetPixel },
    { "SetPixel", (void*)SetPixel },
    { "CreateCompatibleDC", (void*)CreateCompatibleDC },
    { "SelectObject", (void*)SelectObject },
    { "StretchBlt", (void*)StretchBlt },
    { "DeleteDC", (void*)DeleteDC },
    { "GetObjectA", (void*)GetObjectA },
    { "DeleteObject", (void*)DeleteObject },
    { "DirectSoundCreate", (void*)DirectSoundCreate },
    { "timeEndPeriod", (void*)timeEndPeriod },
    { "mmioRead", (void*)mmioRead },
    { "mmioSetBuffer", (void*)mmioSetBuffer },
    { "mmioClose", (void*)mmioClose },
    { "timeBeginPeriod", (void*)timeBeginPeriod },
    { "timeGetDevCaps", (void*)timeGetDevCaps },
    { "midiOutShortMsg", (void*)midiOutShortMsg },
    { "midiOutSetVolume", (void*)midiOutSetVolume },
    { "midiOutOpen", (void*)midiOutOpen },
    { "midiOutClose", (void*)midiOutClose },
};
