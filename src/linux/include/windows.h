/*
 * As much of the Windows API as this program and the game use, for Linux: the
 * shared sources in src/runtime include it as they do the real one. What it
 * names is in src/linux/lx_*.c. Always 32-bit; paths have '\' until the last
 * moment (lx_path).
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>

typedef uint8_t BYTE, *LPBYTE;          typedef uint16_t WORD, *LPWORD, WCHAR, *LPWSTR;  typedef unsigned long DWORD, *LPDWORD, ULONG;
typedef const WCHAR* LPCWSTR;           typedef int BOOL, *LPBOOL, INT;                  typedef unsigned int UINT;
typedef long LONG, *LPLONG, HRESULT, LONG_PTR, LRESULT, LPARAM, INT_PTR;
typedef unsigned long ULONG_PTR, DWORD_PTR, UINT_PTR, WPARAM, SIZE_T, MMRESULT, MCIERROR, COLORREF, u_long;
typedef long long LONGLONG;             typedef unsigned long long ULONGLONG;            typedef short SHORT;
typedef char CHAR, *LPSTR;              typedef const char* LPCSTR;                      typedef void *LPVOID, *PVOID;
typedef const void* LPCVOID;            typedef uint16_t ATOM;                           typedef float FLOAT;
#define VOID void
#define CONST const
#define TRUE 1
#define FALSE 0
#define MAX_PATH 260
#define INFINITE 0xFFFFFFFFu
#define WHEEL_DELTA 120
#define WINAPI __attribute__((stdcall))
#define CALLBACK WINAPI
#define APIENTRY WINAPI
#define DECLARE_HANDLE(n) typedef struct n##__ { int unused; } *n
typedef void *HANDLE, *HGLOBAL, *HGDIOBJ, *HKEY, **LPHANDLE;
DECLARE_HANDLE(HWND); DECLARE_HANDLE(HMENU); DECLARE_HANDLE(HINSTANCE); DECLARE_HANDLE(HDC); DECLARE_HANDLE(HRSRC);
DECLARE_HANDLE(HICON); DECLARE_HANDLE(HBRUSH); DECLARE_HANDLE(HMMIO); DECLARE_HANDLE(HWAVEOUT); DECLARE_HANDLE(HMIDIOUT); DECLARE_HANDLE(HMONITOR);
typedef HINSTANCE HMODULE; typedef HICON HCURSOR; typedef HGDIOBJ HBITMAP;

typedef union { struct { DWORD LowPart; LONG HighPart; }; LONGLONG QuadPart; } LARGE_INTEGER;
typedef struct { DWORD dwLowDateTime, dwHighDateTime; } FILETIME, *LPFILETIME;
typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
typedef struct { LONG x, y; } POINT, *LPPOINT;
typedef struct { LONG left, top, right, bottom; } RECT, *LPRECT;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; } MSG, *LPMSG;
typedef struct { DWORD Data1; WORD Data2, Data3; BYTE Data4[8]; } GUID, IID, CLSID;
typedef const IID* REFIID;
typedef struct { LONG cb; void* sd; BOOL inherit; } SECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; } WIN32_FILE_ATTRIBUTE_DATA;
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow, r0, r1; CHAR cFileName[MAX_PATH], alt[14]; } WIN32_FIND_DATAA;
enum { GetFileExInfoStandard };
typedef struct { void* m; } CRITICAL_SECTION, *LPCRITICAL_SECTION;
typedef DWORD (WINAPI *LPTHREAD_START_ROUTINE)(LPVOID);
typedef LRESULT (CALLBACK *WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef INT_PTR (CALLBACK *DLGPROC)(HWND, UINT, WPARAM, LPARAM);
typedef BOOL (CALLBACK *WNDENUMPROC)(HWND, LPARAM);
typedef struct { UINT style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance; HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; LPCSTR lpszMenuName, lpszClassName; } WNDCLASSA;
typedef struct { LPVOID lpCreateParams; HINSTANCE hInstance; HMENU hMenu; HWND hwndParent; int cy, cx, y, x; LONG style; LPCSTR lpszName, lpszClass; DWORD dwExStyle; } CREATESTRUCTA;
typedef struct { HDC hdc; BOOL fErase; RECT rcPaint; BOOL a, b; BYTE r[32]; } PAINTSTRUCT;
#pragma pack(push, 2)
typedef struct { WORD bfType; DWORD bfSize; WORD bfReserved1, bfReserved2; DWORD bfOffBits; } BITMAPFILEHEADER;
typedef struct { DWORD style, dwExtendedStyle; WORD cdit; short x, y, cx, cy; } DLGTEMPLATE;
typedef struct { DWORD style, dwExtendedStyle; short x, y, cx, cy; WORD id; } DLGITEMTEMPLATE;
#pragma pack(pop)
typedef const DLGTEMPLATE* LPCDLGTEMPLATEA;
typedef struct { DWORD biSize; LONG biWidth, biHeight; WORD biPlanes, biBitCount; DWORD biCompression, biSizeImage; LONG biXPelsPerMeter, biYPelsPerMeter; DWORD biClrUsed, biClrImportant; } BITMAPINFOHEADER;
typedef struct { BYTE rgbBlue, rgbGreen, rgbRed, rgbReserved; } RGBQUAD;
typedef struct { BITMAPINFOHEADER bmiHeader; RGBQUAD bmiColors[1]; } BITMAPINFO;
typedef struct { LONG bmType, bmWidth, bmHeight, bmWidthBytes; WORD bmPlanes, bmBitsPixel; LPVOID bmBits; } BITMAP;
typedef struct { BYTE peRed, peGreen, peBlue, peFlags; } PALETTEENTRY, *LPPALETTEENTRY;
#define DIB_RGB_COLORS 0

/* the program's own format, as in the file */
typedef struct { WORD e_magic, r[29]; LONG e_lfanew; } IMAGE_DOS_HEADER;
typedef struct { WORD Machine, NumberOfSections; DWORD TimeDateStamp, sym, nsym; WORD SizeOfOptionalHeader, Characteristics; } IMAGE_FILE_HEADER;
typedef struct { DWORD VirtualAddress, Size; } IMAGE_DATA_DIRECTORY;
typedef struct { WORD Magic; BYTE v0, v1; DWORD code, data, bss, AddressOfEntryPoint, bc, bd, ImageBase, SectionAlignment, FileAlignment; WORD w[6]; DWORD ver, SizeOfImage, SizeOfHeaders, CheckSum; WORD Subsystem, dll; DWORD s[4], lf, NumberOfRvaAndSizes; IMAGE_DATA_DIRECTORY DataDirectory[16]; } IMAGE_OPTIONAL_HEADER32;
typedef struct { DWORD Signature; IMAGE_FILE_HEADER FileHeader; IMAGE_OPTIONAL_HEADER32 OptionalHeader; } IMAGE_NT_HEADERS32;
typedef struct { BYTE Name[8]; union { DWORD VirtualSize; } Misc; DWORD VirtualAddress, SizeOfRawData, PointerToRawData, r[3], Characteristics; } IMAGE_SECTION_HEADER;
#define IMAGE_FIRST_SECTION(nt) ((IMAGE_SECTION_HEADER*)((uint8_t*)&(nt)->OptionalHeader + (nt)->FileHeader.SizeOfOptionalHeader))
#define IMAGE_DIRECTORY_ENTRY_IMPORT 1
#define IMAGE_SCN_MEM_WRITE 0x80000000u

typedef struct { DWORD ExceptionCode, ExceptionFlags; void* ExceptionRecord; PVOID ExceptionAddress; DWORD NumberParameters; ULONG_PTR ExceptionInformation[15]; } EXCEPTION_RECORD;
typedef struct { EXCEPTION_RECORD* ExceptionRecord; void* ContextRecord; } EXCEPTION_POINTERS;
typedef LONG (CALLBACK *PVECTORED_EXCEPTION_HANDLER)(EXCEPTION_POINTERS*);

#include "winconst.h"
#define LOWORD(l) ((WORD)(DWORD_PTR)(l))
#define HIWORD(l) ((WORD)((DWORD_PTR)(l) >> 16))
#define MAKELONG(a, b) ((LONG)((WORD)(DWORD_PTR)(a) | (DWORD)(WORD)(DWORD_PTR)(b) << 16))
#define MAKELPARAM(a, b) ((LPARAM)MAKELONG(a, b))
#define MAKEWPARAM(a, b) ((WPARAM)MAKELONG(a, b))
#define MAKEWORD(a, b) ((WORD)((BYTE)(a) | (WORD)(BYTE)(b) << 8))
#define GET_WHEEL_DELTA_WPARAM(w) ((short)HIWORD(w))
#define SUCCEEDED(h) ((HRESULT)(h) >= 0)
#define FAILED(h) ((HRESULT)(h) < 0)
#ifndef min
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#endif

/* the C library as Visual C++ has it */
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define _snprintf snprintf
#define _vsnprintf vsnprintf
#define __declspec(x) lx_declspec_##x
#define lx_declspec_thread __thread
#define lx_declspec_noinline __attribute__((noinline))
static inline unsigned char _BitScanReverse(unsigned long* i, unsigned long m) { if (!m) return 0; *i = 31 - __builtin_clzl(m); return 1; }
FILE* lx_fopen(const char* path, const char* mode);
#ifndef LX_IMPL
#define fopen lx_fopen
#define freopen(p, m, f) lx_freopen(p, m, f)
#endif
FILE* lx_freopen(const char* path, const char* mode, FILE* f);

/* kernel32 */
LONG WINAPI lx_xchg(volatile LONG* p, LONG v); LONG WINAPI lx_inc(volatile LONG* p); LONG WINAPI lx_dec(volatile LONG* p);
#define InterlockedExchange(p, v) __atomic_exchange_n((volatile LONG*)(p), (LONG)(v), __ATOMIC_SEQ_CST)
#define InterlockedExchangeAdd(p, v) __atomic_fetch_add((volatile LONG*)(p), (LONG)(v), __ATOMIC_SEQ_CST)
#define InterlockedOr(p, v) __atomic_fetch_or((volatile LONG*)(p), (LONG)(v), __ATOMIC_SEQ_CST)
#define InterlockedIncrement(p) __atomic_add_fetch((volatile LONG*)(p), 1, __ATOMIC_SEQ_CST)
#define InterlockedDecrement(p) __atomic_sub_fetch((volatile LONG*)(p), 1, __ATOMIC_SEQ_CST)
void WINAPI InitializeCriticalSection(LPCRITICAL_SECTION c); void WINAPI EnterCriticalSection(LPCRITICAL_SECTION c); void WINAPI LeaveCriticalSection(LPCRITICAL_SECTION c);
DWORD WINAPI GetLastError(void); void WINAPI SetLastError(DWORD e);
DWORD WINAPI GetTickCount(void); void WINAPI Sleep(DWORD ms);
BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER* t); BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER* f);
HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD flags, LPDWORD id);
HANDLE WINAPI CreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL set, LPCSTR name); BOOL WINAPI SetEvent(HANDLE h);
DWORD WINAPI WaitForSingleObject(HANDLE h, DWORD ms); BOOL WINAPI CloseHandle(HANDLE h);
HANDLE WINAPI GetCurrentThread(void); HANDLE WINAPI GetCurrentProcess(void); DWORD WINAPI GetCurrentThreadId(void); DWORD WINAPI GetCurrentProcessId(void);
BOOL WINAPI SetThreadPriority(HANDLE h, int p); void WINAPI ExitProcess(UINT code) __attribute__((noreturn)); BOOL WINAPI TerminateProcess(HANDLE h, UINT code);
HANDLE WINAPI CreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD attr, HANDLE t);
BOOL WINAPI ReadFile(HANDLE h, LPVOID to, DWORD n, LPDWORD got, LPVOID ov); BOOL WINAPI WriteFile(HANDLE h, LPCVOID from, DWORD n, LPDWORD did, LPVOID ov);
DWORD WINAPI SetFilePointer(HANDLE h, LONG lo, LONG* hi, DWORD from); BOOL WINAPI SetFilePointerEx(HANDLE h, LARGE_INTEGER to, LARGE_INTEGER* at, DWORD from);
DWORD WINAPI GetFileSize(HANDLE h, LPDWORD hi); BOOL WINAPI SetEndOfFile(HANDLE h); BOOL WINAPI FlushFileBuffers(HANDLE h); DWORD WINAPI GetFileType(HANDLE h);
BOOL WINAPI GetFileTime(HANDLE h, LPFILETIME c, LPFILETIME a, LPFILETIME w); HANDLE WINAPI GetStdHandle(DWORD n);
HANDLE WINAPI CreateFileMappingA(HANDLE f, LPSECURITY_ATTRIBUTES sa, DWORD prot, DWORD hi, DWORD lo, LPCSTR name);
LPVOID WINAPI MapViewOfFile(HANDLE m, DWORD access, DWORD hi, DWORD lo, SIZE_T n); BOOL WINAPI UnmapViewOfFile(LPCVOID p);
DWORD WINAPI GetFileAttributesA(LPCSTR name); BOOL WINAPI GetFileAttributesExA(LPCSTR name, int level, LPVOID out); BOOL WINAPI SetFileAttributesA(LPCSTR name, DWORD a);
BOOL WINAPI CreateDirectoryA(LPCSTR name, LPSECURITY_ATTRIBUTES sa); BOOL WINAPI DeleteFileA(LPCSTR name); BOOL WINAPI MoveFileExA(LPCSTR from, LPCSTR to, DWORD flags); BOOL WINAPI CopyFileA(LPCSTR from, LPCSTR to, BOOL keep);
HANDLE WINAPI FindFirstFileA(LPCSTR pattern, WIN32_FIND_DATAA* d); BOOL WINAPI FindNextFileA(HANDLE h, WIN32_FIND_DATAA* d); BOOL WINAPI FindClose(HANDLE h);
DWORD WINAPI GetFullPathNameA(LPCSTR name, DWORD n, LPSTR out, LPSTR* leaf); DWORD WINAPI GetTempPathA(DWORD n, LPSTR out); BOOL WINAPI SetCurrentDirectoryA(LPCSTR name);
DWORD WINAPI GetModuleFileNameA(HMODULE m, LPSTR out, DWORD n); HMODULE WINAPI GetModuleHandleA(LPCSTR name);
BOOL WINAPI FileTimeToLocalFileTime(const FILETIME* a, LPFILETIME b); BOOL WINAPI FileTimeToSystemTime(const FILETIME* f, SYSTEMTIME* s); BOOL WINAPI SystemTimeToFileTime(const SYSTEMTIME* s, LPFILETIME f);
void WINAPI GetLocalTime(SYSTEMTIME* s); void WINAPI GetSystemTime(SYSTEMTIME* s);
LPVOID WINAPI VirtualAlloc(LPVOID at, SIZE_T n, DWORD type, DWORD prot);
HRSRC WINAPI FindResourceA(HMODULE m, LPCSTR name, LPCSTR type); HGLOBAL WINAPI LoadResource(HMODULE m, HRSRC r); LPVOID WINAPI LockResource(HGLOBAL h);
HGLOBAL WINAPI GlobalAlloc(UINT f, SIZE_T n); LPVOID WINAPI GlobalLock(HGLOBAL g); BOOL WINAPI GlobalUnlock(HGLOBAL g); HGLOBAL WINAPI GlobalFree(HGLOBAL g);
PVOID WINAPI AddVectoredExceptionHandler(ULONG first, PVECTORED_EXCEPTION_HANDLER h);

/* user32 */
BOOL WINAPI PeekMessageA(LPMSG m, HWND w, UINT lo, UINT hi, UINT rm); BOOL WINAPI GetMessageA(LPMSG m, HWND w, UINT lo, UINT hi); BOOL WINAPI WaitMessage(void);
BOOL WINAPI TranslateMessage(const MSG* m); LRESULT WINAPI DispatchMessageA(const MSG* m); BOOL WINAPI PostMessageA(HWND h, UINT m, WPARAM w, LPARAM l); void WINAPI PostQuitMessage(int code);
LRESULT WINAPI SendMessageA(HWND h, UINT m, WPARAM w, LPARAM l); LRESULT WINAPI DefWindowProcA(HWND h, UINT m, WPARAM w, LPARAM l); LRESULT WINAPI CallWindowProcA(WNDPROC p, HWND h, UINT m, WPARAM w, LPARAM l);
ATOM WINAPI RegisterClassA(const WNDCLASSA* c); HWND WINAPI CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param);
LONG_PTR WINAPI SetWindowLongPtrA(HWND h, int i, LONG_PTR v); BOOL WINAPI ShowWindow(HWND h, int how); BOOL WINAPI UpdateWindow(HWND h); BOOL WINAPI SetForegroundWindow(HWND h); HWND WINAPI GetForegroundWindow(void);
HDC WINAPI BeginPaint(HWND h, PAINTSTRUCT* p); BOOL WINAPI EndPaint(HWND h, const PAINTSTRUCT* p); int WINAPI GetSystemMetrics(int i);
BOOL WINAPI GetClientRect(HWND h, LPRECT r); BOOL WINAPI ClientToScreen(HWND h, LPPOINT p); int WINAPI MapWindowPoints(HWND a, HWND b, LPPOINT p, UINT n); BOOL WINAPI EqualRect(const RECT* a, const RECT* b);
BOOL WINAPI ClipCursor(const RECT* r); BOOL WINAPI GetClipCursor(LPRECT r); HCURSOR WINAPI SetCursor(HCURSOR c); BOOL WINAPI SetCursorPos(int x, int y);
HICON WINAPI LoadIconA(HINSTANCE m, LPCSTR name); HCURSOR WINAPI LoadCursorA(HINSTANCE m, LPCSTR name); HANDLE WINAPI LoadImageA(HINSTANCE m, LPCSTR name, UINT type, int w, int h, UINT f);
SHORT WINAPI GetKeyState(int vk); UINT WINAPI MapVirtualKeyA(UINT code, UINT how); int WINAPI MessageBoxA(HWND w, LPCSTR text, LPCSTR title, UINT type); BOOL WINAPI MessageBeep(UINT t);
HMENU WINAPI CreatePopupMenu(void); BOOL WINAPI AppendMenuA(HMENU m, UINT f, UINT_PTR id, LPCSTR text);
BOOL WINAPI OpenClipboard(HWND w); BOOL WINAPI EmptyClipboard(void); HANDLE WINAPI SetClipboardData(UINT f, HANDLE h); BOOL WINAPI CloseClipboard(void);
INT_PTR WINAPI DialogBoxIndirectParamA(HINSTANCE m, LPCDLGTEMPLATEA t, HWND w, DLGPROC p, LPARAM l); BOOL WINAPI EndDialog(HWND h, INT_PTR r); HWND WINAPI GetDlgItem(HWND h, int id);
LRESULT WINAPI SendDlgItemMessageA(HWND h, int id, UINT m, WPARAM w, LPARAM l); BOOL WINAPI SetDlgItemTextA(HWND h, int id, LPCSTR s); UINT WINAPI GetDlgItemTextA(HWND h, int id, LPSTR out, int n);
BOOL WINAPI CheckRadioButton(HWND h, int first, int last, int id); BOOL WINAPI CheckDlgButton(HWND h, int id, UINT on); UINT WINAPI IsDlgButtonChecked(HWND h, int id); HWND WINAPI SetFocus(HWND h);

/* gdi32 */
HDC WINAPI CreateCompatibleDC(HDC dc); BOOL WINAPI DeleteDC(HDC dc); HGDIOBJ WINAPI SelectObject(HDC dc, HGDIOBJ o); BOOL WINAPI DeleteObject(HGDIOBJ o); HGDIOBJ WINAPI GetStockObject(int i);
int WINAPI GetObjectA(HGDIOBJ o, int n, LPVOID out); COLORREF WINAPI GetPixel(HDC dc, int x, int y); COLORREF WINAPI SetPixel(HDC dc, int x, int y, COLORREF c);
BOOL WINAPI StretchBlt(HDC d, int dx, int dy, int dw, int dh, HDC s, int sx, int sy, int sw, int sh, DWORD rop); BOOL WINAPI GdiFlush(void);
HBITMAP WINAPI CreateDIBSection(HDC dc, const BITMAPINFO* bi, UINT use, void** bits, HANDLE sec, DWORD off);
BOOL WINAPI EnumWindows(WNDENUMPROC f, LPARAM l); DWORD WINAPI GetWindowThreadProcessId(HWND h, LPDWORD pid); int WINAPI GetClassNameA(HWND h, LPSTR out, int n); int WINAPI GetWindowTextA(HWND h, LPSTR out, int n); BOOL WINAPI IsWindowVisible(HWND h);
