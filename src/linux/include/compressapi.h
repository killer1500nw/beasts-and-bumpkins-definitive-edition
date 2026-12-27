#pragma once
#include <windows.h>
typedef void *COMPRESSOR_HANDLE, *DECOMPRESSOR_HANDLE;
#define CreateCompressor(a, b, h) (*(h) = (void*)1, 1)
#define CreateDecompressor CreateCompressor
#define CloseCompressor(h) ((void)(h))
#define CloseDecompressor(h) ((void)(h))
BOOL WINAPI Compress(COMPRESSOR_HANDLE h, LPCVOID in, SIZE_T n, void* out, SIZE_T room, SIZE_T* got);
BOOL WINAPI Decompress(DECOMPRESSOR_HANDLE h, LPCVOID in, SIZE_T n, void* out, SIZE_T room, SIZE_T* got);
