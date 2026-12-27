#pragma once
#include <windows.h>
typedef struct { LPSTR lpData; DWORD dwBufferLength, dwBytesRecorded; DWORD_PTR dwUser; DWORD dwFlags, dwLoops; void* next; DWORD_PTR reserved; } WAVEHDR;
typedef struct { WORD wFormatTag, nChannels; DWORD nSamplesPerSec, nAvgBytesPerSec; WORD nBlockAlign, wBitsPerSample, cbSize; } __attribute__((packed)) WAVEFORMATEX;
typedef struct { UINT wPeriodMin, wPeriodMax; } TIMECAPS;
typedef void MMIOINFO, *LPMMIOINFO;
typedef void (CALLBACK *LPTIMECALLBACK)(UINT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR);
DWORD WINAPI timeGetTime(void); MMRESULT WINAPI timeBeginPeriod(UINT ms); MMRESULT WINAPI timeEndPeriod(UINT ms); MMRESULT WINAPI timeGetDevCaps(TIMECAPS* c, UINT n);
MMRESULT WINAPI timeSetEvent(UINT ms, UINT res, LPTIMECALLBACK fn, DWORD_PTR user, UINT flags); MMRESULT WINAPI timeKillEvent(UINT id);
MMRESULT WINAPI waveOutOpen(HWAVEOUT* out, UINT dev, const WAVEFORMATEX* f, DWORD_PTR cb, DWORD_PTR user, DWORD flags); MMRESULT WINAPI waveOutPrepareHeader(HWAVEOUT h, WAVEHDR* w, UINT n); MMRESULT WINAPI waveOutWrite(HWAVEOUT h, WAVEHDR* w, UINT n);
HMMIO WINAPI mmioOpenA(LPSTR name, LPMMIOINFO info, DWORD flags); LONG WINAPI mmioRead(HMMIO h, char* to, LONG n); MMRESULT WINAPI mmioSetBuffer(HMMIO h, LPSTR b, LONG n, UINT f); MMRESULT WINAPI mmioClose(HMMIO h, UINT f);
MMRESULT WINAPI midiOutOpen(HMIDIOUT* h, UINT dev, DWORD_PTR cb, DWORD_PTR user, DWORD f); MMRESULT WINAPI midiOutClose(HMIDIOUT h); MMRESULT WINAPI midiOutShortMsg(HMIDIOUT h, DWORD m); MMRESULT WINAPI midiOutSetVolume(HMIDIOUT h, DWORD v);
