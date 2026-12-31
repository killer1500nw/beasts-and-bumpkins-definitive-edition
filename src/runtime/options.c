/*
 * Beasts & Bumpkins - the options, as pages of the game's own menu.
 *
 * Sound, the screen, the language and the mouse: the same settings as in the
 * F10 menu (host.c), on the title's menu and on the one during a game (ui.c
 * has the pages). A click takes the next value; the right button, the wheel
 * and the arrow keys go back and forth.
 */
#include "bb.h"
#include "net.h"
#include "recomp_funcs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "present/present.h"

#define N(a) (int)(sizeof a / sizeof a[0])
#define LANGUAGE 0x484264u                /* the game's: 0 English, German, French, Italian, Spanish */

static const char* const k_tongue[] = { "ENGLISH", "DEUTSCH", "FRANCAIS", "ITALIANO", "ESPANOL" };
static const struct { int width, w, h; const char* name; } k_shape[] = {
    { 640, 4, 3, "OFF  4:3 AS IN 1997" }, { 768, 16, 10, "16:10" }, { 856, 16, 9, "16:9" }, { 1120, 21, 9, "21:9" } };

/* ---- the window: changed where messages are, not in the middle of the game's turn ---- */

static volatile LONG g_screen;            /* 1 full screen or not, 2 the size in g_size */
static int g_size[2];
static int shape(void) { int i = N(k_shape) - 1; while (i && k_shape[i].width > g_opt.width) i--; return i; }

#ifdef _WIN32
static void room(int* w, int* h) {        /* the largest picture a window has room for */
    MONITORINFO mi = { sizeof mi };
    RECT r = { 0, 0, 0, 0 };
    *w = 1920; *h = 1080;
    if (!g_wnd || !GetMonitorInfoA(MonitorFromWindow(g_wnd, MONITOR_DEFAULTTONEAREST), &mi)) return;
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    *w = mi.rcWork.right - mi.rcWork.left - (r.right - r.left);
    *h = mi.rcWork.bottom - mi.rcWork.top - (r.bottom - r.top);
}
#else
void lx_room(int* w, int* h);
static void room(int* w, int* h) { lx_room(w, h); }
#endif

/* The next larger or smaller size of the map's shape, round again at the end. */
static void size_step(int way) {
    static const short tall[] = { 600, 720, 900, 1080, 1200, 1440, 1800, 2160 };
    int s = shape(), w = 0, h = 0, rw, rh, n = 0, at[N(tall)];
    room(&rw, &rh);
    present_client(&w, &h);
    for (int i = 0; i < N(tall); i++) if (tall[i] <= rh && tall[i] * k_shape[s].w / k_shape[s].h <= rw) at[n++] = tall[i];
    if (!n) return;
    int i = 0;
    if (way > 0) { while (i < n && at[i] <= h) i++; if (i == n) i = 0; }
    else { i = n - 1; while (i >= 0 && at[i] >= h) i--; if (i < 0) i = n - 1; }
    g_size[0] = at[i] * k_shape[s].w / k_shape[s].h; g_size[1] = at[i];
    InterlockedExchange(&g_screen, 2);
}
/* Called where messages are. 1: something changed, the page is to be written again. */
int options_screen(void) {
    int what = (int)InterlockedExchange(&g_screen, 0);
    if (!what) return 0;
    if (what == 1) present_set_fullscreen(!g_present.fullscreen);
    else present_resize(g_size[0], g_size[1]);
    present_save_settings();
    return 1;
}

/* ---- the language, without a new start ----
 * What the game read at its start in one language is read again in the other:
 * its texts, the villagers' voices, and the pictures with words in them. The
 * boxes of speech and of the missions' texts are opened under their new names. */

enum { SPEECH = 0x5F7360, TEXTS = 0x5D1028, MISC = 0x5E4198, OPEN = 0x100, VOICES = 0x5590E8, VIDEO = 0x4EEBC8, TEXT = 0x6034E8 };
static uint32_t ask(recomp_func_t fn, uint32_t ecx, int n, const uint32_t* a) {      /* as guest(), and what it answers */
    uint32_t r[8] = { g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi }, v;
    while (n--) { g_esp -= 4; MEM32(g_esp) = a[n]; }
    g_esp -= 4; MEM32(g_esp) = 0;
    g_ecx = ecx;
    fn();
    v = g_eax;
    g_eax = r[0]; g_ecx = r[1]; g_edx = r[2]; g_ebx = r[3]; g_esp = r[4]; g_ebp = r[5]; g_esi = r[6]; g_edi = r[7];
    return v;
}
static uint32_t ask_text(recomp_func_t fn, uint32_t ecx, const char* s, int n, uint32_t more) {       /* the text on the game's stack */
    uint32_t esp = g_esp, a[2];
    g_esp -= 32;
    strncpy((char*)PTR(g_esp), s, 31); MEM8(g_esp + 31) = 0;
    a[0] = g_esp; a[1] = more;
    uint32_t v = ask(fn, ecx, n, a);
    g_esp = esp;
    return v;
}
static int is_there(const char* form, int l) {
    char p[MAX_PATH + 32], n[24];
    sprintf(n, form, l);
    _snprintf(p, sizeof p - 1, "%s%s", g_game_dir, n); p[sizeof p - 1] = 0;
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}
int options_language_there(int l) { return l >= 0 && l < N(k_tongue) && is_there("speech%d.box", l) && is_there("mistext%d.box", l); }

static void box_of(uint32_t box, const char* form, int l) {
    int open = MEM32(box + OPEN) != 0;
    if (open) ask(sub_00466C1E, box, 0, NULL);
    sprintf((char*)PTR(box), form, l);
    if (open) ask(sub_00466B99, box, 0, NULL);
}
static void voices(void) {
    int open = MEM32(SPEECH + OPEN) != 0, n = 0, gone = 0;
    ask(sub_0046A950, 0, 0, NULL);        /* nobody speaks now */
    if (!open) ask(sub_00466B99, SPEECH, 0, NULL);
    for (uint32_t v = MEM32(VOICES + 0xC); v; v = MEM32(v)) {
        if (!(MEM32(v + 0x36) & 1)) continue;                 /* a noise: the same in every language */
        uint32_t name = v + 0x3E, in = ask(sub_00466C66, SPEECH, 1, &name);
        if (!in) { gone++; continue; }                        /* keeps the old one */
        uint32_t end[2] = { 0, 2 }, start[2] = { 0, 0 }, size = ask(sub_00466EC2, in, 2, end), to = size ? ask(sub_0046C060, 0, 1, &size) : 0;
        ask(sub_00466EC2, in, 2, start);
        if (to) {
            uint32_t a[2] = { to, size }, old = MEM32(v + 0x20);
            ask(sub_00466E10, in, 2, a);
            MEM32(v + 0x20) = to; MEM32(v + 0x24) = size;
            if (old) ask(sub_0046C110, 0, 1, &old);
            n++;
        }
        ask(sub_00466D59, SPEECH, 1, &in);
    }
    if (!open) ask(sub_00466C1E, SPEECH, 0, NULL);
    fprintf(stderr, "[language] %d voices, %d missing\n", n, gone);
}
static void picture(uint32_t at, const char* name) {
    uint32_t p = MEM32(VIDEO + 0x20EC2);                      /* the game keeps its pictures in a list */
    while (p && _stricmp((const char*)PTR(p), name)) p = MEM32(p + 0x2F6);
    if (!p) p = ask_text(sub_0042F320, VIDEO, name, 2, 1);
    if (p) MEM32(at) = p;
}
/* Texts the game copied at its start to where it uses them, the names of
 * things, people and jobs: where each is, and its number among the texts. (The
 * places that hold the same number's text when it is started in each of the
 * five languages.) */
static const struct { uint32_t at; int text; } k_name[] = {
    {0x5CABEE,175}, {0x5E43D8,142}, {0x5E43FC,136}, {0x5E4420,66}, {0x5E4444,142}, {0x5E4468,68}, {0x5E448C,146}, {0x5E44B0,150},
    {0x5E44D4,149}, {0x5E44F8,142}, {0x5E451C,147}, {0x5E4540,148}, {0x5E4564,152}, {0x5E4588,248}, {0x5E45AC,142}, {0x5E45D0,142}, {0x5E45F4,142},
    {0x5E4618,142}, {0x5E463C,142}, {0x5E4660,9}, {0x5E4684,142}, {0x5E46A8,142}, {0x5E5DE0,21}, {0x5E5F04,22}, {0x5E6028,23}, {0x5E614C,38},
    {0x5E6270,24}, {0x5E6394,25}, {0x5E64B8,31}, {0x5E65DC,30}, {0x5E6700,26}, {0x5E6824,33}, {0x5E6948,32}, {0x5E6A6C,36}, {0x5E6B90,37},
    {0x5E6CB4,34}, {0x5E6DD8,35}, {0x5E6EFC,42}, {0x5E7020,39}, {0x5E7144,40}, {0x5E7268,41}, {0x5E738C,27}, {0x5E74B0,28}, {0x5E75D4,29},
    {0x5E76F8,43}, {0x5E781C,44}, {0x5E7940,45}, {0x5E7A64,46}, {0x5E7B88,47}, {0x5E7CAC,48}, {0x5E7DD0,49}, {0x5E7EF4,50}, {0x5E8018,51},
    {0x5E813C,52}, {0x5E8260,53}, {0x5E8384,54}, {0x5F6F59,7}, {0x5F6F7A,8}, {0x5F6FBC,9}, {0x5F6FDD,11}, {0x5F7040,15}, {0x5F720E,13}, {0x5F722F,16},
    {0x5F7292,16}, {0x6025D6,198}, {0x60264A,199}, {0x6026BE,200}, {0x602732,201}, {0x6027A6,202}, {0x60281A,203}, {0x60288E,204}, {0x602902,205},
    {0x6029EA,207}, {0x602A5E,208}, {0x602AD2,209}, {0x602B46,210}, {0x602BBA,211}, {0x602C2E,212}, {0x602CA2,213}, {0x602D16,214}, {0x602D8A,215},
    {0x602DFE,216}, {0x602E72,217}, {0x602EE6,218}, {0x602F5A,219}, {0x602FCE,220}, {0x603042,221}, {0x6030B6,222}, {0x60314C,223}, {0x60318C,203},
    {0x6031CC,225}, {0x60320C,226}, {0x60324C,227}, {0x663538,55}, {0x6638CA,60}, {0x663C5C,61}, {0x664712,55}, {0x664AA4,55}, {0x664E36,98},
    {0x669CC2,90}, {0x66B5C0,95}, {0x66B952,97}, {0x66C076,133}, {0x66DD06,74}, {0x66EB4E,63}, {0x66F272,62}, {0x66F604,75}, {0x67044C,128},
    {0x670F02,91}, {0x6720DC,84}, {0x672B92,76}, {0x6740FE,92}, {0x674BB4,70}, {0x674F46,73}, {0x676844,87}, {0x678142,96}, {0x6784D4,73},
    {0x678866,69}, {0x678BF8,67}, {0x67931C,121}, {0x67A4F6,82}, {0x67A888,83}, {0x67BDF4,66}, {0x67C186,68}, {0x67C8AA,61}, {0x67CC3C,65},
    {0x67CFCE,64}, {0x67D360,88}, {0x67D6F2,62}, {0x67DA84,74}, {0x67DE16,63}, {0x67E8CC,90}, {0x67EC5E,76}, {0x67EFF0,75}, {0x67F714,84},
    {0x67FAA6,60}, {0x6801CA,85}, {0x68055C,85}, {0x6813A4,72}, {0x6833C6,99}, {0x683758,129}, {0x683AEA,77}, {0x683E7C,77}, {0x684CC4,78},
    {0x685056,78}, {0x6853E8,79}, {0x68577A,79}, {0x685B0C,81}, {0x685E9E,81}, {0x6865C2,89}, {0x686954,89}, {0x686CE6,105}, {0x687078,107},
    {0x68740A,118}, {0x68779C,119}, {0x687B2E,120}, {0x68909A,86}, {0x68942C,86}, {0x6897BE,103}, {0x689B50,106}, {0x68A274,122}, {0x68A606,87},
    {0x68A998,123}, {0x68AD2A,108}, {0x68B0BC,109}, {0x68B44E,124}, {0x68B7E0,134}, {0x68BB72,135}, {0x68BF04,136}, {0x68C296,137}, {0x68C628,120},
    {0x68C9BA,139}, {0x68CD4C,140}, {0x68D802,141}, {0x68DB94,125}, {0x68DF26,126}, {0x68E2B8,110}, {0x68E64A,111}, {0x68E9DC,104}, {0x68F824,112},
    {0x68FBB6,113}, {0x68FF48,115}, {0x69066C,100}, {0x6909FE,101}, {0x690D90,100}, {0x6914B4,272}, {0x691846,80}, {0x691BD8,80}, {0x6922FC,114},
    {0x69268E,116}, {0x692A20,117}, {0x692DB2,130}, {0x693144,131}, {0x6934D6,56}, {0x693868,58}, {0x693BFA,132}, {0x693F8C,57}, {0x69431E,94},
    {0x6946B0,94}, {0x694A42,93}, {0x69588A,93}, {0x6AFB38,17}, {0x6AFB5C,19}, {0x6AFB80,20}, {0x6AFBA4,18} };
/* At the main loop's next turn after the player chose, and after a saved state
 * in another language. While playing together it waits: the copies are to do
 * the same things. 1: done. */
int options_language(void) {
    static const char* const pic[] = { "eng", "ger", "fre", "ita", "spa" };
    int l = g_opt.language;
    char s[24];
    if ((int)MEM32(LANGUAGE) == l || net_on || (MEM32(G_MODE) != 1 && MEM32(G_MODE) != 2)) return 0;
    if (!options_language_there(l)) { g_opt.language = (int)MEM32(LANGUAGE); opt_keep(); note("that language is not on this disc"); return 1; }
    MEM32(LANGUAGE) = (uint32_t)l;
    box_of(SPEECH, "speech%d.box", l);
    box_of(TEXTS, "mistext%d.box", l);
    ask(sub_00466B99, MISC, 0, NULL);
    uint8_t its[N(k_name)];               /* still the game's own word: cut content has names of ours there */
    for (int i = 0; i < N(k_name); i++) { uint32_t t = MEM32(TEXT + 4 * k_name[i].text); its[i] = t && !strcmp((const char*)PTR(k_name[i].at), (const char*)PTR(t)); }
    sprintf(s, "strings%d.txt", l); ask_text(sub_0042A870, 0, s, 1, 0);
    for (int i = 0; i < N(k_name); i++) { uint32_t t = MEM32(TEXT + 4 * k_name[i].text); if (its[i] && t) strcpy((char*)PTR(k_name[i].at), (const char*)PTR(t)); }
    voices();
    sprintf(s, "%s01.mfb", pic[l]); picture(0x69C738, s);
    sprintf(s, "%s02.mfb", pic[l]); picture(0x5ECF9C, s);
    sprintf(s, "btit%d.mfb", l); picture(0x6AFF34, s);
    fprintf(stderr, "[language] %s\n", k_tongue[l]);
    return 1;
}

/* ---- what the pages say, and what a line does ---- */

static int languages(int* l) { int n = 0; for (int i = 0; i < N(k_tongue); i++) if (options_language_there(i) || i == g_opt.language) l[n++] = i; return n; }

/* Line i of a page; 0: there is none. *plain: only words, not to be chosen. */
int options_line(int page, int i, char* s, int* plain) {
    int l[8], n;
    *plain = 0;
    switch (page) {
    case O_ROOT: { static const char* const t[] = { "SOUND", "SCREEN", "LANGUAGE", "CONTROLS", "DIFFICULTY" }; if (i >= N(t)) return 0; strcpy(s, t[i]); return 1; }
    case O_SOUND:
        if (i > 2) return 0;
        if (i == 2) sprintf(s, "ALARM WHEN ATTACKED  %s", g_opt.alarm ? "ON" : "OFF");
        else sprintf(s, i ? "SOUND EFFECTS  %d%%" : "MUSIC  %d%%", i ? g_opt.sfx : g_opt.music);
        return 1;
    case O_SCREEN: {
        int w = 0, h = 0;
        if (i > 4) return 0;
        if (i == 4) sprintf(s, "VIDEOS  %s", g_opt.skip_intro == 2 ? "SKIP ALL" : g_opt.skip_intro ? "SKIP THE INTRO" : "PLAY ALL");
        if (i == 3) sprintf(s, "BOTTOM TOOLBAR  %s", g_opt.tiles == 2 ? "BIGGEST" : g_opt.tiles ? "BIG" : "NORMAL");
        if (i == 0) sprintf(s, "DISPLAY  %s", g_present.fullscreen ? "FULL SCREEN" : "WINDOWED");
        if (i == 1) { present_client(&w, &h); sprintf(s, "RESOLUTION  %d X %d", w, h); *plain = g_present.fullscreen; }
        if (i == 2) sprintf(s, "WIDESCREEN  %s", k_shape[shape()].name);
        return 1; }
    case O_LANGUAGE:
        n = languages(l);
        if (i >= n) return 0;
        sprintf(s, l[i] == g_opt.language ? "- %s -" : "%s", k_tongue[l[i]]);
        return 1;
    case O_CONTROLS:
        if (i > 3) return 0;
        *plain = i == 1 || i == 2;
        if (i == 3) { sprintf(s, "TOUCH CONTROLS  %s", g_opt.touch ? "ON" : "OFF"); return 1; }
        strcpy(s, i == 0 ? g_opt.mouse ? "MOUSE  AOE STYLE" : "MOUSE  ORIGINAL 1997"
                : i == 1 ? g_opt.mouse ? "LEFT CLICK CHOOSES" : "LEFT CLICK CHOOSES AND GIVES ORDERS"
                         : g_opt.mouse ? "RIGHT CLICK GIVES ORDERS" : "RIGHT CLICK LETS GO");
        return 1;
    case O_DIFFICULTY: {
        static const char* const t[] = { "EVERYTHING COSTS HALF", "YOUR PEOPLE HAVE DOUBLE HEALTH", "THEY AGE HALF AS FAST", "AND SICKNESS HARMS THEM LESS" };
        if (i > (g_opt.easy ? 4 : 1)) return 0;
        *plain = i > 0;
        strcpy(s, i == 0 ? g_opt.easy ? "STORY  EASY" : "STORY  NORMAL" : g_opt.easy ? t[i - 1] : "THE GAME AS IT WAS MADE");
        return 1; }
    }
    return 0;
}
static int volume(int v, int way, int round) {
    v = way > 0 ? v / 10 * 10 + 10 : (v + 9) / 10 * 10 - 10;
    return v > 100 ? round ? 0 : 100 : v < 0 ? 0 : v;
}
/* round: a click, which has only one way to go and begins again at the end. */
void options_step(int page, int i, int way, int round) {
    int l[8];
    if (page == O_SOUND && i == 0) g_opt.music = volume(g_opt.music, way, round);
    else if (page == O_SOUND && i == 1) g_opt.sfx = volume(g_opt.sfx, way, round);
    else if (page == O_SOUND && i == 2) { g_opt.alarm ^= 1; if (g_opt.alarm) sound_alarm(); }      /* so it can be heard */
    else if (page == O_SCREEN && i == 0) InterlockedExchange(&g_screen, 1);
    else if (page == O_SCREEN && i == 1 && !g_present.fullscreen) size_step(way);
    else if (page == O_SCREEN && i == 2) g_opt.width = k_shape[(shape() + way + N(k_shape)) % N(k_shape)].width;
    else if (page == O_SCREEN && i == 3) g_opt.tiles = (g_opt.tiles + way + 3) % 3;
    else if (page == O_SCREEN && i == 4) g_opt.skip_intro = (g_opt.skip_intro + way + 3) % 3;
    else if (page == O_LANGUAGE && round && i < languages(l)) {
        g_opt.language = l[i];
        if (net_on) note("the language changes after this game");
    }
    else if (page == O_CONTROLS && i == 0) g_opt.mouse ^= 1;
    else if (page == O_CONTROLS && i == 3) g_opt.touch ^= 1;
    else if (page == O_DIFFICULTY && i == 0) {
        g_opt.easy ^= 1;
        if (net_on) note(net_on == NET_HOST ? "for the story's next mission" : "together, the host's choice counts");
    }
    else return;
    opt_keep();
}
