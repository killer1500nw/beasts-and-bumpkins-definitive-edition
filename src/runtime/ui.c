/*
 * Beasts & Bumpkins - keys and mouse buttons as games have them now.
 *
 * Shortcuts: F a wheat field, H a peasant hut, C a chicken, G the game's speed
 * (+ and - too), Home or V the own village,
 * the mouse's wheel or Page Up and Page Down how far out the map is seen from. And with the mouse the left button
 * chooses, or lets go on bare ground, and the right one gives the order whose
 * sign the pointer shows.
 */
#include "bb.h"
#include "net.h"
#include "recomp_funcs.h"
#include <string.h>

void bb_net_click(void);

/* ---- keys: seen where messages are, done at the main loop's next turn ---- */

enum { K_WHEAT, K_HUT, K_CHICKEN, K_SPEED, K_FASTER, K_SLOWER, K_HOME, K_OUT, K_IN };
static volatile LONG g_keys, g_wheel;

void ui_wheel(int delta) { if (wasd_ok()) InterlockedExchangeAdd(&g_wheel, delta); }

void ui_key(const MSG* m) {
    static const struct { uint8_t vk, what; } k[] = {
        { 'F', K_WHEAT }, { 'H', K_HUT }, { 'C', K_CHICKEN }, { 'G', K_SPEED }, { VK_HOME, K_HOME }, { 'V', K_HOME },
        { VK_ADD, K_FASTER }, { VK_OEM_PLUS, K_FASTER }, { VK_SUBTRACT, K_SLOWER }, { VK_OEM_MINUS, K_SLOWER },
        { VK_NEXT, K_OUT }, { VK_PRIOR, K_IN } };
    if (m->message != WM_KEYDOWN || m->lParam & (1 << 30) || !wasd_ok() || GetKeyState(VK_CONTROL) < 0) return;
    for (int i = 0; i < (int)(sizeof k / sizeof k[0]); i++) if (m->wParam == k[i].vk) InterlockedOr(&g_keys, 1 << k[i].what);
}

static void sound(uint32_t which) { uint32_t s = MEM32(which); guest(sub_00415860, 0, 1, &s); }
static void line(const char* s) {        /* in the middle of the screen, as the game's own */
    uint32_t a[2] = { 0x6033D8, 1 };
    strcpy((char*)PTR(0x6033D8), s);
    guest(sub_0041E310, 0x5ECF38, 2, a);
}
static void no(uint32_t text) { sound(0x4842E0); line(MEM32(text) ? (const char*)PTR(MEM32(text)) : ""); }

/* As a click on its tile in the build panel (sub_0041A7B0). */
static void place(uint8_t id, const char* missing) {
    uint32_t me = MEM32(0x4844A8);
    int n = me ? MEM8(me + 0x2BE) : 0, i = 0;
    while (i < n && MEM8(me + 0x27E + i) != id) i++;
    MEM8(0x5C5B64) = 0;
    if (i == n) { sound(0x4842E0); line(missing); return; }
    if ((int)MEM16(0x6638B8 + 914 * id) > (int)MEM32(me + 0x4A)) { no(0x603934); return; }
    if (MEM32(0x48474C) && MEM8(0x6638C5 + 914 * id) >= 2) { no(0x603930); return; }
    sound(0x4842D8);
    MEM8(0x554FA4) = 0;
    MEM8(0x5E4740) = 0;                   /* a spell being aimed */
    MEM8(0x5C5B64) = id;
}
static void speed(int way, int round) {
    char s[40];
    if (net_on == NET_JOIN) { sound(0x4842E0); line("Only the host can change the speed"); return; }
    speed_step(way, round);
    sprintf(s, "Game speed %d", g_opt.speed);
    line(s);
}
/* ---- the title's menu ----
 * The game's pages of up to 32 lines (0x5CA308: +6 which page, +0xA the line
 * chosen, +0x16 how many, from +0x11E 0x11C bytes each, the text at +4). Its first
 * page gets two lines more: one begins Quick Play, for one player and so not there
 * while playing together, and after Load game one leads to a page of ours. */
enum { MENU = 0x5CA308, LINE = 0x11C, TOGETHER = 0x40, QUICK = 1 };
static volatile LONG g_ask;               /* 1 host, 2 join, 3 leave: asked in the menu */
static void line_in(uint32_t menu, int i) {
    memmove(PTR(menu + 0x11E + LINE * (i + 1)), PTR(menu + 0x11E + LINE * i), (size_t)LINE * (MEM32(menu + 0x16) - i));
    MEM32(menu + 0x16)++;
}
static void line_text(uint32_t menu, int i, const char* s) { strcpy((char*)PTR(menu + 0x122 + LINE * i), s); }

static int g_quick;                       /* the line is there */
void bb_menu_page(void) {
    uint32_t menu = g_ecx;
    int page = (int)ARG(0);
    if (page == TOGETHER) ARG(0) = 1;                          /* lines like its own */
    sub_0041ED10();
    if (page == 1) {
        g_quick = !net_on;
        if (g_quick) { line_in(menu, QUICK); line_text(menu, QUICK, "QUICK PLAY"); }
        line_in(menu, 2 + g_quick); line_text(menu, 2 + g_quick, "MULTIPLAYER");
    } else if (page == TOGETHER) {
        int n = 0;
        MEM32(menu + 6) = TOGETHER;
        if (net_on) line_text(menu, n++, net_on == NET_HOST ? "STOP HOSTING" : "LEAVE THE GAME");
        else { line_text(menu, n++, "HOST A GAME"); line_text(menu, n++, "JOIN A GAME"); }
        line_text(menu, n++, "BACK");
        MEM32(menu + 0x16) = (uint32_t)n;
    }
}
void bb_menu_pick(void) {
    uint32_t menu = g_ecx, page = MEM32(menu + 6), i = MEM32(menu + 0xA), at = 2 + g_quick, go;
    if (page == 1 && g_quick && i == QUICK) { quick_start(); g_esp += 4; return; }
    if (page == 1 && i == 0) quick_forget();
    if (page == 1 && i > QUICK && i != at) MEM32(menu + 0xA) = i - g_quick - (i > at);
    if (page != TOGETHER && !(page == 1 && i == at)) { sub_0041F810(); return; }
    g_esp += 4;
    if (page == TOGETHER && i + 1 < MEM32(menu + 0x16)) { InterlockedExchange(&g_ask, net_on ? 3 : (LONG)i + 1); return; }
    go = page == 1 ? TOGETHER : 1;
    guest(sub_0041F7A0, menu, 1, &go);
}
/* Asked between two turns of the game, as the F10 menu's commands are. */
int ui_asked(void) { return (int)InterlockedExchange(&g_ask, 0); }
static void menu_tick(void) {
    static int was;
    if (net_on == was) return;
    was = net_on;
    uint32_t page = MEM32(MENU + 6);
    if (MEM32(G_MODE) == 1 && MEM32(MENU) && (page == TOGETHER || page == 1)) {
        uint32_t go = page == 1 || net_on == NET_HOST ? 1 : TOGETHER;            /* hosting: now the game to play */
        guest(sub_0041F7A0, MENU, 1, &go);
    }
}

void ui_tick(int x, int y) {
    menu_tick();
    quick_tick();
    LONG turn = g_wheel / WHEEL_DELTA;       /* a fine wheel sends less than a notch at a time */
    if (turn) InterlockedExchangeAdd(&g_wheel, -turn * WHEEL_DELTA);
    if (turn && dd_panel(x, y, turn < 0 ? 1 : -1)) turn = 0;
    if (g_keys & 1 << K_OUT) turn--;
    if (g_keys & 1 << K_IN) turn++;
    for (; turn; turn += turn < 0 ? 1 : -1) dd_zoom(turn < 0 ? 1 : -1, x, y);
    LONG k = InterlockedExchange(&g_keys, 0);
    if (!k || !wasd_ok()) return;
    int map = MEM32(0x48443C) == 0;
    if (k & 1 << K_WHEAT && map) place(0x4E, "Wheat can not be planted yet");
    if (k & 1 << K_HUT && map) place(0x71, "Peasant huts can not be built yet");
    if (k & 1 << K_CHICKEN && map) place(0x6F, "Chickens can not be bought yet");
    if (k & 1 << K_SPEED) speed(1, 1);
    if (k & 1 << K_FASTER) speed(1, 0);
    if (k & 1 << K_SLOWER) speed(-1, 0);
    if (k & 1 << K_HOME && map) { uint32_t a[2] = { 0x100, 10 }; guest(sub_00419D80, 0x5D19A0, 2, a); }     /* the bar's button */
}

/* ---- the mouse ---- */

#define KIND   0x5F746Cu                  /* the order whose sign the pointer shows */
#define UNDER  0x484488u                  /* what is under the pointer */
#define TARGET 0x48448Cu                  /* what a click is on */

static void let_go(void) { guest(sub_00427810, MEM32(0x4844A8), 0, NULL); }

void bb_left_up(void) {
    uint32_t o = MEM32(TARGET);
    if (!g_opt.mouse || MEM32(0x484738) || MEM8(0x4843E8)) { bb_net_click(); return; }      /* Ctrl: attack, destroy */
    uint8_t type = o ? MEM8(o + 0xD4) : 0, kind = MEM8(KIND);
    if (o && ((kind == 0x26 && type == 0xA9) || type == 0x46)) {     /* a gate opens, a sign turns */
        if (type == 0x46) MEM8(KIND) = 0x20;
        bb_net_click();
        return;
    }
    if (o && (MEM32(0x66359A + 914 * type) || kind == 0x20)) {
        MEM8(KIND) = 0x20;
        bb_net_click();
        return;
    }
    if (!MEM32(0x48473C) && kind) let_go();                          /* with Shift one more is chosen: no harm in a miss */
    RET(0, 0);
}

static int g_closed;                      /* this press shut a building's card */
void bb_right_down(void) { g_closed = MEM32(0x640CE8) != 0; sub_0041C490(); }

void bb_right_up(void) {                  /* let go again without having scrolled */
    uint32_t me = MEM32(0x4844A8);
    int x = (int)MEM32(0x4846B8), y = (int)MEM32(0x4846BC);
    if (!g_opt.mouse) { sub_00427810(); return; }
    RET(0, 0);
    if (MEM8(0x5C5B64) || MEM8(0x5E4740)) { MEM8(0x5E4740) = 0; return; }        /* not here after all */
    if (g_closed || !me || !MEM8(me + 0x451) || MEM32(0x48443C) || dd_over(x, y)) return;
    uint32_t o = MEM32(0x553F90) + 314 * MEM32(me + 0x452);
    if (MEM8(o + 0xF7) != MEM8(0x4843F0) || MEM32(0x663578 + 914 * MEM8(o + 0xD4))) return;      /* not ours, or a building */
    if (MEM8(KIND) == 0x20) MEM8(KIND) = 0x21;                       /* nothing to do with that: go there */
    if (MEM8(KIND) < 0x21) return;
    MEM32(TARGET) = MEM32(UNDER);
    guest(bb_net_click, 0, 0, NULL);
}
