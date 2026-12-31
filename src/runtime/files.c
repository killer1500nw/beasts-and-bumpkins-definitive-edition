/*
 * The game's files.
 *
 * Its boxes and videos are in the game folder, which is only read. Anything it
 * writes goes to the save folder, which is looked in first. The handles it
 * holds are numbers into hs->file, so a save state can name the files it had
 * open and a load can open them again where they were.
 */
#include "bb.h"
#include "net.h"
#include <mmsystem.h>
#include <stdlib.h>
#include <string.h>

#define FH 0x5F0000u
static HANDLE g_real[32];

static void resolve(const char* name, int write, char* out) {
    const char* b = name;
    for (const char* p = name; *p; p++) if (*p == '\\' || *p == '/' || *p == ':') b = p + 1;
    _snprintf(out, MAX_PATH - 1, "%s%s", g_save_dir, b);
    out[MAX_PATH - 1] = 0;
    if (write || GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES) return;
    _snprintf(out, MAX_PATH - 1, "%s%s", g_game_dir, b);
}

static uint32_t open_slot(HANDLE h, const char* path, uint32_t access, uint32_t share) {
    for (int i = 0; i < 32; i++)
        if (!hs->file[i].used) {
            bb_file* f = &hs->file[i];
            f->used = 1; f->access = access; f->share = share; f->pos = 0;
            strncpy(f->path, path, sizeof f->path - 1);
            g_real[i] = h;
            return FH + i;
        }
    fprintf(stderr, "[file] too many open files\n");
    CloseHandle(h);
    return (uint32_t)-1;
}
static int slot(uint32_t h) { return h >= FH && h < FH + 32 && hs->file[h - FH].used ? (int)(h - FH) : -1; }
/* The game reads its pictures a row at a time, thousands of rows when a season
 * changes. Files it only reads are read ahead; anything but a read (real, below)
 * puts the file back to where the game thinks it is. */
#define AHEAD 0x40000u
static struct { uint8_t* buf; DWORD at, n; } g_ahead[32];
static void ahead_drop(int i) {
    if (g_ahead[i].n > g_ahead[i].at) SetFilePointer(g_real[i], -(LONG)(g_ahead[i].n - g_ahead[i].at), NULL, FILE_CURRENT);
    g_ahead[i].at = g_ahead[i].n = 0;
}
static HANDLE real(uint32_t h) { int i = slot(h); if (i < 0) return (HANDLE)PTR(h); ahead_drop(i); return g_real[i]; }
static BOOL read_some(uint32_t h, void* to, DWORD len, DWORD* got) {
    int i = slot(h);
    if (i < 0 || hs->file[i].access != GENERIC_READ || (!g_ahead[i].buf && !(g_ahead[i].buf = (uint8_t*)malloc(AHEAD))))
        return ReadFile(real(h), to, len, got, NULL);
    DWORD done = 0;
    while (done < len) {
        DWORD n = g_ahead[i].n - g_ahead[i].at;
        if (!n) {
            g_ahead[i].at = g_ahead[i].n = 0;
            if (len - done >= AHEAD / 4) {
                if (!ReadFile(g_real[i], (uint8_t*)to + done, len - done, &n, NULL)) { *got = done; return FALSE; }
                done += n;
                break;
            }
            if (!ReadFile(g_real[i], g_ahead[i].buf, AHEAD, &g_ahead[i].n, NULL)) { g_ahead[i].n = 0; *got = done; return FALSE; }
            if (!(n = g_ahead[i].n)) break;
        }
        if (n > len - done) n = len - done;
        memcpy((uint8_t*)to + done, g_ahead[i].buf + g_ahead[i].at, n);
        g_ahead[i].at += n; done += n;
    }
    *got = done;
    return TRUE;
}

void shim_CreateFileA(void) {
    char path[MAX_PATH];
    const char* name = (const char*)PTR(ARG(0));
    uint32_t access = ARG(1), share = ARG(2), disp = ARG(4);
    static int titles;                    /* the two videos before the title, when they are to be skipped */
    size_t len = strlen(name);
    if (g_opt.skip_intro && !MEM32(G_MODE) && titles < 2 && len > 10 && !strncmp(name + len - 10, "ealogo.vid", 10)) { titles = 1; SetLastError(ERROR_FILE_NOT_FOUND); RET((uint32_t)-1, 7); return; }
    if (g_opt.skip_intro && !MEM32(G_MODE) && titles == 1 && (strstr(name, "intro.vid") || strstr(name, "introf.vid"))) { titles = 2; SetLastError(ERROR_FILE_NOT_FOUND); RET((uint32_t)-1, 7); return; }
    int write = (access & GENERIC_WRITE) || disp == CREATE_ALWAYS || disp == CREATE_NEW;
    resolve(name, write, path);
    HANDLE h = CreateFileA(path, access, share | FILE_SHARE_READ, NULL, disp, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD err = GetLastError();
    if (g_trace_files || write || h == INVALID_HANDLE_VALUE)
        fprintf(stderr, "[file] %s \"%s\" -> %s%s\n", write ? "write" : "open", name, path, h == INVALID_HANDLE_VALUE ? ": not found" : "");
    uint32_t r = h == INVALID_HANDLE_VALUE ? (uint32_t)-1 : open_slot(h, path, access, share);
    SetLastError(err);
    RET(r, 7);
}
/* 0x432DF0 plays a video, and goes on without one it cannot open. Before that it looks for some
 * map's video on the disc, and stops for good when that is not there: only this second one is refused. */
void sub_0046BDD0(void);
void bb_video_open(void) {
    if (g_opt.skip_intro == 2 && !strstr((const char*)PTR(ARG(0)), "credits")) { RET(0, 0); return; }     /* the credits are only shown when asked for */
    sub_0046BDD0();
}
void shim_ReadFile(void)  { DWORD n = 0; BOOL r = read_some(ARG(0), PTR(ARG(1)), ARG(2), &n); if (ARG(3)) *(DWORD*)PTR(ARG(3)) = n; RET(r, 5); }
void shim_WriteFile(void) { BOOL r = WriteFile(real(ARG(0)), PTR(ARG(1)), ARG(2), (DWORD*)PTR(ARG(3)), NULL); RET(r, 5); }
void shim_CloseHandle(void) {
    int i = slot(ARG(0));
    BOOL r = TRUE;
    if (i >= 0) { g_ahead[i].at = g_ahead[i].n = 0; CloseHandle(g_real[i]); g_real[i] = NULL; hs->file[i].used = 0; }
    else r = CloseHandle((HANDLE)PTR(ARG(0)));
    RET(r, 1);
}
void shim_SetFilePointer(void)   { DWORD r = SetFilePointer(real(ARG(0)), (LONG)ARG(1), (LONG*)PTR(ARG(2)), ARG(3)); RET(r, 4); }
void shim_GetFileType(void)      { DWORD r = slot(ARG(0)) >= 0 ? FILE_TYPE_DISK : FILE_TYPE_UNKNOWN; RET(r, 1); }
void shim_GetFileTime(void)      { BOOL r = GetFileTime(real(ARG(0)), (FILETIME*)PTR(ARG(1)), (FILETIME*)PTR(ARG(2)), (FILETIME*)PTR(ARG(3))); RET(r, 4); }
void shim_SetEndOfFile(void)     { BOOL r = SetEndOfFile(real(ARG(0))); RET(r, 1); }
void shim_FlushFileBuffers(void) { BOOL r = FlushFileBuffers(real(ARG(0))); RET(r, 1); }

void shim__lopen(void) {
    char path[MAX_PATH];
    int mode = ARG(1) & 3;
    uint32_t access = mode == OF_READ ? GENERIC_READ : mode == OF_WRITE ? GENERIC_WRITE : GENERIC_READ | GENERIC_WRITE;
    resolve((const char*)PTR(ARG(0)), mode != OF_READ, path);
    HANDLE h = CreateFileA(path, access, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (g_trace_files || h == INVALID_HANDLE_VALUE) fprintf(stderr, "[file] _lopen %s%s\n", path, h == INVALID_HANDLE_VALUE ? ": not found" : "");
    RET(h == INVALID_HANDLE_VALUE ? (uint32_t)-1 : open_slot(h, path, access, FILE_SHARE_READ), 2);
}
void shim__lread(void)  { DWORD n = 0; BOOL r = read_some(ARG(0), PTR(ARG(1)), ARG(2), &n); RET(r ? n : (uint32_t)-1, 3); }
void shim__lclose(void) { shim_CloseHandle(); g_eax = 0; }

void shim_mmioOpenA(void) {
    char path[MAX_PATH];
    resolve((const char*)PTR(ARG(0)), 0, path);
    HMMIO h = mmioOpenA(path, (LPMMIOINFO)PTR(ARG(1)), ARG(2));
    if (g_trace_files || !h) fprintf(stderr, "[file] mmioOpen %s%s\n", path, h ? "" : ": not found");
    RET(VA(h), 3);
}

void files_suspend(void) {
    for (int i = 0; i < 32; i++) g_ahead[i].at = g_ahead[i].n = 0;
    for (int i = 0; i < 32; i++)
        if (hs->file[i].used && g_real[i]) { CloseHandle(g_real[i]); g_real[i] = NULL; }
}
void files_note(void) {                   /* before a save: where each file is */
    for (int i = 0; i < 32; i++)
        if (hs->file[i].used) ahead_drop(i), hs->file[i].pos = SetFilePointer(g_real[i], 0, NULL, FILE_CURRENT);
}
void files_resume(void) {
    for (int i = 0; i < 32; i++) {
        bb_file* f = &hs->file[i];
        if (!f->used) continue;
        f->path[sizeof f->path - 1] = 0;
        if (net_on == 2) f->access = GENERIC_READ;       /* another PC's list: nothing here is written for it */
        char path[MAX_PATH];
        resolve(f->path, 0, path);        /* by name: the folders may have moved since */
        g_real[i] = CreateFileA(path, f->access, f->share | FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (g_real[i] == INVALID_HANDLE_VALUE) fprintf(stderr, "[file] the state's %s is gone\n", path);
        else SetFilePointer(g_real[i], f->pos, NULL, FILE_BEGIN);
    }
}
