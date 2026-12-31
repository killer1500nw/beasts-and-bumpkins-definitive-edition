/*
 * Beasts & Bumpkins (Worldweaver/EA, 1997) - static recompilation host.
 *
 * The lifted game (src/recomp/gen, made by run_lift.py from the player's own
 * BEASTS.EXE) on pcrecomp's native32, with the parts of 1997 it needs answered
 * here: its installer's registry, its CD, DirectDraw, QMixer and CD music. On
 * top: scaling, F10 settings, save states, an Xbox pad and game speed.
 */
#include "bb.h"
#include "net.h"
#include "battle.h"
#include <mmsystem.h>
#include <tlhelp32.h>
#ifdef _WIN32
#include <dwmapi.h>
#define COBJMACROS
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <audioclient.h>
#endif
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <shlwapi.h>
#include <math.h>
#include "recomp_trace.h"
#include "present/present.h"
#include "present/present_int.h"

extern const uint32_t bb_entry_va;
#define MAIN_LOOP 0x00406B30u          /* its PeekMessage at 0x0040B203 */

bb_options g_opt = { 100, 80, 100, 0, 1, 0, 0, 0, 1, 856 };
char g_game_dir[MAX_PATH], g_save_dir[MAX_PATH], g_music_dir[MAX_PATH], g_state_dir[MAX_PATH];
int  g_headless, g_trace_files, g_trace_dd;
HWND g_wnd;
static char g_guest_exe[MAX_PATH], g_guest_cmdline[MAX_PATH + 3];
static WNDPROC g_game_proc;
static DWORD g_watchdog_s, g_t0;
static const char* gstr(uint32_t va) { return va ? (const char*)PTR(va) : ""; }

/* ------------------------------------------------------------- the guest */

static void shim_GetModuleHandleA(void) {
    uint32_t name = ARG(0);
    RET(name ? VA(GetModuleHandleA(gstr(name))) : BB_BASE, 1);
}
static void shim_GetModuleFileNameA(void) {
    uint32_t h = ARG(0), size = ARG(2);
    char* out = (char*)PTR(ARG(1));
    if (h && h != BB_BASE) { RET(GetModuleFileNameA((HMODULE)PTR(h), out, size), 3); return; }
    uint32_t n = (uint32_t)strlen(g_guest_exe);
    if (size) { if (n >= size) n = size - 1; memcpy(out, g_guest_exe, n); out[n] = 0; }
    RET(n, 3);
}
static void shim_GetCommandLineA(void) { RET(VA(g_guest_cmdline), 0); }
static void shim_GetStdHandle(void) { RET(0, 1); }
static void shim_SetUnhandledExceptionFilter(void) { RET(0, 1); }     /* faults are ours to report */

/* The program's own resources (palettes, fonts): the game's, not this host's. */
static HMODULE mod(uint32_t h) { return (HMODULE)PTR(h ? h : BB_BASE); }
static void shim_FindResourceA(void) { HRSRC r = FindResourceA(mod(ARG(0)), (LPCSTR)PTR(ARG(1)), (LPCSTR)PTR(ARG(2))); RET(VA(r), 3); }
static void shim_LoadResource(void)  { HGLOBAL r = LoadResource(mod(ARG(0)), (HRSRC)PTR(ARG(1))); RET(VA(r), 2); }
static void shim_LoadImageA(void) {
    HANDLE r = LoadImageA(mod(ARG(0)), (LPCSTR)PTR(ARG(1)), ARG(2), (int)ARG(3), (int)ARG(4), ARG(5));
    RET(VA(r), 6);
}

/* What the installer wrote under HKCU\Software\Worldweaver Productions\Beasts
 * and Bumpkins. The game reads it by listing the values. */
#define BB_KEY 0x4242u
static void shim_RegOpenKeyExA(void) {
    int ours = strstr(gstr(ARG(1)), "Beasts and Bumpkins") != NULL;
    MEM32(ARG(4)) = ours ? BB_KEY : 0;
    RET(ours ? ERROR_SUCCESS : ERROR_FILE_NOT_FOUND, 5);
}
static void shim_RegEnumValueA(void) {
    static const struct { const char* name; const char* text; } v[] = {
        { "Installed", NULL }, { "Language", NULL }, { "Video", "video.box" }, { "Speech", "speech%d.box" },
        { "Misc", "misc.box" }, { "Missions", "missions.box" }, { "MissionText", "mistext%d.box" }, { "Working", "" } };
    uint32_t i = ARG(1), type = ARG(5), data = ARG(6), size = ARG(7);
    if (ARG(0) != BB_KEY || i >= sizeof v / sizeof v[0]) { RET(ERROR_NO_MORE_ITEMS, 8); return; }
    strcpy((char*)PTR(ARG(2)), v[i].name);
    MEM32(ARG(3)) = (uint32_t)strlen(v[i].name);
    if (v[i].text) {
        MEM32(size) = 1 + sprintf((char*)PTR(data), v[i].text, g_opt.language);
        if (type) MEM32(type) = REG_SZ;
    } else {
        MEM32(data) = i == 0 ? 1 : (uint32_t)g_opt.language;
        MEM32(size) = 4;
        if (type) MEM32(type) = REG_DWORD;
    }
    RET(ERROR_SUCCESS, 8);
}
static void shim_RegCloseKey(void)   { RET(ERROR_SUCCESS, 1); }
static void shim_RegDeleteKeyA(void) { RET(ERROR_SUCCESS, 2); }

/* The disc: a CD drive with no room left on it, labelled EAEUROPE. */
static void shim_GetLogicalDriveStringsA(void) { memcpy(PTR(ARG(1)), "D:\\\0", 5); RET(4, 2); }
static void shim_GetDriveTypeA(void) { RET(DRIVE_CDROM, 1); }
static void shim_GetDiskFreeSpaceA(void) {
    MEM32(ARG(1)) = 1; MEM32(ARG(2)) = 2048; MEM32(ARG(3)) = 0; MEM32(ARG(4)) = 330000;
    RET(1, 5);
}
static void shim_GetVolumeInformationA(void) { if (ARG(1)) strcpy((char*)PTR(ARG(1)), "EAEUROPE"); RET(1, 8); }

/* The game frees what its timers use as soon as it has stopped them. A tick may
 * then still be running on winmm's thread, which on Windows 95 it never was:
 * stopping one waits for it, with the guest's lock let go so that it can end. */
static void shim_timeSetEvent(void) {
    MMRESULT r = timeSetEvent(ARG(0), ARG(1), (LPTIMECALLBACK)PTR(ARG(2)), ARG(3), ARG(4) | TIME_KILL_SYNCHRONOUS);
    RET(r, 5);
}
static void shim_timeKillEvent(void) {
    UINT id = ARG(0);
    mach_leave();
    MMRESULT r = timeKillEvent(id);
    mach_enter();
    RET(r, 1);
}

static void shim_MessageBoxA(void) {
    HWND w = (HWND)PTR(ARG(0));
    const char *text = gstr(ARG(1)), *title = gstr(ARG(2));
    UINT type = ARG(3);
    fprintf(stderr, "[messagebox] %s: %s\n", title, text);
    int r = IDOK;
    if (!g_headless) { mach_leave(); r = MessageBoxA(w, text, title, type); mach_enter(); }
    RET(r, 4);
}

/* ------------------------------------------------------------ the window */

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CLOSE) { ClipCursor(NULL); net_goodbye(); fflush(stderr); ExitProcess(0); }
    if (m == WM_SETCURSOR && LOWORD(l) == HTCLIENT) { SetCursor(NULL); return TRUE; }
    if (m == WM_ERASEBKGND) return 1;
    /* The game stops while another program is in front, unless told not to. */
    if ((g_headless || g_opt.background || net_on) && ((m == WM_ACTIVATEAPP && !w) || (m == WM_ACTIVATE && LOWORD(w) == WA_INACTIVE))) return 0;
    if (!g_headless && m >= WM_MOUSEFIRST && m <= WM_MBUTTONDBLCLK) l = dd_unscale(l);
    return CallWindowProcA(g_game_proc, h, m, w, l);
}

static void shim_CreateWindowExA(void) {
    uint32_t a[12];
    for (int i = 0; i < 12; i++) a[i] = ARG(i);
    DWORD ex = a[0] & ~WS_EX_TOPMOST, style = a[3] & ~WS_VISIBLE;
    if (g_headless) ex |= WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    mach_leave();
    HWND h = CreateWindowExA(ex, (LPCSTR)PTR(a[1]), present_title.name, style, 0, 0, 640, 480, NULL, NULL, (HINSTANCE)PTR(a[10]), NULL);
    if (h) {
        g_wnd = h;
        g_game_proc = (WNDPROC)SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)wndproc);
        if (g_headless) {
#ifdef _WIN32
            BOOL on = TRUE;
            DwmSetWindowAttribute(h, DWMWA_CLOAK, &on, sizeof on);
#endif
            ShowWindow(h, SW_SHOWNOACTIVATE);
        } else {                          /* the presenter's from the start: a black picture */
            static const uint32_t black[4];
            present_frame f = { black, 2, 2, 32, 8, NULL, 4, 3 };
            present_show(h, &f);
            SetForegroundWindow(h);
        }
        PostMessageA(h, WM_ACTIVATEAPP, TRUE, 0);
    }
    mach_enter();
    RET(VA(h), 12);
}

/* A point of the 640x480 picture in the window's client area, and back. */
static void to_client(int x, int y, POINT* p) {
    p->x = x; p->y = y;
    if (g_headless || !hs->mode_w) return;
    int side = dd_side(), all = dd_view_w() + 2 * side;
    present_frame f = { NULL, all, hs->mode_h, 8, 0, NULL, 0, 0 };
    present_rect r;
    int cw, ch;
    present_client(&cw, &ch);
    present_fit(cw, ch, &f, g_present.scale, &r);
    p->x = r.left + (LONG)((x + side + 0.5) * (r.right - r.left) / all);
    p->y = r.top + (LONG)((y + 0.5) * (r.bottom - r.top) / hs->mode_h);
}
static int in_front(void) { return g_wnd && GetForegroundWindow() == g_wnd; }

static void put_pointer(int x, int y) {
    POINT p;
    to_client(x, y, &p);
    if (!g_headless && in_front()) { ClientToScreen(g_wnd, &p); SetCursorPos(p.x, p.y); }
    else if (g_headless) PostMessageA(g_wnd, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y));
}
static void shim_SetCursorPos(void) { put_pointer((int)ARG(0), (int)ARG(1)); RET(1, 2); }

/* ------------------------------------------------------------ settings */

static void opt_save(void) {
    present_ini_set_int("game", "speed", g_opt.speed);
    present_ini_set_int("game", "music", g_opt.music);
    present_ini_set_int("game", "effects", g_opt.sfx);
    present_ini_set_int("game", "attack_alarm", g_opt.alarm);
    present_ini_set_int("game", "run_in_background", g_opt.background);
    present_ini_set_int("game", "confine_mouse", g_opt.confine);
    present_ini_set_int("game", "cheats", g_opt.cheats);
    present_ini_set_int("game", "easy_story", g_opt.easy);
    present_ini_set_int("game", "map_width", g_opt.width);
    present_ini_set_int("game", "toolbar_size", g_opt.tiles);
    present_ini_set_int("game", "right_click_acts", g_opt.mouse);
    present_ini_set_int("game", "group_tabs", g_opt.groups);
    present_ini_set_int("game", "touch_controls", g_opt.touch);
    present_ini_set_int("game", "whole_small_map", g_opt.land);
    present_ini_set_int("game", "objective_open", g_opt.goals);
    present_ini_set_int("game", "language", g_opt.language);
    present_ini_set_int("game", "skip_intro", g_opt.skip_intro);
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void opt_load(void) {
    g_opt.speed = clampi(present_ini_int("game", "speed", 100), 25, 800);
    g_opt.music = clampi(present_ini_int("game", "music", 80), 0, 100);
    g_opt.sfx = clampi(present_ini_int("game", "effects", 100), 0, 100);
    g_opt.alarm = present_ini_int("game", "attack_alarm", 1) != 0;
    g_opt.background = present_ini_int("game", "run_in_background", 0) != 0;
    g_opt.confine = present_ini_int("game", "confine_mouse", 1) != 0;
    g_opt.cheats = present_ini_int("game", "cheats", 0) != 0;
    g_opt.easy = present_ini_int("game", "easy_story", 0) != 0;
    g_opt.width = clampi(present_ini_int("game", "map_width", BB_WIDTH), 640, 1120);
    g_opt.tiles = clampi(present_ini_int("game", "toolbar_size", 0), 0, 2);
    g_opt.mouse = present_ini_int("game", "right_click_acts", 1) != 0;
    g_opt.groups = present_ini_int("game", "group_tabs", 1) != 0;
    g_opt.touch = present_ini_int("game", "touch_controls", 0) != 0;
    g_opt.land = present_ini_int("game", "whole_small_map", 1) != 0;
    g_opt.goals = present_ini_int("game", "objective_open", 1) != 0;
    g_opt.language = clampi(present_ini_int("game", "language", 0), 0, 4);
    g_opt.skip_intro = clampi(present_ini_int("game", "skip_intro", 0), 0, 2);
}

static int g_easy_log;
void opt_keep(void) { opt_save(); }
void opt_goals(int open) { if (g_opt.goals != open) { g_opt.goals = open; opt_save(); } }
void opt_land(int whole) { if (g_opt.land != whole) { g_opt.land = whole; opt_save(); } }

/* The next speed up or down; round again from the fastest to 100%, if so asked. */
static const int k_speed[] = { 50, 100, 150, 200, 300, 400 };
#define N(a) (int)(sizeof a / sizeof a[0])
void speed_step(int way, int round) {
    int i = 0;
    while (i < N(k_speed) - 1 && k_speed[i] < g_opt.speed) i++;
    if (round && i == N(k_speed) - 1) i = 0;
    g_opt.speed = k_speed[clampi(i + way, 0, N(k_speed) - 1)];
    opt_save();
}

/* ---- save states: asked for anywhere, done at the main loop's next turn ---- */
#define SLOTS 9
static volatile LONG g_want;              /* 0 nothing, n save slot n, -n load slot n */
static char g_note[64];
static DWORD g_note_until;
void note(const char* s) { strncpy(g_note, s, sizeof g_note - 1); g_note_until = GetTickCount() + 2500; }

static void slot_path(int n, char* out) { _snprintf(out, MAX_PATH - 1, "%sslot%d.bbstate", g_state_dir, n); out[MAX_PATH - 1] = 0; }
void state_slot(int n, char* out) { slot_path(n, out); }
void state_want(int n) { InterlockedExchange(&g_want, n); }
static int slot_label(int n, char* out, int size, const char* key) {
    char p[MAX_PATH];
    WIN32_FILE_ATTRIBUTE_DATA d;
    FILETIME lt;
    SYSTEMTIME t;
    slot_path(n, p);
    if (!GetFileAttributesExA(p, GetFileExInfoStandard, &d)) { _snprintf(out, size, "%d: empty%s", n, key); return 0; }
    FileTimeToLocalFileTime(&d.ftLastWriteTime, &lt);
    FileTimeToSystemTime(&lt, &t);
    _snprintf(out, size, "%d: %02d/%02d/%d %d:%02d%s", n, t.wDay, t.wMonth, t.wYear, t.wHour, t.wMinute, key);
    return 1;
}

extern int g_net_log, g_net_fall;
extern FILE* g_net_dump;
void netui_note(const char* s) { note(s); g_note_until += 6000; if (net_on) net_say("%s", s); else fprintf(stderr, "[net] %s\n", s); }
static void do_net(void);
static void do_states(void) {
    int n = InterlockedExchange(&g_want, 0);
    char p[MAX_PATH], s[64];
    if (!n) return;
    slot_path(abs(n), p);
    if (n < 0 && net_on == NET_JOIN) { note("only the host can load a state"); return; }
    if (n > 0) net_state_going();
    dd_tips(0);                                             /* or its hold on the clock would be in the state */
    int ok = n > 0 ? state_save(p, 1) : state_load(p);
    if (n > 0 || ok) net_state_back(n < 0);
    if (n < 0 && ok) ach_casual("save_state");
    _snprintf(s, sizeof s, n > 0 ? ok ? "state %d saved" : "state %d could not be saved" : ok ? "state %d loaded" : state_other_files ? "state %d was made with other game files" : GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES ? "state %d could not be loaded" : "no state %d to load", abs(n));
    note(s);
    if ((n > 0 || !ok) && MEM32(G_MODE) == 2 && !MEM32(0x5CA308)) { s[0] &= ~32; ui_say(s); }      /* the window's title is not seen in fullscreen; after it was saved, or it would be in there */
}

/* Any mission, by the game's own "restart mission": the number, the flag that
 * says restart and not next, and the count of ticks to it (sub_00426A60). */
static void start_mission(int n) {
    if (MEM32(G_MODE) != 2 || n < 1 || n > 30 || net_on == NET_JOIN) return;
    net_ending();
    quick_forget();
    MEM8(0x5E5CC3) = (uint8_t)n;
    MEM32(0x5E5CC4) = 1;
    MEM32(0x5E5CC8) = 1;
}

enum { M_MISSION = 300, M_SAVE = 100, M_LOAD = 120, M_SPEED = 140, M_MUSIC = 160, M_SFX = 180, M_LANG = 200, M_WIDTH = 210, M_BACK = 220, M_CONFINE, M_CHEATS, M_INTRO, M_MOUSE, M_GROUPS, M_QUIT, M_ALARM, M_VIDEOS, M_TOUCH, M_NHOST = 230, M_NJOIN, M_NCHAT, M_NLEAVE, M_NADDR, M_NOUT, M_NDROP = 240, M_TILES = 250 };
static const int k_vol[] = { 0, 20, 40, 60, 80, 100 };
static const char* const k_tiles[] = { "Normal", "Big", "Biggest" };
static const int k_width[] = { 640, 768, 856, 1120 };
static const char* k_shape[] = { "4:3, as in 1997", "16:10", "16:9", "21:9" };
static const char* k_lang[] = { "English", "German", "French", "Italian", "Spanish" };

static HMENU sub(HMENU m, const char* name) { HMENU s = CreatePopupMenu(); AppendMenuA(m, MF_POPUP, (UINT_PTR)s, name); return s; }
static void title_menu(void* mv) {
    HMENU m = (HMENU)mv, s;
    char t[80];
    s = sub(m, "Save state");
    for (int i = 1; i <= SLOTS; i++) { slot_label(i, t, sizeof t, i == 1 ? "\tF5" : ""); AppendMenuA(s, MF_STRING, M_SAVE + i, t); }
    s = sub(m, "Load state");
    for (int i = 1; i <= SLOTS; i++) { int have = slot_label(i, t, sizeof t, i == 1 ? "\tF8" : "") && net_on != NET_JOIN; AppendMenuA(s, MF_STRING | (have ? 0 : MF_GRAYED), M_LOAD + i, t); }
    s = sub(m, "Play together");
    if (!net_on) { int q = (quick_on() || battle_on()) && MEM32(G_MODE) == 2; AppendMenuA(s, q ? MF_GRAYED : MF_STRING, M_NHOST, "Host a Co-Op Story..."); AppendMenuA(s, MF_STRING, M_NJOIN, "Join a game..."); }
    else {
        char who[NET_SEATS][40], a[64];
        const char* st = net_status();
        net_players(who);
        AppendMenuA(s, MF_STRING | MF_GRAYED, 0, st ? st : "Connecting");
        for (int i = 0; i < NET_SEATS; i++) if (who[i][0]) {
            if (net_on != NET_HOST || !i) { AppendMenuA(s, MF_STRING | MF_GRAYED, 0, who[i]); continue; }
            AppendMenuA(sub(s, who[i]), MF_STRING, M_NDROP + i, "Remove from the game");
        }
        AppendMenuA(s, MF_SEPARATOR, 0, NULL);
        AppendMenuA(s, MF_STRING, M_NCHAT, "Say something...\tF9");
        if (net_on == NET_HOST) {
            local_address(a, sizeof a);
            _snprintf(t, sizeof t - 1, "Copy your address on this network: %s", a); AppendMenuA(s, MF_STRING, M_NADDR, t);
            if (*router_address()) { _snprintf(t, sizeof t - 1, "Copy your internet address: %s", router_address()); AppendMenuA(s, MF_STRING, M_NOUT, t); }
        }
        AppendMenuA(s, MF_STRING, M_NLEAVE, net_on == NET_HOST ? "Stop hosting" : "Leave the game");
    }
    s = sub(m, "Start mission");
    for (int i = 1; i <= 30; i++) {
        sprintf(t, "%d", i);
        AppendMenuA(s, MF_STRING | (MEM32(G_MODE) != 2 || net_on == NET_JOIN ? MF_GRAYED : MEM8(0x5E5CC3) == i ? MF_CHECKED : 0) | (i % 10 == 1 && i > 1 ? MF_MENUBARBREAK : 0), M_MISSION + i, t);
    }
    s = sub(m, "Widescreen map");
    for (int i = 0; i < N(k_width); i++) AppendMenuA(s, MF_STRING | (g_opt.width == k_width[i] ? MF_CHECKED : 0), M_WIDTH + i, k_shape[i]);
    s = sub(m, "Bottom toolbar");
    for (int i = 0; i < N(k_tiles); i++) AppendMenuA(s, MF_STRING | (g_opt.tiles == i ? MF_CHECKED : 0), M_TILES + i, k_tiles[i]);
    s = sub(m, "Game speed");
    for (int i = 0; i < N(k_speed); i++) { sprintf(t, "%d%%", k_speed[i]); AppendMenuA(s, MF_STRING | (g_opt.speed == k_speed[i] ? MF_CHECKED : 0), M_SPEED + i, t); }
    s = sub(m, "Music volume");
    for (int i = 0; i < N(k_vol); i++) { sprintf(t, "%d%%", k_vol[i]); AppendMenuA(s, MF_STRING | (g_opt.music == k_vol[i] ? MF_CHECKED : 0), M_MUSIC + i, t); }
    s = sub(m, "Effects volume");
    for (int i = 0; i < N(k_vol); i++) { sprintf(t, "%d%%", k_vol[i]); AppendMenuA(s, MF_STRING | (g_opt.sfx == k_vol[i] ? MF_CHECKED : 0), M_SFX + i, t); }
    s = sub(m, "Language");
    for (int i = 0; i < N(k_lang); i++) AppendMenuA(s, MF_STRING | (options_language_there(i) ? 0 : MF_GRAYED) | (g_opt.language == i ? MF_CHECKED : 0), M_LANG + i, k_lang[i]);
    AppendMenuA(m, MF_STRING | (g_opt.alarm ? MF_CHECKED : 0), M_ALARM, "Alarm bell when attacked");
    AppendMenuA(m, MF_STRING | (g_opt.background ? MF_CHECKED : 0), M_BACK, "Keep running in the background");
    AppendMenuA(m, MF_STRING | (g_opt.confine ? MF_CHECKED : 0), M_CONFINE, "Keep the mouse in the window");
    AppendMenuA(m, MF_STRING | (g_opt.mouse ? MF_CHECKED : 0), M_MOUSE, "Left click chooses, right click gives orders");
    AppendMenuA(m, MF_STRING | (g_opt.groups ? MF_CHECKED : 0), M_GROUPS, "Show unit groups (Ctrl+1 makes group 1)");
    AppendMenuA(m, MF_STRING | (g_opt.touch ? MF_CHECKED : 0), M_TOUCH, "Touch controls");
    AppendMenuA(m, MF_STRING | (g_opt.skip_intro ? MF_CHECKED : 0), M_INTRO, "Skip the intro videos");
    AppendMenuA(m, MF_STRING | (g_opt.skip_intro == 2 ? MF_CHECKED : 0), M_VIDEOS, "Skip all videos");
    AppendMenuA(m, MF_STRING | (net_on ? MF_GRAYED : 0) | (g_opt.cheats ? MF_CHECKED : 0), M_CHEATS, "Cheats (F11, then G gold, C copy, Ctrl+F6 no fog)");
    AppendMenuA(m, MF_SEPARATOR, 0, NULL);
    AppendMenuA(m, MF_STRING | MF_GRAYED, 0, "Definitive Edition " BB_VERSION);
    AppendMenuA(m, MF_STRING, M_QUIT, "Quit");
}
/* The cheats' keys work in the game's editor, which its F11 turns on and off:
 * with cheats that key is the game's, and Alt+Enter alone is fullscreen. */
static void cheats_set(void) {
    MEM32(G_CHEATS) = (uint32_t)g_opt.cheats;
    if (!g_opt.cheats) MEM8(0x4843E8) = 0;
    present_title.game_keys = g_opt.cheats ? PRESENT_KEY_F11 : 0;
}
static void copy_text(const char* s) {
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, strlen(s) + 1);
    if (!g) return;
    strcpy((char*)GlobalLock(g), s); GlobalUnlock(g);
    if (OpenClipboard(g_wnd)) { EmptyClipboard(); if (SetClipboardData(CF_TEXT, g)) g = NULL; CloseClipboard(); note("address copied"); }
    if (g) GlobalFree(g);
}
/* Hosting, joining and leaving touch the game itself: at the main loop's next turn. */
static volatile LONG g_net_want;
static void do_net(void) { if (InterlockedExchange(&g_net_want, 0)) net_leave(); }
static void title_command(int id) {
    char a[64];
    if (id == M_NHOST) netui_host(g_wnd, NET_STORY);
    else if (id == M_NJOIN) netui_join(g_wnd);
    else if (id == M_NCHAT) netui_chat();
    else if (id == M_NLEAVE) g_net_want = 1;
    else if (id == M_NADDR) { local_address(a, sizeof a); copy_text(a); }
    else if (id == M_NOUT) copy_text(router_address());
    else if (id >= M_NDROP && id < M_NDROP + NET_SEATS) net_drop(id - M_NDROP);
    else if (id > M_MISSION && id <= M_MISSION + 30) start_mission(id - M_MISSION);
    else if (id > M_SAVE && id <= M_SAVE + SLOTS) g_want = id - M_SAVE;
    else if (id > M_LOAD && id <= M_LOAD + SLOTS) g_want = -(id - M_LOAD);
    else if (id >= M_SPEED && id < M_SPEED + N(k_speed)) g_opt.speed = k_speed[id - M_SPEED];
    else if (id >= M_MUSIC && id < M_MUSIC + N(k_vol)) g_opt.music = k_vol[id - M_MUSIC];
    else if (id >= M_SFX && id < M_SFX + N(k_vol)) g_opt.sfx = k_vol[id - M_SFX];
    else if (id >= M_WIDTH && id < M_WIDTH + N(k_width)) g_opt.width = k_width[id - M_WIDTH];
    else if (id >= M_TILES && id < M_TILES + N(k_tiles)) g_opt.tiles = id - M_TILES;
    else if (id >= M_LANG && id < M_LANG + N(k_lang)) g_opt.language = id - M_LANG;
    else if (id == M_ALARM) g_opt.alarm ^= 1;
    else if (id == M_BACK) g_opt.background ^= 1;
    else if (id == M_CONFINE) g_opt.confine ^= 1;
    else if (id == M_MOUSE) g_opt.mouse ^= 1;
    else if (id == M_GROUPS) g_opt.groups ^= 1;
    else if (id == M_TOUCH) g_opt.touch ^= 1;
    else if (id == M_INTRO) g_opt.skip_intro = !g_opt.skip_intro;
    else if (id == M_VIDEOS) g_opt.skip_intro = g_opt.skip_intro == 2 ? 0 : 2;
    else if (id == M_CHEATS) { g_opt.cheats ^= 1; cheats_set(); }
    else if (id == M_QUIT) PostMessageA(g_wnd, WM_CLOSE, 0, 0);
    opt_save();
}
static const char* title_note(void) {
    static char s[32];
    if (GetTickCount() < g_note_until) return g_note;
    if (net_on) return net_status();
    if (g_opt.speed == 100) return NULL;
    sprintf(s, "%d%% speed", g_opt.speed);
    return s;
}
#ifndef _WIN32
void lx_audio_mute(int on);
static void title_mute(int on) { lx_audio_mute(on); }
#else
/* Mute is Windows' own for this program: the game's speech and videos go to
 * DirectSound themselves, past the mixer in sound.c. */
static const GUID k_enum = { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
static const GUID k_ienum = { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
static const GUID k_isess = { 0xBFA971F1, 0x4D5E, 0x40BB, { 0x93, 0x5E, 0x96, 0x70, 0x39, 0xBF, 0xBE, 0xE4 } };
static const GUID k_ichan = { 0x1C158861, 0xB533, 0x4B30, { 0xB1, 0xCF, 0xE8, 0x53, 0xE5, 0x1C, 0x59, 0xB8 } };
static void title_mute(int on) {
    const char* quiet = getenv("PCRECOMP_MUTE");
    if (quiet && *quiet && *quiet != '0') return;       /* a silent test stays silent */
    IMMDeviceEnumerator* e = NULL;
    IMMDevice* d = NULL;
    IAudioSessionManager* m = NULL;
    ISimpleAudioVolume* v = NULL;
    HRESULT co = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (SUCCEEDED(CoCreateInstance(&k_enum, NULL, CLSCTX_ALL, &k_ienum, (void**)&e)) &&
        SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(e, eRender, eConsole, &d)) &&
        SUCCEEDED(IMMDevice_Activate(d, &k_isess, CLSCTX_ALL, NULL, (void**)&m)) &&
        SUCCEEDED(IAudioSessionManager_GetSimpleAudioVolume(m, NULL, 0, &v))) {
        float vol = 1;
        ISimpleAudioVolume_SetMute(v, on || g_headless, NULL);
        /* Windows remembers each program's volume, and each speaker's apart, and
         * a silent test leaves both 0: nothing would be heard ever after. Any
         * other volume is the user's. */
        if (!on && !g_headless) {
            IAudioSessionControl* c = NULL;
            IChannelAudioVolume* cv = NULL;
            UINT32 n = 0;
            float ch[32], most = 0;
            int fixed = 0;
            if (SUCCEEDED(ISimpleAudioVolume_GetMasterVolume(v, &vol)) && vol < 0.005f)
                fixed = SUCCEEDED(ISimpleAudioVolume_SetMasterVolume(v, 1.0f, NULL));
            if (SUCCEEDED(IAudioSessionManager_GetAudioSessionControl(m, NULL, 0, &c)) &&
                SUCCEEDED(IAudioSessionControl_QueryInterface(c, &k_ichan, (void**)&cv)) &&
                SUCCEEDED(IChannelAudioVolume_GetChannelCount(cv, &n)) && n && n <= N(ch) &&
                SUCCEEDED(IChannelAudioVolume_GetAllVolumes(cv, n, ch))) {
                for (UINT32 i = 0; i < n; i++) if (ch[i] > most) most = ch[i];
                if (most < 0.005f) {
                    for (UINT32 i = 0; i < n; i++) ch[i] = 1;
                    fixed |= SUCCEEDED(IChannelAudioVolume_SetAllVolumes(cv, n, ch, NULL));
                }
            }
            if (cv) IChannelAudioVolume_Release(cv);
            if (c) IAudioSessionControl_Release(c);
            if (fixed) fprintf(stderr, "[sound] Windows had this program's volume at 0: now 100%%\n");
        }
    }
    else fprintf(stderr, "[sound] mute is not available\n");
    if (v) ISimpleAudioVolume_Release(v);
    if (m) IAudioSessionManager_Release(m);
    if (d) IMMDevice_Release(d);
    if (e) IMMDeviceEnumerator_Release(e);
    if (SUCCEEDED(co)) CoUninitialize();
}
#endif
present_hooks present_title = {
    .name = BB_NAME, .section = "present", .scale = PRESENT_SHARP,
    .menu = title_menu, .command = title_command, .note = title_note, .mute = title_mute,
};

/* ------------------------------------------------------------ the pad */

static int  g_mx = 320, g_my = 240;       /* where the game's pointer is */
static void post_key(int vk, int down) {
    UINT sc = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
    int ext = vk >= VK_PRIOR && vk <= VK_DOWN;
    PostMessageA(g_wnd, down ? WM_KEYDOWN : WM_KEYUP, vk, 1 | sc << 16 | (ext ? 1 << 24 : 0) | (down ? 0 : 0xC0000000));
}
static void post_button(int right, int down) {
    POINT p;
    to_client(g_mx, g_my, &p);
    PostMessageA(g_wnd, right ? down ? WM_RBUTTONDOWN : WM_RBUTTONUP : down ? WM_LBUTTONDOWN : WM_LBUTTONUP,
                 down ? right ? MK_RBUTTON : MK_LBUTTON : 0, MAKELPARAM(p.x, p.y));
}

/* Left stick the pointer (the right trigger slows it), right stick and d-pad
 * scroll the map, A and B the mouse's buttons, X Ctrl (held, the game's way to
 * destroy a building), Y pause, Start escape,
 * Back the settings, the bumpers slower and faster. On Linux, with a Steam Deck
 * in mind, the triggers are the mouse's buttons too (the thumb may be on the
 * trackpad, which is the mouse), and in a mission the d-pad goes nearer, further,
 * home and through the speeds, as do buttons on the back. */
#ifdef _WIN32
#define PAD_LINUX 0
#else
#define PAD_LINUX 1
#endif
static present_pad g_test_pad;            /* --pad: a controller for the tests */
static int g_pad_script;
static void pad_tick(void) {
    static unsigned was;
    static double fx, fy, last;
    static const struct { unsigned bit; int vk; } keys[] = {
        { PRESENT_PAD_X, VK_CONTROL }, { PRESENT_PAD_Y, 'P' }, { PRESENT_PAD_START, VK_ESCAPE },
        { 1u << 20, VK_UP }, { 1u << 21, VK_DOWN }, { 1u << 22, VK_LEFT }, { 1u << 23, VK_RIGHT },
        { 1u << 24, VK_PRIOR }, { 1u << 25, VK_NEXT }, { 1u << 26, 'V' }, { 1u << 27, 'G' } };
    present_pad p;
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    double now = (double)t.QuadPart / f.QuadPart, dt = now - last;
    if (dt < 0.004) return;
    last = now;
    if (dt > 0.1) dt = 0.1;
    if (g_pad_script) p = g_test_pad; else { double t0 = pace_ms(); present_pad_read(&p); pace_add(PACE_PAD, t0); }
    double m = sqrt(p.lx * p.lx + p.ly * p.ly);
    if (m > 0.18) {
        double v = 700 * pow((m > 1 ? 1 : m), 1.8) / m * dt * (p.rt > 0.3 && !PAD_LINUX ? 0.35 : 1) * dd_view_w() / 640;
        if ((int)fx != g_mx || (int)fy != g_my) { fx = g_mx + 0.5; fy = g_my + 0.5; }
        fx += p.lx * v; fy += p.ly * v;
        double most = dd_view_w() - 1 + dd_side();
        fx = fx < -dd_side() ? -dd_side() : fx > most ? most : fx;
        fy = fy < 0 ? 0 : fy > hs->mode_h - 1 ? hs->mode_h - 1 : fy;
        if ((int)fx != g_mx || (int)fy != g_my) { g_mx = (int)fx; g_my = (int)fy; put_pointer(g_mx, g_my); }
    }
    unsigned b = p.buttons;
#ifndef _WIN32
    if (p.rt > 0.35) b |= PRESENT_PAD_A;
    if (p.lt > 0.35) b |= PRESENT_PAD_B;
    if (wasd_ok()) {
        b |= (b & 15) << 24;                                  /* the d-pad */
        b &= ~15u;
    }
    b |= (b >> 16 & 1) << 26 | (b >> 17 & 1) << 24 | (b >> 18 & 1) << 27 | (b >> 19 & 1) << 25;   /* the back: upper two home and speed, lower two nearer and further */
    if (b & ~was & PRESENT_PAD_LSTICK) lx_keyboard();
#endif
    if (p.ry < -0.4 || b & PRESENT_PAD_UP) b |= 1u << 20;
    if (p.ry > 0.4 || b & PRESENT_PAD_DOWN) b |= 1u << 21;
    if (p.rx < -0.4 || b & PRESENT_PAD_LEFT) b |= 1u << 22;
    if (p.rx > 0.4 || b & PRESENT_PAD_RIGHT) b |= 1u << 23;
    unsigned ch = b ^ was;
    was = b;
    if (!ch) return;
    if (ch & PRESENT_PAD_A) post_button(0, !!(b & PRESENT_PAD_A));
    if (ch & PRESENT_PAD_B) post_button(1, !!(b & PRESENT_PAD_B));
    for (int i = 0; i < N(keys); i++) if (ch & keys[i].bit) post_key(keys[i].vk, !!(b & keys[i].bit));
    if (ch & b & PRESENT_PAD_BACK) post_key(VK_F10, 1);
    if (ch & b & (PRESENT_PAD_LB | PRESENT_PAD_RB)) {
        speed_step(b & PRESENT_PAD_RB ? 1 : -1, 0);
    }
}

static void confine_tick(void) {
    static int held;
    int want = g_opt.confine && !g_headless && in_front();
    if (want) {
        RECT r, now;
        GetClientRect(g_wnd, &r);
        MapWindowPoints(g_wnd, NULL, (POINT*)&r, 2);
        if (!GetClipCursor(&now) || !EqualRect(&now, &r)) ClipCursor(&r);
    } else if (held) ClipCursor(NULL);
    held = want;
}

/* ------------------------------------------------------------ messages */

/* W, A, S and D scroll the map too: they set the flags the game's arrow keys
 * set, where those work - in a mission, with no menu open, nothing being typed
 * and the cheats' editor (F11, letters of its own) off. The letters still reach
 * the game. By the keys' places, so the same four on every keyboard. */
static unsigned g_wasd;                   /* held: W A S D */
static const uint32_t k_scroll[4] = { 0x484520, 0x484528, 0x484524, 0x48452C };
int wasd_ok(void) {
    return MEM32(G_MODE) == 2 && !MEM32(0x5CA308) && !MEM32(0x4847B4) && !MEM8(0x4843E8);
}
static void wasd_key(const MSG* m) {
    static const uint8_t place[4] = { 0x11, 0x1E, 0x1F, 0x20 };
    int down = m->message == WM_KEYDOWN;
    if (m->lParam & (1 << 24)) return;
    for (int i = 0; i < 4; i++) {
        if ((m->lParam >> 16 & 0xFF) != place[i]) continue;
        if (down && !(g_wasd & 1u << i) && !(m->lParam & (1 << 30)) && wasd_ok() && GetKeyState(VK_CONTROL) >= 0 && !MEM32(0x484738)) {
            g_wasd |= 1u << i;
            MEM32(k_scroll[i]) = 1;
        } else if (!down && g_wasd & 1u << i) {
            g_wasd &= ~(1u << i);
            MEM32(k_scroll[i]) = 0;
        }
    }
}
static int g_nev;                         /* scripted input: needs no focus */
static void wasd_tick(void) {             /* a menu came up, or another window: let go */
    static uint8_t editor;
    if (editor | MEM8(0x4843E8)) MEM8(0x4847BC) = 2;     /* it blanks what it does not draw: draw all of it */
    editor = MEM8(0x4843E8);
    if (!g_wasd || (wasd_ok() && (g_nev || in_front()))) return;
    for (int i = 0; i < 4; i++) if (g_wasd & 1u << i) MEM32(k_scroll[i]) = 0;
    g_wasd = 0;
}

/* A right-click opens the settings wherever the game has no use for one: the
 * menus, the full pages and the top bar. On the map it lets go of what is
 * chosen, and held it scrolls (0x484700), so there it stays the game's. */
static void menu_place(void) {
    uint32_t mode = MEM32(G_MODE), view = MEM32(0x48443C);
    int map = mode == 2 && !MEM32(0x5CA308) && view != 2 && view != 3;
    present_title.menu_anywhere = !ui_options() && !setup_on() && !MEM32(0x484700) && (!map || (view < 2 && g_my < 41 - (int)bb_up));
}

/* A point of the client area on the picture. */
static void from_client(int* x, int* y) {
    POINT a, b;
    if (g_headless) return;
    to_client(0, 0, &a);
    to_client(dd_view_w() - 1, hs->mode_h - 1, &b);
    if (b.x > a.x && b.y > a.y) { *x = (*x - a.x) * (dd_view_w() - 1) / (b.x - a.x); *y = (*y - a.y) * (hs->mode_h - 1) / (b.y - a.y); }
}
void host_key(int vk, int down) { post_key(vk, down); }
void host_button(int right, int down) { post_button(right, down); }
void host_point(int x, int y) {
    POINT p;
    g_mx = clampi(x, -dd_side(), dd_view_w() - 1 + dd_side()); g_my = clampi(y, 0, hs->mode_h - 1);
    to_client(g_mx, g_my, &p);
    PostMessageA(g_wnd, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y));
}
/* Fingers: Windows says so itself, elsewhere lx_present.c does (WM_FINGER: which << 2 | what). */
static int finger(const MSG* m) {
    int id = (int)(m->wParam >> 2), what = (int)(m->wParam & 3), x = (short)LOWORD(m->lParam), y = (short)HIWORD(m->lParam);
#ifdef _WIN32
    if (m->message >= 0x245 && m->message <= 0x247) {        /* WM_POINTERUPDATE, DOWN, UP */
        static BOOL (WINAPI* type)(UINT32, DWORD*);
        static int looked;
        DWORD t = 0;
        POINT p = { x, y };
        if (!looked) { looked = 1; type = (BOOL (WINAPI*)(UINT32, DWORD*))GetProcAddress(GetModuleHandleA("user32"), "GetPointerType"); }
        if (!g_opt.touch || !type || !type(LOWORD(m->wParam), &t) || t != 2) return 0;       /* PT_TOUCH */
        ScreenToClient(g_wnd, &p);
        id = LOWORD(m->wParam); what = m->message == 0x246 ? 0 : m->message == 0x245 ? 1 : 2; x = p.x; y = p.y;
    } else
#endif
    if (m->message != WM_FINGER) return 0;
    if (!hs->mode_w) return 1;
    from_client(&x, &y);
    touch_finger(id, what, x, y);
    return 1;
}
static int finger_or_mouse(const MSG* m) {
    if (finger(m)) return 1;
    if (m->message < WM_MOUSEMOVE || m->message > WM_RBUTTONUP || !hs->mode_w) return 0;
    int x = (short)LOWORD(m->lParam), y = (short)HIWORD(m->lParam);
    from_client(&x, &y);
    return touch_mouse(m, x, y);
}
static void saw_message(const MSG* m) {
    if (m->hwnd != g_wnd) return;
    if (m->message == WM_KEYDOWN || m->message == WM_KEYUP) { wasd_key(m); ui_key(m); }
    build_button(m);
    if (m->message >= WM_MOUSEFIRST && m->message <= WM_MBUTTONDBLCLK && hs->mode_w) {
        int x = (short)LOWORD(m->lParam), y = (short)HIWORD(m->lParam);
        from_client(&x, &y);
        g_mx = clampi(x, -dd_side(), dd_view_w() - 1 + dd_side());
        g_my = clampi(y, 0, hs->mode_h - 1);
    }
}

/* The game polls for messages without ever waiting, so this is where each turn
 * of its loop begins: the pad, the settings, and a short rest when idle. */
static void shim_PeekMessageA(void) {
    if (g_cur_func == MAIN_LOOP && MEM32(G_MODE)) { if (g_easy_log) easy_tell(); do_net(); do_states(); if (options_language()) ui_page_fresh(); ach_tick(); net_main_loop(); ui_tick(g_mx, g_my); }
    if (g_cur_func == MAIN_LOOP) { if (g_opt.cheats && !net_live) MEM32(G_CHEATS) = 1; dd_view(); wasd_tick(); touch_tick(); menu_place(); }   /* a loaded state has its own */
    MSG* m = (MSG*)PTR(ARG(0));
    HWND w = (HWND)PTR(ARG(1));
    UINT lo = ARG(2), hi = ARG(3), rm = ARG(4);
    BOOL r;
    dd_late();
    mach_leave();
    switch (ui_asked()) { case 1: netui_host(g_wnd, NET_BATTLE); break; case 4: netui_host(g_wnd, NET_STORY); break; case 2: netui_join(g_wnd); break; case 3: g_net_want = 1; break; case 5: netui_map(g_wnd); }
    if (options_screen()) ui_page_fresh();
    if (!g_headless || g_pad_script) pad_tick();
    if (!g_headless) confine_tick();
    for (;;) {
        r = PeekMessageA(m, w, lo, hi, rm);
        if (!r) break;
        if (m->hwnd == g_wnd && m->message == WM_KEYDOWN && !(m->lParam & (1 << 30)) && (m->wParam == VK_F5 || m->wParam == VK_F8))
            g_want = m->wParam == VK_F5 ? 1 : -1;
        if (m->hwnd == g_wnd && (m->message == WM_KEYDOWN || m->message == WM_KEYUP) && (m->wParam == VK_F5 || m->wParam == VK_F8)) {
            if (!(rm & PM_REMOVE)) PeekMessageA(m, w, m->message, m->message, PM_REMOVE);
            continue;                     /* the save states' keys: not the game's (F5 plays a demo) */
        }
        if (m->hwnd == g_wnd && (finger_or_mouse(m) || ui_step(m))) {
            if (!(rm & PM_REMOVE)) PeekMessageA(m, w, m->message, m->message, PM_REMOVE);
            continue;
        }
        if (m->hwnd == g_wnd && m->message == WM_MOUSEWHEEL && MEM32(G_MODE) == 2) {
            if (!(rm & PM_REMOVE)) PeekMessageA(m, w, m->message, m->message, PM_REMOVE);
            ui_wheel(GET_WHEEL_DELTA_WPARAM(m->wParam));
            continue;
        }
        if (net_on && m->hwnd == g_wnd && m->message == WM_KEYDOWN && m->wParam == VK_F9) {
            if (!(rm & PM_REMOVE)) PeekMessageA(m, w, m->message, m->message, PM_REMOVE);
            netui_chat();
            continue;
        }
        if (!g_headless && present_takes_message(m)) {      /* a presenter key: never the game's */
            if (!(rm & PM_REMOVE)) PeekMessageA(m, w, m->message, m->message, PM_REMOVE);
            TranslateMessage(m);
            DispatchMessageA(m);
            continue;
        }
        saw_message(m);
        break;
    }
    if (!r && g_opt.speed <= 800) Sleep(1);      /* faster is for the tests */
    mach_enter();
    RET(r, 5);
}

static void shim_ExitProcess(void) {
    fprintf(stderr, "[exit] ExitProcess(%u) after %ld frames\n", ARG(0), dd_frames());
    net_goodbye();
    sound_finish();
    fflush(stderr);
    ExitProcess(ARG(0));
}

/* ------------------------------------------------------------ scripted input */

/* --key NAME@MS[+HOLD] (60000 or more: never let go), --click X,Y@MS, --rclick, --move X,Y@MS, --shot FILE@MS,
 * --state-save N@MS, --state-load N@MS, --quit MS: from the window's opening. */
enum { E_KEY, E_CLICK, E_RCLICK, E_MOVE, E_SHOT, E_STATE, E_MISSION, E_PAD, E_SAY, E_DROP, E_FELL, E_BRING, E_WHEEL, E_DRAG, E_DLG, E_FINGER, E_QUIT };
static struct { int kind, x, y; DWORD at, hold; char path[MAX_PATH]; } g_ev[200];
static int g_nev;
static int parse_event(int kind, const char* s) {
    if (g_nev >= 200) return 0;
    int i = g_nev;
    unsigned at = 0, hold = 80;
    char name[MAX_PATH] = "";
    if (kind == E_QUIT) at = strtoul(s, NULL, 0);
    else if (sscanf(s, "%259[^@]@%u+%u", name, &at, &hold) < 2) return 0;
    if (kind == E_KEY && (g_ev[i].x = present_pad_key_vk(name)) <= 0) return 0;
    if ((kind == E_CLICK || kind == E_RCLICK || kind == E_MOVE) && sscanf(name, "%d,%d", &g_ev[i].x, &g_ev[i].y) != 2) return 0;
    if (kind == E_STATE || kind == E_MISSION || kind == E_DROP || kind == E_FELL || kind == E_BRING || kind == E_WHEEL) g_ev[i].x = atoi(name);
    if (kind == E_DRAG) {                 /* X,Y,X2,Y2 */
        int a, b, c, d;
        if (sscanf(name, "%d,%d,%d,%d", &a, &b, &c, &d) != 4) return 0;
        g_ev[i].x = MAKELONG(a, b); g_ev[i].y = MAKELONG(c, d);
    }
    if (kind == E_FINGER) {               /* WHICH,WHAT,X,Y: 0 down, 1 moved, 2 up */
        int a, b, c, d;
        if (sscanf(name, "%d,%d,%d,%d", &a, &b, &c, &d) != 4) return 0;
        g_ev[i].x = a << 2 | b; g_ev[i].y = MAKELONG(c, d);
    }
    if (kind == E_PAD) {                  /* LX,LY,BUTTONS: hundredths of the stick, XInput's bits in hex */
        int x, y; unsigned b;
        if (sscanf(name, "%d,%d,%x", &x, &y, &b) != 3) return 0;
        g_ev[i].x = MAKELONG(x, y); g_ev[i].y = (int)b; g_pad_script = 1;
    }
    if (kind == E_SAY || kind == E_DLG) strcpy(g_ev[i].path, name);
    if (kind == E_SHOT) GetFullPathNameA(name, MAX_PATH, g_ev[i].path, NULL);
    g_ev[i].kind = kind; g_ev[i].at = at; g_ev[i].hold = hold;
    g_nev++;
    return 1;
}
static int by_time(const void* a, const void* b) { DWORD x = *(DWORD*)((char*)a + 12), y = *(DWORD*)((char*)b + 12); return x < y ? -1 : x > y; }
static DWORD WINAPI script(LPVOID unused) {
    (void)unused;
    while (!g_wnd) Sleep(5);
    DWORD t0 = GetTickCount();
    for (int i = 0; i < g_nev; i++) {
        while ((LONG)(GetTickCount() - t0 - g_ev[i].at) < 0) Sleep(2);
        int k = g_ev[i].kind;
        if (k == E_KEY) { post_key(g_ev[i].x, 1); if (g_ev[i].hold < 60000) { Sleep(g_ev[i].hold); post_key(g_ev[i].x, 0); } }
        else if (k == E_SHOT) dd_shot(g_ev[i].path);
        else if (k == E_STATE) g_want = g_ev[i].x;
        else if (k == E_PAD) {
            g_test_pad.lx = (short)LOWORD(g_ev[i].x) / 100.0f; g_test_pad.ly = (short)HIWORD(g_ev[i].x) / 100.0f; g_test_pad.buttons = (unsigned)g_ev[i].y;
            Sleep(g_ev[i].hold);
            memset(&g_test_pad, 0, sizeof g_test_pad);
        }
        else if (k == E_MISSION) start_mission(g_ev[i].x);
        else if (k == E_SAY) { extern const char* g_test_line; if (net_on) net_chat(g_ev[i].path); else g_test_line = g_ev[i].path; }
        else if (k == E_DROP) net_drop(g_ev[i].x);
        else if (k == E_BRING) { ach_casual("debug"); ach_bring(g_ev[i].x); }
        else if (k == E_FELL) { ach_casual("debug"); quick_fell(g_ev[i].x); }
        else if (k == E_FINGER) PostMessageA(g_wnd, WM_FINGER, (WPARAM)g_ev[i].x, g_ev[i].y);
        else if (k == E_DLG) netui_answer(g_ev[i].path);
        else if (k == E_WHEEL) PostMessageA(g_wnd, WM_MOUSEWHEEL, MAKEWPARAM(0, g_ev[i].x * WHEEL_DELTA), 0);
        else if (k == E_DRAG) {
            g_mx = LOWORD(g_ev[i].x); g_my = HIWORD(g_ev[i].x);
            PostMessageA(g_wnd, WM_MOUSEMOVE, 0, g_ev[i].x); Sleep(60); post_button(0, 1); Sleep(60);
            g_mx = LOWORD(g_ev[i].y); g_my = HIWORD(g_ev[i].y);
            PostMessageA(g_wnd, WM_MOUSEMOVE, MK_LBUTTON, g_ev[i].y); Sleep(100); post_button(0, 0);
        }
        else if (k == E_QUIT) { fprintf(stderr, "[script] quit after %ld frames\n", dd_frames()); sound_finish(); pace_report(); pace_compose(); bb_path_report(); fflush(stderr); ExitProcess(0); }
        else {
            POINT p;
            to_client(g_ev[i].x, g_ev[i].y, &p);
            PostMessageA(g_wnd, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y));
            Sleep(60);
            g_mx = g_ev[i].x; g_my = g_ev[i].y;
            if (k != E_MOVE) { post_button(k == E_RCLICK, 1); Sleep(g_ev[i].hold); post_button(k == E_RCLICK, 0); }
        }
    }
    return 0;
}

/* ------------------------------------------------------------ reports */

recomp_func_t recomp_lookup_manual(uint32_t va) { (void)va; return NULL; }

static void report(const char* why) {
    fprintf(stderr, "%s (thread %lu)\n  in lifted sub_%08X, last native call %s, %ld frames, mode %u\n", why, GetCurrentThreadId(), g_cur_func, g_cur_import, dd_frames(), MEM32(G_MODE));
    fprintf(stderr, "  eax=%08X ecx=%08X edx=%08X ebx=%08X esp=%08X ebp=%08X esi=%08X edi=%08X\n",
            g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi);
    native32_dump_icalls(40);
    recomp_dump_trace(why);
    fflush(stderr);
}
static LONG CALLBACK crash(EXCEPTION_POINTERS* ep) {
    EXCEPTION_RECORD* r = ep->ExceptionRecord;
    if ((r->ExceptionCode & 0xF0000000u) != 0xC0000000u) return EXCEPTION_CONTINUE_SEARCH;
    char s[160];
    sprintf(s, "\n=== fault 0x%08lX at 0x%p, address 0x%08lX ===", r->ExceptionCode, r->ExceptionAddress,
            r->NumberParameters >= 2 ? (unsigned long)r->ExceptionInformation[1] : 0ul);
    report(s);
    if (!g_headless) {
        ClipCursor(NULL);
        MessageBoxA(NULL, "Beasts & Bumpkins has stopped on an error. bumpkins.log beside the program says where.", BB_NAME, MB_ICONERROR);
    }
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_CONTINUE_SEARCH;
}
static DWORD WINAPI watchdog(LPVOID unused) {
    (void)unused;
    Sleep(g_watchdog_s * 1000);
    report("\n[watchdog] time is up");
    TerminateProcess(GetCurrentProcess(), 4);
    return 0;
}

static native32_shim_t g_shims[] = {
    { "GetModuleHandleA", shim_GetModuleHandleA }, { "GetModuleFileNameA", shim_GetModuleFileNameA },
    { "GetCommandLineA", shim_GetCommandLineA }, { "GetStdHandle", shim_GetStdHandle },
    { "SetUnhandledExceptionFilter", shim_SetUnhandledExceptionFilter },
    { "FindResourceA", shim_FindResourceA }, { "LoadResource", shim_LoadResource }, { "LoadImageA", shim_LoadImageA },
    { "RegOpenKeyExA", shim_RegOpenKeyExA }, { "RegEnumValueA", shim_RegEnumValueA },
    { "RegCloseKey", shim_RegCloseKey }, { "RegDeleteKeyA", shim_RegDeleteKeyA },
    { "GetLogicalDriveStringsA", shim_GetLogicalDriveStringsA }, { "GetDriveTypeA", shim_GetDriveTypeA },
    { "GetDiskFreeSpaceA", shim_GetDiskFreeSpaceA }, { "GetVolumeInformationA", shim_GetVolumeInformationA },
    { "timeSetEvent", shim_timeSetEvent }, { "timeKillEvent", shim_timeKillEvent },
    { "MessageBoxA", shim_MessageBoxA }, { "CreateWindowExA", shim_CreateWindowExA },
    { "SetCursorPos", shim_SetCursorPos }, { "PeekMessageA", shim_PeekMessageA }, { "ExitProcess", shim_ExitProcess },
    { "DirectDrawCreate", shim_DirectDrawCreate },
    MEM_SHIMS, FILE_SHIMS, SOUND_SHIMS,
};

static DWORD WINAPI game_thread(LPVOID unused) {
    (void)unused;
    native32_call_guest(bb_entry_va, 0, NULL);
    fprintf(stderr, "[exit] the entry returned %08X\n", g_eax);
    ExitProcess(g_eax);
}

static void folder(const char* name, char* out, int make) {
    GetFullPathNameA(name, MAX_PATH - 1, out, NULL);
    if (make) CreateDirectoryA(out, NULL);
    if (out[strlen(out) - 1] != '\\') strcat(out, "\\");
}

/* Where all this program keeps goes: --data DIR, or what RecompLauncher says, or
 * beside the program. The ini's name is given from the program's own folder. */
static char g_root[MAX_PATH], g_ini[MAX_PATH + 16];
static void root_find(int argc, char** argv, const char* here) {
    const char* d = getenv("RECOMPLAUNCHER_DATA");
    char rel[MAX_PATH];
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--data")) d = argv[i + 1];
    folder(d && *d ? d : here, g_root, d && *d);
    if (!d || !*d) return;
    if (PathRelativePathToA(rel, here, FILE_ATTRIBUTE_DIRECTORY, g_root, FILE_ATTRIBUTE_DIRECTORY)) {
        _snprintf(g_ini, sizeof g_ini - 1, "%s%sbumpkins.ini", rel, rel[strlen(rel) - 1] == '\\' ? "" : "\\");
        present_title.ini = g_ini;
    }
}
static void say_progress(int percent, const char* what) { printf("progress %.2f %s\n", percent < 0 ? 1.0 : percent / 100.0, what); fflush(stdout); }
/* --prepare --disc FILE: the setup without a window, for launchers. */
static int prepare(int argc, char** argv) {
    const char* from = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--disc") && i + 1 < argc) from = argv[i + 1];
        else if (!strncmp(argv[i], "--disc=", 7)) from = argv[i] + 7;
    }
    if (!from && disc_ready(g_root)) { say_progress(-1, "Already built"); return 0; }
    if (from && disc_import(from, g_root, say_progress)) return 0;
    printf("wrong-input game %s\n", from ? disc_error() : "Choose your Beasts & Bumpkins disc image.");
    printf("%s\n", from ? disc_error() : "No disc image was given (--disc FILE).");
    fflush(stdout);
    return 1;
}

int main(int argc, char** argv) {
    char here[MAX_PATH], dflt[4][MAX_PATH];
    const char *game, *music, *saves, *wav = NULL, *net_to = NULL, *net_name = "Tester", *net_pass = "";
    int net_test = 0, net_mode = 0;
    GetModuleFileNameA(NULL, here, MAX_PATH);
    strrchr(here, '\\')[1] = 0;
    root_find(argc, argv, here);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--prepare")) return prepare(argc, argv);
        if (!strcmp(argv[i], "--version")) { puts(BB_NAME " " BB_VERSION); return 0; }
    }
    static const char* names[4] = { "game", "music", "saves", "states" };
    for (int i = 0; i < 4; i++) _snprintf(dflt[i], MAX_PATH - 1, "%s%s", g_root, names[i]);
    game = dflt[0]; music = dflt[1]; saves = dflt[2];
    const char* states = dflt[3];
    present_load_settings();
    opt_load();
    for (int i = 1; i < argc; i++) {
        int n = recomp_trace_arg(argc, argv, i);
        const char* a = argv[i];
        const char* v = i + 1 < argc ? argv[i + 1] : NULL;
        static const struct { const char* n; int k; } evs[] = { { "--key", E_KEY }, { "--click", E_CLICK }, { "--rclick", E_RCLICK },
            { "--move", E_MOVE }, { "--shot", E_SHOT }, { "--state", E_STATE }, { "--mission", E_MISSION }, { "--fell", E_FELL }, { "--bring", E_BRING }, { "--pad", E_PAD },
            { "--say", E_SAY }, { "--drop", E_DROP }, { "--wheel", E_WHEEL }, { "--dlg", E_DLG }, { "--drag", E_DRAG }, { "--finger", E_FINGER }, { "--quit", E_QUIT } };
        int e = 0;
        if (n) { i += n - 1; continue; }
        if (present_arg(argc, argv, &i)) continue;
        while (e < N(evs) && strcmp(a, evs[e].n)) e++;
        if (e < N(evs) && v) { if (!parse_event(evs[e].k, v)) { fprintf(stderr, "bad %s %s\n", a, v); return 1; } i++; }
        else if (!strcmp(a, "--headless")) g_headless = 1;
        else if (!strcmp(a, "--game") && v) game = argv[++i];
        else if (!strcmp(a, "--data") && v) i++;
        else if (!strcmp(a, "--music") && v) music = argv[++i];
        else if (!strcmp(a, "--saves") && v) saves = argv[++i];
        else if (!strcmp(a, "--states") && v) states = argv[++i];
        else if (!strcmp(a, "--wav") && v) wav = argv[++i];
        else if (!strcmp(a, "--speed") && v) g_opt.speed = clampi(atoi(argv[++i]), 25, 6400);
        else if (!strcmp(a, "--toolbar") && v) g_opt.tiles = clampi(atoi(argv[++i]), 0, 2);
        else if (!strcmp(a, "--width") && v) g_opt.width = clampi(atoi(argv[++i]), 640, 1120);
        else if (!strcmp(a, "--pace")) g_pace = g_opt.background = 1;
        else if (!strcmp(a, "--check-paths")) g_check_paths = 1;
        else if (!strcmp(a, "--net-log")) g_net_log = 1;
        else if (!strcmp(a, "--net-fall") && v) g_net_fall = atoi(argv[++i]);
        else if (!strcmp(a, "--net-dump") && v) g_net_dump = fopen(argv[++i], "wb");
        else if (!strcmp(a, "--net-found")) g_net_log = 2;
        else if (!strcmp(a, "--net-host") && v) net_test = atoi(argv[++i]);          /* port: on this PC only */
        else if (!strcmp(a, "--net-join") && v) net_to = argv[++i];
        else if (!strcmp(a, "--net-name") && v) net_name = argv[++i];
        else if (!strcmp(a, "--net-pass") && v) net_pass = argv[++i];
        else if (!strcmp(a, "--net-mode") && v) net_mode = atoi(argv[++i]);
        else if (!strcmp(a, "--battle") && v) g_battle_test = argv[++i];
        else if (!strcmp(a, "--lands") && v) g_battle_lands = atoi(argv[++i]);
        else if (!strcmp(a, "--battle-map") && v) g_battle_map = argv[++i];
        else if (!strcmp(a, "--wizard")) g_test_wizard = 1;
        else if (!strcmp(a, "--quick") && v) g_quick_seed = atoi(argv[++i]);
        else if (!strcmp(a, "--build") && v) g_test_build = argv[++i];
        else if (!strcmp(a, "--plague") && v) { extern int g_test_plague; g_test_plague = clampi(atoi(argv[++i]), 1, 100000); }
        else if (!strcmp(a, "--tiles") && v) g_test_tiles = clampi(atoi(argv[++i]), 0, 64);
        else if (!strcmp(a, "--watchdog") && v) g_watchdog_s = strtoul(argv[++i], NULL, 0);
        else if (!strcmp(a, "--skip-intro")) g_opt.skip_intro = 1;
        else if (!strcmp(a, "--skip-videos")) g_opt.skip_intro = 2;
        else if (!strcmp(a, "--touch")) g_opt.touch = 1;
        else if (!strcmp(a, "--cheats")) g_opt.cheats = 1;
        else if (!strcmp(a, "--easy")) g_opt.easy = 1;
        else if (!strcmp(a, "--easy-log")) g_easy_log = 1;
        else if (!strcmp(a, "--trace-files")) g_trace_files = 1;
        else if (!strcmp(a, "--trace-ddraw")) g_trace_dd = 1;
        else if (!strcmp(a, "--trace-native")) native32_trace_native = 1;
        else { fprintf(stderr, "unknown option %s\n", a); return 1; }
    }
    static char wavpath[MAX_PATH];
    if (wav) { GetFullPathNameA(wav, MAX_PATH, wavpath, NULL); wav = wavpath; }
    folder(game, g_game_dir, 0);
    folder(music, g_music_dir, 0);
    folder(saves, g_save_dir, 1);
    folder(states, g_state_dir, 1);
    if (game == dflt[0] && !disc_ready(g_root)) {          /* the first start */
        if (g_headless) { fprintf(stderr, "no game files: --prepare --disc FILE\n"); return 20; }
        present_dpi_aware();
        if (!disc_ask(g_root)) return 20;
    }
    _snprintf(g_guest_exe, sizeof g_guest_exe - 1, "%sBEASTS.EXE", g_game_dir);
    _snprintf(g_guest_cmdline, sizeof g_guest_cmdline - 1, "\"%s\"", g_guest_exe);

    /* The game's addresses are held from the process's start (it runs twice:
     * the first one only holds them and waits). */
    native32_hold_range(BB_ARENA, BB_ARENA_SIZE);
    native32_guest_stack(BB_ARENA, BB_STACK_SIZE);
    if (!native32_hold_image(g_guest_exe, BB_BASE)) fprintf(stderr, "[host] the game's addresses could not be held\n");
    if (!g_headless) {
        /* started from Explorer there is nowhere for messages: bumpkins.log */
        char log[MAX_PATH];
        if (GetFileType(GetStdHandle(STD_ERROR_HANDLE)) == FILE_TYPE_UNKNOWN) {
            _snprintf(log, sizeof log - 1, "%sbumpkins.log", g_root);
            if (freopen(log, "w", stderr)) setvbuf(stderr, NULL, _IONBF, 0);
        }
        present_dpi_aware();
    }
    if (!mem_init()) { fprintf(stderr, "[host] no memory at 0x%08X\n", BB_ARENA); return 1; }
    timeBeginPeriod(1);
    clock_now();
    native32_init();
    AddVectoredExceptionHandler(0, crash);
    if (!native32_map(g_guest_exe, BB_BASE)) {
        fprintf(stderr, "cannot map %s\n", g_guest_exe);
        if (!g_headless) MessageBoxA(NULL, "The game's files could not be loaded. Delete the folder \"game\" and start again to copy them from your disc.", BB_NAME, MB_ICONERROR);
        return 1;
    }
    if (native32_bind(BB_BASE, g_shims, N(g_shims)) != 0) return 1;
    cheats_set();
    ach_start();
    SetCurrentDirectoryA(g_game_dir);
    title_mute(g_present.muted);
    sound_init(wav);
    if (g_watchdog_s) CloseHandle(CreateThread(NULL, 0, watchdog, NULL, 0, NULL));
    if (g_nev) { qsort(g_ev, g_nev, sizeof g_ev[0], by_time); CloseHandle(CreateThread(NULL, 0, script, NULL, 0, NULL)); }
    if (net_test) net_host(net_test, net_mode, net_name, net_pass, 1);
    if (net_to) net_join(net_to, net_name, net_pass);
    HANDLE t = CreateThread(NULL, 64u << 20, game_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    WaitForSingleObject(t, INFINITE);
    return 0;
}
