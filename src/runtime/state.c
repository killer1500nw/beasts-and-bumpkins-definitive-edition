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
#include "shrink.h"
#include <compressapi.h>
#include <string.h>
#include <stdlib.h>

#define MAGIC 0x31534242u                 /* BBS1 */
#define MAGIC_SMALL 0x32534242u           /* BBS2: without what is in the game's boxes, and a sum of each part */
typedef struct { uint32_t magic, version, nspans, hwnd; uint32_t reg[8]; uint32_t seh, stack_hi, mode; } head;
typedef struct { uint32_t at, size, packed; } span;
typedef struct { uint32_t bytes, sum; } small;               /* after a span of a small state; bytes: of its stream, 0 if whole */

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

/* One part of a file, unpacked: malloc'd, or NULL. */
static uint8_t* unpacked(FILE* f, DECOMPRESSOR_HANDLE d, uint32_t packed, uint32_t size) {
    SIZE_T got = 0;
    uint8_t *in = malloc(packed ? packed : 1), *out = malloc(size ? size : 1);
    int ok = in && out && fread(in, 1, packed, f) == packed && Decompress(d, in, packed, out, size, &got) && got == size;
    free(in);
    if (!ok) { free(out); out = NULL; }
    return out;
}
/* The head and, in a small state, the boxes it needs. */
static int read_head(FILE* f, head* h, shrink_box* box, uint32_t* nbox) {
    *nbox = 0;
    if (!f || fread(h, sizeof *h, 1, f) != 1 || h->version != HS_VERSION || h->nspans > 12) return 0;
    if (h->magic == MAGIC) return 1;
    return h->magic == MAGIC_SMALL && fread(nbox, 4, 1, f) == 1 && *nbox <= SHRINK_BOXES && fread(box, sizeof *box, *nbox, f) == *nbox;
}
static int read_span(FILE* f, const head* h, span* s, small* m) {
    memset(m, 0, sizeof *m);
    return fread(s, sizeof *s, 1, f) == 1 && (h->magic == MAGIC || fread(m, sizeof *m, 1, f) == 1) &&
           s->size <= BB_ARENA_SIZE && s->packed <= BB_ARENA_SIZE * 2 && m->bytes <= BB_ARENA_SIZE * 2;
}

/* small: without what is in the game's own files, for the slots. A friend's
 * files may be others, so what is sent to one is whole. */
int state_save(const char* path, int little) {
    span s[12];
    char tmp[MAX_PATH];
    COMPRESSOR_HANDLE c;
    DWORD t0 = GetTickCount();
    shrink_box box[SHRINK_BOXES];
    uint32_t nbox = 0, tiny_n = 0;
    uint8_t* tiny = NULL;
    files_note();
    sound_lock();
    int n = spans(s), ok = 1, last = n - 1;
    if (little) {
        int k = 0;
        tiny = shrink(PTR(s[last].at), s[last].size, &tiny_n, box, &k);
        nbox = (uint32_t)k;
        if (tiny) {                                         /* put together again before the old save goes: a mistake here costs a game */
            uint32_t total = 0;
            uint8_t *lib = shrink_library(box, k, &total), *back = malloc(s[last].size);
            if (!lib || !back || !shrink_back(tiny, tiny_n, lib, total, back, s[last].size) || memcmp(back, PTR(s[last].at), s[last].size)) {
                fprintf(stderr, "[state] kept whole\n");
                free(tiny); tiny = NULL;
            }
            free(lib); free(back);
        }
    }
    head h = { tiny ? MAGIC_SMALL : MAGIC, HS_VERSION, (uint32_t)n, MEM32(G_HWND),
               { g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi }, MEM32(g_fs_base), MEM32(g_fs_base + 4), MEM32(G_MODE) };
    _snprintf(tmp, sizeof tmp - 1, "%s.tmp", path);
    tmp[sizeof tmp - 1] = 0;
    FILE* f = fopen(tmp, "wb");
    if (!f || !CreateCompressor(COMPRESS_ALGORITHM_XPRESS, NULL, &c)) { if (f) fclose(f); free(tiny); sound_unlock(); return 0; }
    ok &= fwrite(&h, sizeof h, 1, f) == 1;
    if (tiny) ok &= fwrite(&nbox, 4, 1, f) == 1 && fwrite(box, sizeof box[0], nbox, f) == nbox;
    for (int i = 0; i < n && ok; i++) {
        int t = tiny && i == last;
        const void* from = t ? (const void*)tiny : (const void*)PTR(s[i].at);
        uint32_t size = t ? tiny_n : s[i].size;
        small m = { t ? tiny_n : 0, tiny ? shrink_sum(PTR(s[i].at), s[i].size) : 0 };
        SIZE_T room = size + size / 8 + 4096, got = 0;
        void* out = malloc(room);
        ok = out && Compress(c, from, size, out, room, &got);
        s[i].packed = (uint32_t)got;
        if (ok) ok = fwrite(&s[i], sizeof s[i], 1, f) == 1 && (!tiny || fwrite(&m, sizeof m, 1, f) == 1) && fwrite(out, 1, got, f) == got;
        free(out);
    }
    free(tiny);
    sound_unlock();
    CloseCompressor(c);
    ok &= fclose(f) == 0;
    if (ok) ok = MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING);
    else DeleteFileA(tmp);
    fprintf(stderr, "[state] %s %s (%lu ms)\n", ok ? "saved" : "could not save", path, (unsigned long)(GetTickCount() - t0));
    clock_resync();
    return ok;
}

/* What a state is of, without loading it: n places of the game's memory, a word each.
 * Only the parts they are in are unpacked, and never the arena of a small one. */
int state_peek(const char* path, const uint32_t* at, uint32_t* is, int n) {
    head h;
    span s;
    small m;
    shrink_box box[SHRINK_BOXES];
    uint32_t nbox;
    DECOMPRESSOR_HANDLE d = NULL;
    FILE* f = fopen(path, "rb");
    int found = 0, ok = read_head(f, &h, box, &nbox) && CreateDecompressor(COMPRESS_ALGORITHM_XPRESS, NULL, &d);
    for (uint32_t i = 0; ok && found < n && i < h.nspans; i++) {
        int here = 0;
        ok = read_span(f, &h, &s, &m);
        for (int k = 0; ok && k < n; k++) here += at[k] >= s.at && at[k] - s.at + 4 <= s.size;
        if (!ok || !here || m.bytes) { ok = ok && !fseek(f, (long)s.packed, SEEK_CUR); continue; }
        uint8_t* out = unpacked(f, d, s.packed, s.size);
        ok = out != NULL;
        for (int k = 0; ok && k < n; k++) if (at[k] >= s.at && at[k] - s.at + 4 <= s.size) memcpy(&is[k], out + (at[k] - s.at), 4), found++;
        free(out);
    }
    if (f) fclose(f);
    if (d) CloseDecompressor(d);
    return ok && found == n;
}

int state_other_files;                                      /* the last load was refused for the game files */
/* Read and unpack everything first, so a damaged file changes nothing. */
int state_load(const char* path) {
    head h;
    span s[12];
    small m;
    shrink_box box[SHRINK_BOXES];
    uint32_t nbox, total = 0;
    void* mem[12] = { 0 };
    uint8_t* lib = NULL;
    DWORD t0 = GetTickCount();
    DECOMPRESSOR_HANDLE d = NULL;
    FILE* f = fopen(path, "rb");
    int ok = read_head(f, &h, box, &nbox) && h.stack_hi == MEM32(g_fs_base + 4) && CreateDecompressor(COMPRESS_ALGORITHM_XPRESS, NULL, &d);
    state_other_files = 0;
    if (ok && h.magic == MAGIC_SMALL && !(lib = shrink_library(box, (int)nbox, &total))) { ok = 0; state_other_files = 1; }
    for (uint32_t i = 0; ok && i < h.nspans; i++) {
        ok = read_span(f, &h, &s[i], &m) && s[i].at < 0x80000000u;
        ok = ok && ((s[i].at >= BB_BASE && s[i].at + s[i].size <= BB_BASE + 0x800000) ||
                    (s[i].at >= BB_ARENA - BB_STACK_SIZE && s[i].at + s[i].size <= BB_ARENA + BB_ARENA_SIZE));
        ok = ok && (mem[i] = unpacked(f, d, s[i].packed, m.bytes ? m.bytes : s[i].size)) != NULL;
        if (ok && m.bytes) {
            uint8_t *in = mem[i], *out = malloc(s[i].size);
            ok = out && shrink_back(in, m.bytes, lib, total, out, s[i].size);
            free(in); mem[i] = out;
        }
        if (ok && h.magic == MAGIC_SMALL) ok = shrink_sum(mem[i], s[i].size) == m.sum;
    }
    free(lib);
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
    fprintf(stderr, "[state] %s %s (%lu ms)\n", ok ? "loaded" : "could not load", path, (unsigned long)(GetTickCount() - t0));
    return ok;
}
