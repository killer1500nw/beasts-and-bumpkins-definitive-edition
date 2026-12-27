/* Put before a source that knows nothing of windows.h: its files are found as ours are. */
#pragma once
#include <stdio.h>
FILE* lx_fopen(const char* path, const char* mode);
#define fopen lx_fopen
