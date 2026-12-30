/* ---- before a battle: one screen (part of ui.c) ----
 * Quick Play and playing together have a page of their own over the title's
 * menu: the villages at the left, the land to come under them, the options at
 * the right, each with a list that opens. The game's menu object stays behind
 * it with one empty line. Here is what is on the page and what a click does;
 * stone.h draws it. */
enum { C_START = 1, C_BACK, C_RESET, C_TAB, C_NEW = C_TAB + 2, C_NAME, C_WAY, C_WHO = 20, C_TEAM = 30, C_OPT = 40, C_ITEM = 80 };
static const uint8_t k_tabs[2][12] = { { WAY, 1, 3, 4, 13, 5, 14, 16, 15, 6, 7, NONE }, { LAND, 8, 9, 10, 11, 12, NONE } };
enum { WIDS = 96, LISTS = 5, SETUP_KEYS = 8 };
static Wid g_wid[WIDS];
static int g_wids, g_tab, g_focus = C_START, g_open, g_item, g_su_x, g_su_y;
static volatile LONG g_su_key[SETUP_KEYS], g_su_in, g_su_out, g_su_wheel;

int setup_on(void) { uint32_t p = MEM32(MENU + 6); return MEM32(G_MODE) == 1 && MEM32(MENU) && p >= TOGETHER && p <= QUICKS; }
static int setup_mine(void) { return net_on != NET_JOIN; }              /* the options are this player's to change */
static int setup_battle(void) { uint32_t p = MEM32(MENU + 6); return p == QUICKS || (p == LOBBY && net_lobby() == 1); }

static Wid* wid(int kind, int id, int x, int y, int w, int h, int on, const char* t) {
    static Wid none;
    if (g_wids == WIDS) return &none;
    Wid* q = &g_wid[g_wids++];
    memset(q, 0, sizeof *q);
    q->kind = (uint8_t)kind; q->id = (uint8_t)id; q->on = (uint8_t)on;
    q->x = (short)x; q->y = (short)y; q->w = (short)w; q->h = (short)h;
    snprintf(q->t, sizeof q->t, "%s", t);
    q->hot = id && on && (id == g_focus || (g_su_x >= x && g_su_x < x + w && g_su_y >= y && g_su_y < y + h));
    return q;
}
static const char* said(const char* s) {  /* "EACH ALONE" as "Each alone" */
    static char t[16][40];
    static int k;
    char* o = t[k = (k + 1) & 15];
    int i = 0;
    for (; s[i] && i < 39; i++) o[i] = (char)(i ? tolower((uint8_t)s[i]) : toupper((uint8_t)s[i]));
    o[i] = 0;
    return o;
}
static BattleSet setup_now(void) {        /* with the people who are there, and the teams that follow */
    BattleSet s = *the_set();
    if (net_on) for (int p = 0; p < 4; p++) if (*net_seat(p)) s.who[p] = B_PERSON;
    battle_teams(&s);
    return s;
}
/* What may be chosen at a control, and what is: how many, or 0. */
static int setup_list(int id, const char** t, int* now) {
    const BattleSet* b = the_set();
    if (id >= C_OPT && id < C_OPT + OPTS) {
        int i = id - C_OPT;
        for (int k = 0; k < k_option[i].n; k++) t[k] = said(k_option[i].is[k]);
        if (i == WAY && !net_on) t[B_TOGETHER] = "All against you";
        *now = *option(i);
        return k_option[i].n;
    }
    if (id > C_WHO && id < C_WHO + 4) {
        int w = b->who[id - C_WHO], n = 0;
        if (net_on) t[n++] = "Open to a friend";
        t[n++] = "Computer"; t[n++] = "Nobody";
        *now = (w == B_COMPUTER ? 0 : w == B_CLOSED ? 1 : -1) + (net_on != 0);
        if (*now < 0) *now = 0;
        return n;
    }
    if (id >= C_TEAM && id < C_TEAM + 4) { t[0] = "1"; t[1] = "2"; *now = b->team[id - C_TEAM] & 1; return 2; }
    return 0;
}
static void setup_set(int id, int k) {
    BattleSet* b = the_set();
    const char* t[LISTS];
    char key[8];
    int now, n = setup_list(id, t, &now);
    if (k < 0 || k >= n) return;
    if (id >= C_OPT) { option_set(id - C_OPT, k); return; }
    if (id >= C_TEAM) {
        b->team[id - C_TEAM] = (uint8_t)k;
        sprintf(key, "team%d", id - C_TEAM + 1);
        present_ini_set_int(section(), key, k);
    } else {
        int p = id - C_WHO;
        b->who[p] = (uint8_t)(net_on ? k == 0 ? B_OPEN : k == 1 ? B_COMPUTER : B_CLOSED : k ? B_CLOSED : B_COMPUTER);
        sprintf(key, "who%d", p + 1);
        present_ini_set_int(section(), key, b->who[p]);
    }
    net_set_changed();
}
static void field(int id, int x, int y, int w, int on, const char* t) { wid(W_FIELD, id, x, y, w, 20, on, t)->lit = id == g_open && id; }
static void setup_table(int y, int battle) {
    BattleSet s = setup_now();
    static const char* const nth[4] = { "1", "2", "3", "4" };
    wid(W_LEATHER, 0, 16, y, 344, 176, 1, "");
    wid(W_TEXT, 0, 62, y + 12, 0, 0, 1, "Village of");
    if (battle) wid(W_TEXT, 0, 266, y + 12, 0, 0, 1, "Team");
    for (int p = 0; p < 4; p++) {
        int at = y + 34 + p * 33, seat = net_on && *net_seat(p), out = s.who[p] == B_CLOSED;
        char name[40];
        wid(W_GEM, 0, 30, at + 1, 18, 18, !out, nth[p])->lit = (uint8_t)p;
        if (seat || !p) snprintf(name, sizeof name, p == (net_on ? net_my_seat() : 0) ? *net_seat(p) && net_on ? "%.23s (you)" : "You" : "%.23s", net_on ? net_seat(p) : "");
        else if (!battle) strcpy(name, "Open to a friend");
        else strcpy(name, s.who[p] == B_COMPUTER ? "Computer" : out ? "Nobody" : "Open to a friend");
        field(C_WHO + p, 58, at, 190, battle && p && !seat && setup_mine(), name);
        if (!battle) continue;
        field(C_TEAM + p, 262, at, 60, s.way == B_TEAMS && !out && setup_mine(), out ? "" : s.way == B_FREE ? "Alone" : s.team[p] ? "2" : "1");
    }
}
static void setup_build(void) {
    uint32_t page = MEM32(MENU + 6);
    int host = net_on == NET_HOST, mine = setup_mine();
    static uint32_t was;
    if (page != was) { was = page; g_focus = C_START; g_open = 0; }
    g_wids = 0;
    wid(W_PANEL, 0, 0, 0, 640, 480, 1, "");
    if (page == TOGETHER) {
        static const char* const what[3][3] = { { "Host a Battle", "Up to four villages against each other:", "friends, computers, or both." },
            { "Co-op Story", "Host the missions. Friends join with", "villages of their own on your side." }, { "Join a Game", "Type the address of the friend", "who is hosting." } };
        wid(W_TITLE, 0, 170, 12, 300, 32, 1, "Multiplayer");
        wid(W_LEATHER, 0, 60, 84, 520, 270, 1, "");
        for (int i = 0; i < 3; i++) {
            wid(W_BUTTON, C_WAY + i, 88, 116 + i * 78, 190, 40, 1, what[i][0]);
            wid(W_TEXT, 0, 300, 122 + i * 78, 0, 0, 1, what[i][1]); wid(W_TEXT, 0, 300, 138 + i * 78, 0, 0, 1, what[i][2]);
        }
        wid(W_BUTTON, C_BACK, 250, 420, 140, 32, 1, "Back");
        if (g_focus != C_BACK && (g_focus < C_WAY || g_focus > C_WAY + 2)) g_focus = C_WAY;
        return;
    }
    if (!setup_battle()) {                                    /* the story together, or not there yet */
        int there = net_lobby() == 2 || host;
        wid(W_TITLE, 0, 170, 12, 300, 32, 1, there ? "Co-op Story" : "Joining");
        if (there) setup_table(84, 0);
        else wid(W_LEATHER, 0, 16, 84, 344, 176, 1, "");
        wid(W_SUNK, 0, 372, 84, 252, 176, 1, "");
        static const char* const say[3][4] = { { "You are hosting. Now begin or load", "any mission. Whoever joins comes", "into it as it is.", "" }, { "You are in. The game begins", "when the host has chosen", "a mission.", "" }, { "Looking for the host...", "", "", "" } };
        for (int i = 0; i < 4; i++) wid(W_TEXT, 0, 384, 100 + 16 * i, 0, 0, 1, say[host ? 0 : there ? 1 : 2][i]);
        if (host) wid(W_BUTTON, C_START, 16, 432, 180, 32, 1, "Main Menu");
        wid(W_BUTTON, C_BACK, host ? 208 : 16, 432, 152, 32, 1, host ? "Stop Hosting" : "Leave");
        if (g_focus != C_BACK && (g_focus != C_START || !host)) g_focus = host ? C_START : C_BACK;
        return;
    }
    BattleSet s = setup_now();
    const char *no = battle_fault(&s), *list[LISTS];
    wid(W_TITLE, 0, 170, 12, 300, 32, 1, page == QUICKS ? "Quick Play" : "Battle");
    if (mine) wid(W_BUTTON, C_RESET, 512, 16, 112, 24, 1, "Reset");
    setup_table(56, 1);
    wid(W_SUNK, 0, 16, 242, 344, 176, 1, "");
    wid(W_PICTURE, 0, 26, 270, PICTURE_W, PICTURE_H, 1, "");
    wid(W_GOLD, 0, 26, 250, 0, 0, 1, said(s.map));
    for (int i = 0, n = (int)strlen(g_wid[g_wids - 1].t); i < n; i++) if (i && g_wid[g_wids - 1].t[i - 1] == ' ') g_wid[g_wids - 1].t[i] = (char)toupper((uint8_t)g_wid[g_wids - 1].t[i]);
    if (mine) { wid(W_BUTTON, C_NEW, 232, 290, 116, 26, 1, "New Land"); wid(W_BUTTON, C_NAME, 232, 324, 116, 26, 1, "Name It"); }
    wid(W_TEXT, 0, 26, 392, 0, 0, 1, "The same name makes the same land again.");
    wid(W_TAB, C_TAB, 372, 56, 124, 24, 1, "Settings")->lit = !g_tab;
    wid(W_TAB, C_TAB + 1, 500, 56, 124, 24, 1, "Land")->lit = g_tab == 1;
    wid(W_SUNK, 0, 372, 80, 252, 338, 1, "");
    int at = 92;
    for (const uint8_t* o = k_tabs[g_tab]; *o != NONE; o++, at += 29) {
        int now, n = setup_list(C_OPT + *o, list, &now);
        wid(W_RIGHT, 0, 462, at + 4, 0, 0, 1, said(k_option[*o].name));
        field(C_OPT + *o, 468, at, 148, mine, now < n ? list[now] : "");
    }
    if (mine) wid(W_BUTTON, C_START, 16, 432, 180, 32, !no, "Start Battle");
    wid(W_BUTTON, C_BACK, mine ? 208 : 16, 432, 152, 32, 1, page == QUICKS ? "Back" : host ? "Stop Hosting" : "Leave");
    wid(W_TEXT, 0, 380, 441, 0, 0, 1, no ? no : mine ? "" : "The host chooses and begins the battle.");
    if (!mine && g_focus != C_BACK) g_focus = C_BACK;
    if (!g_open) return;
    int now, n = setup_list(g_open, list, &now), k = -1;
    for (int i = 0; i < g_wids; i++) if (g_wid[i].id == g_open && g_wid[i].on) k = i;
    if (k < 0 || !n) { g_open = 0; return; }
    Wid f = g_wid[k];
    int y = f.y + f.h, h = n * 18 + 6;
    if (y + h > 474) y = f.y - h;
    wid(W_LIST, 0, f.x, y, f.w, h, 1, "");
    for (int i = 0; i < n; i++) { Wid* q = wid(W_ITEM, C_ITEM + i, f.x + 3, y + 3 + i * 18, f.w - 6, 18, 1, list[i]); if (q->hot) g_item = i; q->lit = i == now; q->hot = i == g_item; }
}
const Wid* setup_wids(int* n) { setup_build(); *n = g_wids; return g_wid; }

static void setup_do(int id) {
    uint32_t page = MEM32(MENU + 6);
    int now, on = 0;
    const char* t[LISTS];
    if (id >= C_ITEM) { int k = g_open; g_open = 0; setup_set(k, id - C_ITEM); return; }
    int was = g_open;
    g_open = 0;
    if (!id) return;
    for (int i = 0; i < g_wids; i++) on |= g_wid[i].id == id && g_wid[i].on;
    if (!on) return;
    g_focus = id;
    if (setup_list(id, t, &now)) { if (was != id) g_open = id, g_item = now; return; }
    if (page == TOGETHER && id >= C_WAY && id < C_WAY + 3) { InterlockedExchange(&g_ask, id == C_WAY ? 1 : id == C_WAY + 1 ? 4 : 2); return; }
    switch (id) {
    case C_TAB: case C_TAB + 1: g_tab = id - C_TAB; break;
    case C_NEW: new_land(); net_set_changed(); break;
    case C_NAME: InterlockedExchange(&g_ask, 5); break;
    case C_RESET: setup_first(); net_set_changed(); break;
    case C_BACK: g_focus = C_START; if (page == LOBBY) InterlockedExchange(&g_ask, 3); else page_go(1); break;
    case C_START:
        if (page == QUICKS) quick_start();
        else if (net_lobby() == 1) net_start();
        else page_go(1);
    }
}
static void setup_click(int x, int y) {
    int id = 0;
    g_su_x = x; g_su_y = y;
    setup_build();
    for (int i = 0; i < g_wids; i++) if (g_wid[i].id && g_wid[i].on && x >= g_wid[i].x && x < g_wid[i].x + g_wid[i].w && y >= g_wid[i].y && y < g_wid[i].y + g_wid[i].h) id = g_wid[i].id;      /* the last one is on top */
    setup_do(id);
}
static void setup_step(int id, int way) { const char* t[LISTS]; int now, n = setup_list(id, t, &now); if (n) setup_set(id, now + way); }
static void setup_key(int k) {
    setup_build();
    if (g_open) {
        const char* t[LISTS];
        int now, n = setup_list(g_open, t, &now);
        if (k == VK_UP || k == VK_DOWN) { g_su_x = g_su_y = -1; g_item = (g_item + (k == VK_UP ? n - 1 : 1)) % n; }
        else if (k == VK_RETURN || k == VK_SPACE) setup_do(C_ITEM + g_item);
        else g_open = 0;
        return;
    }
    if (k == VK_ESCAPE) setup_do(C_BACK);
    else if (k == VK_RETURN || k == VK_SPACE) setup_do(g_focus);
    else if (k == VK_LEFT || k == VK_RIGHT) setup_step(g_focus, k == VK_LEFT ? -1 : 1);
    else {
        int back = k == VK_UP, i, n = 0;
        for (i = 0; i < g_wids && (g_wid[i].id != g_focus); i++) {}
        do { i = (i + (back ? g_wids - 1 : 1)) % g_wids; } while (n++ < g_wids && !(g_wid[i].id && g_wid[i].on));
        if (g_wid[i].id) g_focus = g_wid[i].id;
        g_su_x = g_su_y = -1;
    }
}
/* A key, the wheel or the right button there: kept until the game's next turn. The left button comes as the menu's own click. */
static int setup_msg(const MSG* m) {
    static const uint8_t keys[] = { VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_TAB, VK_RETURN, VK_SPACE, VK_ESCAPE };
    if (!setup_on()) return 0;
    if (m->message == WM_MOUSEWHEEL) { InterlockedExchangeAdd(&g_su_wheel, GET_WHEEL_DELTA_WPARAM(m->wParam)); return 1; }
    if (m->message == WM_RBUTTONDOWN || m->message == WM_RBUTTONDBLCLK) { g_open = 0; return 1; }
    if (m->message == WM_RBUTTONUP) return 1;
    if ((m->message != WM_KEYDOWN && m->message != WM_KEYUP) || !memchr(keys, (int)(m->wParam & 255), sizeof keys)) return 0;
    if (m->message == WM_KEYDOWN && g_su_in - g_su_out < SETUP_KEYS) { g_su_key[g_su_in % SETUP_KEYS] = (LONG)m->wParam; InterlockedIncrement(&g_su_in); }
    return 1;
}
static void setup_tick(int x, int y) {
    static int was_x, was_y;
    if (!setup_on()) { g_open = 0; g_su_out = g_su_in; InterlockedExchange(&g_su_wheel, 0); return; }
    if (x != was_x || y != was_y) was_x = g_su_x = x, was_y = g_su_y = y;
    while (g_su_out != g_su_in && setup_on()) { int k = (int)g_su_key[g_su_out % SETUP_KEYS]; InterlockedIncrement(&g_su_out); setup_key(k); }
    LONG turn = g_su_wheel / WHEEL_DELTA;
    if (!turn) return;
    InterlockedExchangeAdd(&g_su_wheel, -turn * WHEEL_DELTA);
    if (g_open) return;
    setup_build();
    for (int i = 0; i < g_wids; i++) if (g_wid[i].kind == W_FIELD && g_wid[i].on && x >= g_wid[i].x && x < g_wid[i].x + g_wid[i].w && y >= g_wid[i].y && y < g_wid[i].y + g_wid[i].h) { setup_step(g_wid[i].id, turn < 0 ? 1 : -1); break; }
}
