/*
 * Save states.
 *
 * Taken and put back only inside the main loop's PeekMessage call, where the
 * host's own call stack always has the same shape. There the whole game is its
 * writable sections, its stack and the arena, all at fixed addresses, and the
 * registers. What belongs to this run of the host is put right after a load:
 * the window handle, the DirectDraw function tables, open files, the clock.
 */
#include "bb.h"
#include "battle.h"
#include <compressapi.h>
#include <string.h>
#include <stdlib.h>

#define MAGIC 0x31534242u                 /* BBS1 */
typedef struct { uint32_t magic, version, nspans, hwnd; uint32_t reg[8]; uint32_t seh, stack_hi, mode; } head;
typedef struct { uint32_t at, size, packed; } span;

/* Values in the game's data that belong to this run and not to the saved game
 * (found with tools/statediff.py): the window, DirectSound and its objects,
 * and the timer, buffer and write position of the speech player. */
static const struct { uint32_t at, n; } k_ours[] = {
    { 0x4EEBF4, 1 }, { 0x51345C, 1 }, { 0x5CD7C4, 1 }, { 0x6C1338, 1 },
    { 0x48BC70, 2 }, { 0x5590E8, 2 }, { 0x6BB188, 2 },
    { 0x6C1C90, 1 }, { 0x6C8838, 1 }, { 0x6C8840, 5 }, { 0x6C886C, 1 } };
#define NOURS (sizeof k_ours / sizeof k_ours[0])

static int spans(span* s) {
    uint8_t* b = (uint8_t*)PTR(BB_BASE);
    IMAGE_NT_HEADERS32* nt = (IMAGE_NT_HEADERS32*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    uint32_t imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    int n = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        uint32_t size = sec[i].Misc.VirtualSize ? sec[i].Misc.VirtualSize : sec[i].SizeOfRawData;
        if (!(sec[i].Characteristics & IMAGE_SCN_MEM_WRITE)) continue;
        if (imports >= sec[i].VirtualAddress && imports < sec[i].VirtualAddress + size) continue;   /* the bound imports are this run's */
        s[n].at = BB_BASE + sec[i].VirtualAddress; s[n++].size = size;
    }
    s[n].at = g_esp; s[n++].size = MEM32(g_fs_base + 4) - g_esp;
    s[n].at = BB_ARENA; s[n++].size = hs->brk - BB_ARENA;
    return n;
}

int state_save(const char* path) {
    span s[12];
    char tmp[MAX_PATH];
    COMPRESSOR_HANDLE c;
    files_note();
    sound_lock();
    int n = spans(s), ok = 1;
    head h = { MAGIC, HS_VERSION, (uint32_t)n, MEM32(G_HWND),
               { g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi }, MEM32(g_fs_base), MEM32(g_fs_base + 4), MEM32(G_MODE) };
    _snprintf(tmp, sizeof tmp - 1, "%s.tmp", path);
    tmp[sizeof tmp - 1] = 0;
    FILE* f = fopen(tmp, "wb");
    if (!f || !CreateCompressor(COMPRESS_ALGORITHM_XPRESS, NULL, &c)) { if (f) fclose(f); sound_unlock(); return 0; }
    ok &= fwrite(&h, sizeof h, 1, f) == 1;
    for (int i = 0; i < n && ok; i++) {
        SIZE_T room = s[i].size + s[i].size / 8 + 4096, got = 0;
        void* out = malloc(room);
        ok = out && Compress(c, PTR(s[i].at), s[i].size, out, room, &got);
        s[i].packed = (uint32_t)got;
        if (ok) ok = fwrite(&s[i], sizeof s[i], 1, f) == 1 && fwrite(out, 1, got, f) == got;
        free(out);
    }
    sound_unlock();
    CloseCompressor(c);
    ok &= fclose(f) == 0;
    if (ok) ok = MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING);
    else DeleteFileA(tmp);
    fprintf(stderr, "[state] %s %s\n", ok ? "saved" : "could not save", path);
    clock_resync();
    return ok;
}

/* Read and unpack everything first, so a damaged file changes nothing. */
int state_load(const char* path) {
    head h;
    span s[12];
    void* mem[12] = { 0 };
    DECOMPRESSOR_HANDLE d = NULL;
    FILE* f = fopen(path, "rb");
    int ok = f && fread(&h, sizeof h, 1, f) == 1 && h.magic == MAGIC && h.version == HS_VERSION && h.nspans <= 12 &&
             h.stack_hi == MEM32(g_fs_base + 4) && CreateDecompressor(COMPRESS_ALGORITHM_XPRESS, NULL, &d);
    for (uint32_t i = 0; ok && i < h.nspans; i++) {
        SIZE_T got = 0;
        void* in = NULL;
        ok = fread(&s[i], sizeof s[i], 1, f) == 1 && s[i].size <= BB_ARENA_SIZE && s[i].at < 0x80000000u && s[i].packed <= BB_ARENA_SIZE * 2 &&
             (in = malloc(s[i].packed)) != NULL && (mem[i] = malloc(s[i].size)) != NULL &&
             fread(in, 1, s[i].packed, f) == s[i].packed && Decompress(d, in, s[i].packed, mem[i], s[i].size, &got) && got == s[i].size;
        ok = ok && ((s[i].at >= BB_BASE && s[i].at + s[i].size <= BB_BASE + 0x800000) ||
                    (s[i].at >= BB_ARENA - BB_STACK_SIZE && s[i].at + s[i].size <= BB_ARENA + BB_ARENA_SIZE));
        free(in);
    }
    if (f) fclose(f);
    if (d) CloseDecompressor(d);
    if (ok) {
        uint32_t keep[NOURS][8], brk = hs->brk;
        for (uint32_t i = 0; i < NOURS; i++) memcpy(keep[i], PTR(k_ours[i].at), k_ours[i].n * 4);
        files_suspend();
        sound_lock();
        for (uint32_t i = 0; i < h.nspans; i++) memcpy(PTR(s[i].at), mem[i], s[i].size);
        if (brk > hs->brk) memset(PTR(hs->brk), 0, brk - hs->brk);     /* unused arena is zero */
        for (uint32_t i = 0; i < NOURS; i++) memcpy(PTR(k_ours[i].at), keep[i], k_ours[i].n * 4);
        MEM32(g_fs_base) = h.seh;
        g_eax = h.reg[0]; g_ecx = h.reg[1]; g_edx = h.reg[2]; g_ebx = h.reg[3];
        g_esp = h.reg[4]; g_ebp = h.reg[5]; g_esi = h.reg[6]; g_edi = h.reg[7];
        dd_refresh();
        sound_unlock();
        files_resume();
        clock_resync();
        dd_present();
    }
    if (ok) battle_older();
    if (ok) ach_other();
    for (int i = 0; i < 12; i++) free(mem[i]);
    fprintf(stderr, "[state] %s %s\n", ok ? "loaded" : "could not load", path);
    return ok;
}
