/*
 * The player's own disc, unpacked: its files into game\ and its CD tracks into
 * music\beastsNN.wav. Nothing of the game comes with this program.
 *
 * A .cue with its .bin(s), a .bin or .img (a .cue of the same name beside it
 * tells where the music is), an .iso (no music on it), or the disc itself or a
 * folder with its files. BEASTS.EXE is written last, under its name only when
 * all is there, so a copy cut short is never taken for a whole one.
 */
#include "bb.h"
#include <wincrypt.h>
#include <commdlg.h>
#include <commctrl.h>
#include <stdlib.h>
#include <string.h>

#define EXE_MD5 "2d2852fcb22e6f65a0cf3415abaf4411"
#define MAXTRACK 99
typedef struct { int n, audio, file; uint32_t start; } Track;      /* start: a sector of its file */
static char  g_file[MAXTRACK][MAX_PATH];
static int   g_nfile, g_ntrack;
static Track g_track[MAXTRACK];
static HANDLE g_img = INVALID_HANDLE_VALUE;
static uint32_t g_sector, g_skip;                    /* bytes a sector, and before its data */
static char g_why[400], g_out[MAX_PATH];
static uint64_t g_total, g_done;
static disc_progress g_say;

static int fail(const char* fmt, const char* a) { if (!g_why[0]) _snprintf(g_why, sizeof g_why - 1, fmt, a); return 0; }
static int is_dir(const char* p) { DWORD a = GetFileAttributesA(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static int is_file(const char* p) { DWORD a = GetFileAttributesA(p); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static void joined(char* out, const char* a, const char* b) {
    size_t n = strlen(a);
    _snprintf(out, MAX_PATH - 1, "%s%s%s", a, n && a[n - 1] != '\\' && a[n - 1] != '/' ? "\\" : "", b);
    out[MAX_PATH - 1] = 0;
}
static const char* ext_of(const char* p) { const char* d = strrchr(p, '.'); return d && !strpbrk(d, "\\/") ? d : ""; }
static void went(uint32_t n, const char* what) {
    static int last = -1;
    g_done += n;
    int now = g_total ? (int)(g_done * 100 / g_total) : 0;
    if (now > 100) now = 100;
    if (now != last && g_say) g_say(now, what);
    last = now;
}

/* ---- the picture of the disc ---- */

static int img_read(HANDLE f, uint64_t at, void* to, uint32_t n) {
    LARGE_INTEGER p; DWORD got;
    p.QuadPart = (LONGLONG)at;
    return SetFilePointerEx(f, p, NULL, FILE_BEGIN) && ReadFile(f, to, n, &got, NULL) && got == n;
}
static int sectors(uint32_t from, uint32_t count, uint8_t* to) {
    static uint8_t raw[32 * 2352];
    while (count) {
        uint32_t n = count > 32 ? 32 : count;
        if (!img_read(g_img, (uint64_t)from * g_sector, raw, n * g_sector)) return fail("The disc image ends too early: it is damaged or incomplete.", "");
        for (uint32_t i = 0; i < n; i++) memcpy(to + i * 2048, raw + i * g_sector + g_skip, 2048);
        from += n; count -= n; to += n * 2048;
    }
    return 1;
}
static int img_open(const char* path) {
    static const uint8_t sync[12] = { 0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0 };
    uint8_t h[16], v[2048];
    g_img = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (g_img == INVALID_HANDLE_VALUE) return fail("%s could not be opened.", path);
    if (!img_read(g_img, 0, h, 16)) return fail("%s is empty.", path);
    if (!memcmp(h, sync, 12)) { g_sector = 2352; g_skip = h[15] == 1 ? 16 : 24; } else { g_sector = 2048; g_skip = 0; }
    if (!img_read(g_img, 16ull * g_sector + g_skip, v, 2048) || memcmp(v + 1, "CD001", 5)) return fail("%s is not an image of a data disc.", path);
    return 1;
}

static int read_cue(const char* cue) {
    char line[600], dir[MAX_PATH];
    FILE* f = fopen(cue, "r");
    if (!f) return fail("%s could not be opened.", cue);
    strncpy(dir, cue, MAX_PATH - 1); dir[MAX_PATH - 1] = 0;
    char* s = strrchr(dir, '\\'); char* t = strrchr(dir, '/');
    if (t > s) s = t;
    if (s) s[1] = 0; else dir[0] = 0;
    g_nfile = g_ntrack = 0;
    while (fgets(line, sizeof line, f)) {
        char *p = line, kind[24]; int n, m, sec, fr;
        while (*p == ' ' || *p == '\t' || (uint8_t)*p >= 0x80) p++;
        if (!_strnicmp(p, "FILE", 4) && g_nfile < MAXTRACK) {
            char *a = strchr(p, '"'), *b = a ? strrchr(a + 1, '"') : NULL;
            if (!a || !b) { a = p + 4; while (*a == ' ') a++; b = strrchr(a, ' '); a--; if (!b) b = a + 1; }
            *b = 0;
            char* leaf = a + 1; for (char* q = leaf; *q; q++) if (*q == '\\' || *q == '/') leaf = q + 1;     /* beside the .cue, whatever it says */
            joined(g_file[g_nfile++], dir, leaf);
        }
        else if (sscanf(p, "TRACK %d %23s", &n, kind) == 2 && g_ntrack < MAXTRACK && g_nfile) {
            Track* k = &g_track[g_ntrack++];
            k->n = n; k->audio = !_stricmp(kind, "AUDIO"); k->file = g_nfile - 1; k->start = 0;
        }
        else if (sscanf(p, "INDEX 01 %d:%d:%d", &m, &sec, &fr) == 3 && g_ntrack) g_track[g_ntrack - 1].start = (m * 60 + sec) * 75 + fr;
    }
    fclose(f);
    if (!g_ntrack || g_track[0].audio) return fail("%s names no data track.", cue);
    for (int i = 0; i < g_nfile; i++) if (!is_file(g_file[i])) return fail("The .cue names a file that is not beside it: %s", g_file[i]);
    return 1;
}

/* ---- its files ---- */

typedef struct { HCRYPTPROV p; HCRYPTHASH h; } Md5;
static void md5_begin(Md5* m) { memset(m, 0, sizeof *m); if (CryptAcquireContextA(&m->p, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) CryptCreateHash(m->p, CALG_MD5, 0, 0, &m->h); }
static void md5_end(Md5* m, char out[33]) {
    BYTE d[16] = { 0 }; DWORD n = 16;
    CryptGetHashParam(m->h, HP_HASHVAL, d, &n, 0);
    for (int i = 0; i < 16; i++) sprintf(out + i * 2, "%02x", d[i]);
    CryptDestroyHash(m->h); CryptReleaseContext(m->p, 0);
}
static int exe_is_right(const char* path) {
    static uint8_t b[65536];
    char s[33]; DWORD n; Md5 m;
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    md5_begin(&m);
    while (ReadFile(f, b, sizeof b, &n, NULL) && n) CryptHashData(m.h, b, n, 0);
    md5_end(&m, s);
    CloseHandle(f);
    return !strcmp(s, EXE_MD5);
}
/* Where a file of the disc goes; BEASTS.EXE under another name until the end. */
static void target(char* out, const char* dir, const char* name) { joined(out, dir, _stricmp(name, "BEASTS.EXE") ? name : "BEASTS.TMP"); }
static int put(HANDLE f, const void* b, uint32_t n) { DWORD did; return (WriteFile(f, b, n, &did, NULL) && did == n) || fail("The disc's files could not be written: is there room for 400 MB?", ""); }

/* One folder of the disc; to NULL: only what is in it, counted, and whether it is our disc. */
static int walk(uint32_t at, uint32_t size, const char* to, int depth, int* found) {
    uint32_t n = (size + 2047) / 2048, i = 0;
    if (depth > 8 || n > 512) return fail("The disc's list of files is damaged.", "");
    uint8_t* d = (uint8_t*)malloc(n * 2048 + 256);
    if (!d || !sectors(at, n, d)) { free(d); return 0; }
    int ok = 1;
    while (ok && i < size) {
        uint8_t* e = d + i;
        if (!e[0]) { i = (i / 2048 + 1) * 2048; continue; }
        i += e[0];
        int len = e[32], bad = 0;
        if (e[0] < 34 || len + 33 > e[0]) { ok = fail("The disc's list of files is damaged.", ""); break; }
        if (len == 1 && e[33] <= 1) continue;
        char name[260], p[MAX_PATH];
        memcpy(name, e + 33, len); name[len] = 0;
        if (strchr(name, ';')) *strchr(name, ';') = 0;
        for (char* c = name; *c; c++) if ((uint8_t)*c < 32 || strchr("\\/:*?\"<>|", *c)) bad = 1;
        if (bad || !name[0] || !strcmp(name, "..") || !strcmp(name, ".")) { ok = fail("The disc has a file with an impossible name.", ""); break; }
        uint32_t from = *(uint32_t*)(e + 2), bytes = *(uint32_t*)(e + 10);
        if (to) target(p, to, name); else p[0] = 0;
        if (e[25] & 2) { if (to) CreateDirectoryA(p, NULL); ok = walk(from, bytes, to ? p : NULL, depth + 1, found); continue; }
        if (!to) { g_total += bytes; if (!depth && !_stricmp(name, "BEASTS.EXE")) *found = 1; continue; }
        HANDLE f = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (f == INVALID_HANDLE_VALUE) { ok = fail("%s could not be written.", p); break; }
        static uint8_t b[32 * 2048];
        while (ok && bytes) {
            uint32_t k = bytes > sizeof b ? sizeof b : bytes;
            ok = sectors(from, (k + 2047) / 2048, b) && put(f, b, k);
            from += 32; bytes -= k; went(k, "Copying the game's files from your disc");
        }
        CloseHandle(f);
    }
    free(d);
    return ok;
}
/* The same for the disc itself, or a folder. */
static int walk_dir(const char* from, const char* to, int depth, int* found) {
    char p[MAX_PATH], q[MAX_PATH];
    WIN32_FIND_DATAA w;
    if (depth > 8) return 1;
    joined(p, from, "*");
    HANDLE h = FindFirstFileA(p, &w);
    if (h == INVALID_HANDLE_VALUE) return fail("%s could not be read.", from);
    int ok = 1;
    do {
        if (!strcmp(w.cFileName, ".") || !strcmp(w.cFileName, "..")) continue;
        joined(p, from, w.cFileName);
        if (to) target(q, to, w.cFileName); else q[0] = 0;
        if (w.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (to) CreateDirectoryA(q, NULL); ok = walk_dir(p, to ? q : NULL, depth + 1, found); }
        else if (!to) { g_total += w.nFileSizeLow; if (!depth && !_stricmp(w.cFileName, "BEASTS.EXE")) *found = 1; }
        else if (CopyFileA(p, q, FALSE)) { SetFileAttributesA(q, FILE_ATTRIBUTE_NORMAL); went(w.nFileSizeLow, "Copying the game's files from your disc"); }
        else ok = fail("%s could not be copied.", p);
    } while (ok && FindNextFileA(h, &w));
    FindClose(h);
    return ok;
}

/* ---- its music ---- */

static uint32_t track_len(int i) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (i + 1 < g_ntrack && g_track[i + 1].file == g_track[i].file) return g_track[i + 1].start - g_track[i].start;
    if (!GetFileAttributesExA(g_file[g_track[i].file], GetFileExInfoStandard, &a)) return 0;
    uint32_t n = (uint32_t)((((uint64_t)a.nFileSizeHigh << 32) | a.nFileSizeLow) / 2352);
    return n > g_track[i].start ? n - g_track[i].start : 0;
}
static int music_out(const char* dir) {
    static uint8_t b[32 * 2352];
    for (int i = 0; i < g_ntrack; i++) if (g_track[i].audio) {
        char name[24], p[MAX_PATH];
        uint32_t n = track_len(i), at = g_track[i].start, bytes = n * 2352;
        struct { char riff[4]; uint32_t size; char wave[8]; uint32_t fmt; uint16_t tag, ch; uint32_t rate, bps; uint16_t align, bits; char data[4]; uint32_t len; }
            w = { "RIFF", 36 + bytes, { 'W','A','V','E','f','m','t',' ' }, 16, 1, 2, 44100, 176400, 4, 16, { 'd','a','t','a' }, bytes };
        memcpy(w.riff, "RIFF", 4);
        sprintf(name, "beasts%02d.wav", g_track[i].n);
        joined(p, dir, name);
        HANDLE in = CreateFileA(g_file[g_track[i].file], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
        HANDLE f = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        int ok = in != INVALID_HANDLE_VALUE && f != INVALID_HANDLE_VALUE && put(f, &w, sizeof w);
        while (ok && n) {
            uint32_t k = n > 32 ? 32 : n;
            ok = img_read(in, (uint64_t)at * 2352, b, k * 2352) && put(f, b, k * 2352);
            at += k; n -= k; went(k * 2352, "Copying the music from your disc");
        }
        if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        if (!ok) return fail("The disc's music could not be copied (%s).", name);
    }
    return 1;
}

/* ---- all of it ---- */

int disc_ready(const char* root) {
    char p[MAX_PATH];
    joined(p, root, "game\\BEASTS.EXE");
    return is_file(p);
}
const char* disc_error(void) { return g_why[0] ? g_why : "Something went wrong."; }

int disc_import(const char* from, const char* root, disc_progress say) {
    char data[MAX_PATH], cue[MAX_PATH], game[MAX_PATH], music[MAX_PATH], tmp[MAX_PATH], exe[MAX_PATH], first[MAX_PATH];
    uint8_t v[2048];
    int found = 0, folder = is_dir(from), tracks = 0;
    uint32_t at = 0, size = 0;
    g_why[0] = 0; g_total = g_done = 0; g_ntrack = g_nfile = 0; g_say = say;
    strncpy(data, from, MAX_PATH - 1); data[MAX_PATH - 1] = 0;
    if (!folder && !is_file(from)) return fail("%s was not found.", from);
    if (!folder && !_stricmp(ext_of(from), ".cue")) { if (!read_cue(from)) return 0; strcpy(data, g_file[0]); }
    else if (!folder) {
        if (!_stricmp(ext_of(from), ".chd")) return fail("A .chd has to be turned into .cue and .bin first (chdman extractcd).", "");
        strcpy(cue, data); strcpy(cue + strlen(cue) - strlen(ext_of(cue)), ".cue");
        if (strlen(ext_of(from)) && is_file(cue) && (!read_cue(cue) || _stricmp(strrchr(g_file[0], '\\') ? strrchr(g_file[0], '\\') : g_file[0], strrchr(data, '\\') ? strrchr(data, '\\') : data))) { g_ntrack = 0; g_why[0] = 0; }
    }
    if (folder) { if (!walk_dir(data, NULL, 0, &found)) return 0; }
    else {
        if (!img_open(data) || !sectors(16, 1, v)) goto bad;
        at = *(uint32_t*)(v + 158); size = *(uint32_t*)(v + 166);
        if (!walk(at, size, NULL, 0, &found)) goto bad;
    }
    if (!found) { fail("That is not the Beasts & Bumpkins disc: there is no BEASTS.EXE on it.", ""); goto bad; }
    for (int i = 0; i < g_ntrack; i++) if (g_track[i].audio) { tracks++; g_total += (uint64_t)track_len(i) * 2352; }

    joined(game, root, "game"); joined(music, root, "music");
    joined(exe, game, "BEASTS.EXE"); joined(tmp, game, "BEASTS.TMP"); joined(first, music, "beasts02.wav");
    if (exe_is_right(exe) && (!tracks || is_file(first))) { if (say) say(-1, "Already built"); goto good; }
    CreateDirectoryA(root, NULL); CreateDirectoryA(game, NULL); CreateDirectoryA(music, NULL);
    DeleteFileA(exe);
    if (is_file(exe)) { fail("%s is in use: close the game first.", exe); goto bad; }
    if (!(folder ? walk_dir(data, game, 0, &found) : walk(at, size, game, 0, &found))) goto bad;
    if (!exe_is_right(tmp)) { DeleteFileA(tmp); fail("This disc has another version of BEASTS.EXE than the one this program was made from (MD5 " EXE_MD5 ").", ""); goto bad; }
    if (tracks && !music_out(music)) goto bad;
    if (!MoveFileExA(tmp, exe, MOVEFILE_REPLACE_EXISTING)) { fail("%s could not be written.", exe); goto bad; }
    if (say) say(100, tracks ? "Ready" : "Ready, but without music: it is only in a .cue and .bin image");
good:
    if (g_img != INVALID_HANDLE_VALUE) { CloseHandle(g_img); g_img = INVALID_HANDLE_VALUE; }
    return 1;
bad:
    if (g_img != INVALID_HANDLE_VALUE) { CloseHandle(g_img); g_img = INVALID_HANDLE_VALUE; }
    return 0;
}

/* ---- the first start: ask for it ---- */

#ifdef _WIN32
static HWND g_box, g_bar, g_text;
static void box_say(int percent, const char* what) {
    MSG m;
    if (percent >= 0) SendMessageA(g_bar, PBM_SETPOS, percent, 0);
    SetWindowTextA(g_text, what);
    while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
}
#else
void lx_progress(const char* title, const char* what, int percent);
void lx_window_close(void);
static void box_say(int percent, const char* what) { static int now; if (percent >= 0) now = percent; lx_progress("Beasts & Bumpkins: Definitive Edition", what, now); }
#endif
int disc_ask(const char* root) {
    static const char title[] = "Beasts & Bumpkins: Definitive Edition";
#ifdef _WIN32
    INITCOMMONCONTROLSEX cc = { sizeof cc, ICC_PROGRESS_CLASS };
#endif
    char path[MAX_PATH] = "";
    if (MessageBoxA(NULL, "This program contains nothing of the original game. To set it up it needs your own Beasts & Bumpkins disc (1997).\n\n"
            "Choose your disc image next: the .cue file with its .bin beside it. Its files and music are copied beside this program (about 350 MB), once.\n\n"
            "With the real disc in a drive, choose BEASTS.EXE on it (no music that way).", title, MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) return 0;
#ifdef _WIN32
    InitCommonControlsEx(&cc);
#endif
    for (;;) {
        OPENFILENAMEA o = { sizeof o };
        o.lpstrFilter = "Disc image, or BEASTS.EXE on the disc\0*.cue;*.bin;*.img;*.iso;BEASTS.EXE\0All files\0*.*\0";
        o.lpstrFile = path; o.nMaxFile = sizeof path; o.lpstrTitle = "Your Beasts & Bumpkins disc";
        o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
        path[0] = 0;
        if (!GetOpenFileNameA(&o)) return 0;
        if (!_stricmp(ext_of(path), ".exe") && strrchr(path, '\\')) strrchr(path, '\\')[1] = 0;
#ifdef _WIN32
        int x = (GetSystemMetrics(SM_CXSCREEN) - 460) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - 120) / 2;
        g_box = CreateWindowExA(0, "#32770", title, WS_POPUP | WS_CAPTION | WS_VISIBLE, x, y, 460, 120, NULL, NULL, GetModuleHandleA(NULL), NULL);
        g_text = CreateWindowExA(0, "STATIC", "Looking at the disc", WS_CHILD | WS_VISIBLE, 16, 12, 420, 20, g_box, NULL, NULL, NULL);
        g_bar = CreateWindowExA(0, PROGRESS_CLASSA, "", WS_CHILD | WS_VISIBLE, 16, 40, 412, 22, g_box, NULL, NULL, NULL);
        SendMessageA(g_text, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), 0);
        int ok = disc_import(path, root, box_say);
        DestroyWindow(g_box);
#else
        box_say(0, "Looking at the disc");
        int ok = disc_import(path, root, box_say);
        lx_progress(NULL, NULL, -1);
        if (ok) lx_window_close();
#endif
        if (ok) return 1;
        if (MessageBoxA(NULL, disc_error(), title, MB_RETRYCANCEL | MB_ICONWARNING) != IDRETRY) return 0;
    }
}
