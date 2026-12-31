/*
 * Beasts & Bumpkins - keys and mouse buttons as games have them now.
 *
 * Shortcuts: F a wheat field, H a peasant hut, C a chicken, G the game's speed
 * (+ and - too), Home or V the own village,
 * M a village man to be trained, again the next one, E a priest likewise,
 * 1 to 9 and 0 a group of villagers (see there),
 * Delete removes what is chosen (build.c),
 * the mouse's wheel or Page Up and Page Down how far out the map is seen from. And with the mouse the left button
 * chooses, or lets go on bare ground, and the right one gives the order whose
 * sign the pointer shows.
 */
#include "bb.h"
#include "net.h"
#include "battle.h"
#include "walk.h"
#include "recomp_funcs.h"
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include <ctype.h>
#include <stdlib.h>
#include "present/present.h"

void bb_net_click(void);

/* ---- keys: seen where messages are, done at the main loop's next turn ---- */

enum { K_WHEAT, K_HUT, K_CHICKEN, K_SPEED, K_FASTER, K_SLOWER, K_HOME, K_OUT, K_IN, K_DELETE, K_PAGE, K_MAN, K_GUARD, K_ARMY, K_TIPS, K_PRIEST, K_WIZARD, K_FREE };
static volatile LONG g_keys, g_wheel;

/* The touch controls' own (touch.c). */
static void let_go(void);
static struct { int way, x, y; } g_pinch;
void ui_pinch(int way, int x, int y) { g_pinch.way += way; g_pinch.x = x; g_pinch.y = y; }
void ui_free(void) { InterlockedOr(&g_keys, 1 << K_FREE); }
void ui_wheel(int delta) { if (wasd_ok()) InterlockedExchangeAdd(&g_wheel, delta); }

void ui_key(const MSG* m) {
    static const struct { uint8_t vk, what; } k[] = {
        { 'F', K_WHEAT }, { 'H', K_HUT }, { 'C', K_CHICKEN }, { 'G', K_SPEED }, { VK_HOME, K_HOME }, { 'V', K_HOME },
        { VK_ADD, K_FASTER }, { VK_OEM_PLUS, K_FASTER }, { VK_SUBTRACT, K_SLOWER }, { VK_OEM_MINUS, K_SLOWER },
        { VK_NEXT, K_OUT }, { VK_PRIOR, K_IN }, { VK_DELETE, K_DELETE }, { 'I', K_PAGE }, { 'M', K_MAN }, { 'T', K_GUARD }, { VK_F1, K_TIPS }, { 'E', K_PRIEST }, { 'R', K_WIZARD } };
    if (m->message == WM_KEYDOWN && m->wParam == 'A' && !(m->lParam & (1 << 30)) && wasd_ok() && (GetKeyState(VK_CONTROL) < 0 || MEM32(0x484738))) { InterlockedOr(&g_keys, 1 << K_ARMY); return; }
    if (m->message != WM_KEYDOWN || m->lParam & (1 << 30) || !wasd_ok() || GetKeyState(VK_CONTROL) < 0) return;
    for (int i = 0; i < (int)(sizeof k / sizeof k[0]); i++) if (m->wParam == k[i].vk) InterlockedOr(&g_keys, 1 << k[i].what);
}

static void sound(uint32_t which) { uint32_t s = MEM32(which); guest(sub_00415860, 0, 1, &s); }
static void line(const char* s) {        /* in the middle of the screen, as the game's own */
    uint32_t a[2] = { 0x6033D8, 1 };
    strcpy((char*)PTR(0x6033D8), s);
    guest(sub_0041E310, 0x5ECF38, 2, a);
}
void ui_say(const char* s) { line(s); }
static void no(uint32_t text) { sound(0x4842E0); line(MEM32(text) ? (const char*)PTR(MEM32(text)) : ""); }
/* ---- the royal advisor's own warnings, about the player's village ----
 * Wheat planted in spring is ripe in autumn, and a bakery makes bread of it: the
 * farm is for milk. Only what changes is news, so a game that is loaded or begun
 * says nothing about how it already is; but for full bakeries and farms, and those who
 * are dying of thirst or hunger, who are told of then too: once, until nobody is and
 * half a season is over. */
int g_test_plague;                       /* --plague N: every N steps a woman is gone, and halfway somebody falls ill, to test */
int ui_builds(int id) {                  /* the list has the sites: what stands there in the end counts too */
    uint32_t me = MEM32(0x4844A8);
    for (int i = 0; me && i < MEM8(me + 0x2BE); i++) { int t = MEM8(me + 0x27E + i); if (t == id || MEM8(0x6635BC + 914 * t) == id) return 1; }
    return 0;
}
static uint32_t g_warned;                /* the step of the last one: a second at once would push it away */
static void warn(const char* s) {
    g_warned = MEM32(0x4842C4);
    if (g_test_plague) fprintf(stderr, "[advice] step %u: %s\n", MEM32(0x4842C4), s);
    line(s);
}
/* Whoever goes into the guild of his own trade comes out as a village man again, for
 * nothing (0x454FC0). Builders and tax men are not here: they can be fathers as they are. Of those the village has, with such a guild: the first of these. */
static const struct { uint8_t kind, house; const char *who, *where; } k_trade[] = {
    { 7, 207, "a footman", "a footmans guild" }, { 19, 145, "an archer", "an archers guild" }, { 8, 152, "a knight", "a knights guild" }, { 6, 154, "a pikeman", "a prison" },
    { 9, 86, "a wizard", "a wizards guild" }, { 20, 150, "a minstrel", "a minstrels guild" }, { 3, 1, "a priest", "a church" } };
enum { TRADES = sizeof k_trade / sizeof k_trade[0] };
static int trade_back(uint8_t me) {
    int has[TRADES] = { 0 };
    for (uint32_t o = MEM32(0x554F98), i = 0; o && i < 5000; o = MEM32(o + 4), i++) {
        uint8_t t = MEM8(o + 0xD4), k = MEM8(o + 0xF4);
        if (MEM8(o + 0xF7) != me || (int16_t)MEM16(o + 0xA0) <= 0) continue;
        for (int j = 0; j < TRADES; j++) has[j] |= t == 0x67 ? k == k_trade[j].kind : t == k_trade[j].house ? 2 : 0;
    }
    for (int j = 0; j < TRADES; j++) if (has[j] == 3) return j;
    return -1;
}
void ui_advise(void) {
    enum { SEASON = 2880 };              /* steps */
    static uint32_t step, well; static uint8_t whose; static int season, women, sick, begun;
    uint32_t now = MEM32(0x4842C4), s = MEM32(0x484768);
    uint8_t me = MEM8(0x4843F0);
    static uint32_t calm[2], manned; static int told[2], alone;      /* hunger, thirst; no village man is left, and that was said */
    static uint32_t filled[2]; static int full[2];                   /* bakeries, farms: when that was said, and that it was */
    enum { READ = 200 };
    int f = 0, men = 0, boys = 0, ill = 0, bakery = 0, all = 0, dying[2] = { 0 }, stores[2] = { 0 }, goods[2] = { 0 };
    if (begun && now == step) return;
    if (begun && g_test_plague > 1 && (now + (uint32_t)g_test_plague / 2) / (uint32_t)g_test_plague != (step + (uint32_t)g_test_plague / 2) / (uint32_t)g_test_plague)
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xF7) == me && MEM8(o + 0xD4) == 0x67 && (int16_t)MEM16(o + 0xA0) > 0 && !MEM8(o + 0x11E)) { MEM8(o + 0x11E) = 1; break; }
    if (begun && g_test_plague > 1 && now / (uint32_t)g_test_plague != step / (uint32_t)g_test_plague)
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xF7) == me && MEM8(o + 0xD4) == 0x67 && MEM8(o + 0xF4) == 2) { MEM8(o + 0xF4) = 3; break; }
    for (uint32_t o = MEM32(0x554F98), i = 0; o && i < 5000; o = MEM32(o + 4), i++) {
        uint8_t t = MEM8(o + 0xD4);
        if (MEM8(o + 0xF7) != me) continue;
        if (t == 0x67 && !(MEM32(o + 0x9C) & 0x200000) && (int16_t)MEM16(o + 0xA0) > 0) for (int k = 0; k < 2; k++) dying[k] += MEM8(o + 0x100 + k) < 0x10;      /* as in the bar */
        if (t == 0x67) all++, f += MEM8(o + 0xF4) == 2 || MEM8(o + 0xF4) == 33, men += build_man(o), boys += MEM8(o + 0xF4) == 13, ill += MEM8(o + 0x11E) && (int16_t)MEM16(o + 0xA0) > 0;
        else if (MEM8(0x6638C7 + 914 * t) == 7) bakery = 1;
        if ((t == STORE_BAKERY || t == STORE_FARM) && MEM32(o + 0x38)) stores[t == STORE_FARM]++, goods[t == STORE_FARM] += MEM16(MEM32(o + 0x38));
    }
    int same = begun && whose == me && now > step && now - step < SEASON && all;
    if (same) {
        if (season == 3 && s == 0 && bakery && ui_builds(0x4E))
            warn("You may want to consider planting some wheat now, so it can be harvested by autumn to build up supplies of bread.");
        if (f < women && f == 2) warn("Only two women who can have children are left in the village! Protect all females at all costs!");
        if (f < women && f == 1) warn("Only one woman who can have children is left in the village! Protect all females at all costs!");
        if (ill && !sick && now - well > SEASON / 2) warn("Sickness has broken out in the village, and villagers are falling ill! A priest can heal them.");
        for (int k = 1; k >= 0; k--) {
            if (!dying[k]) { if (told[k]) told[k] = 0, calm[k] = now; continue; }
            if (told[k] || now - calm[k] <= SEASON / 2 || now - g_warned < READ) continue;
            char say[128];
            sprintf(say, "%s %s! Click the red number beside %s to find them.", dying[k] == 1 ? "One of our villagers is" : "Some of our villagers are",
                k ? "dying of thirst" : "starving", k ? "THIRST" : "HUNGER");
            warn(say);
            told[k] = 1;
        }
        if (men) { if (alone) alone = 0, manned = now; }
        else if (!alone && f && now - manned > SEASON / 2 && now - g_warned >= READ) {
            int j = trade_back(me);
            char say[128];
            if (j >= 0) sprintf(say, "No men are left for the women! Send %s back into %s, and he becomes a villager again.", k_trade[j].who, k_trade[j].where);
            else strcpy(say, boys ? "No men are left for the women! We must wait for our boys to grow up. Keep them safe!" : "No men are left for the women, and no boys to become men!");
            warn(say);
            alone = 1;
        }
        for (int k = 0; k < 2; k++) {       /* once, until a quarter of it is eaten or another one stands */
            int hold = STORE_HOLDS * stores[k];
            if (goods[k] <= hold * 3 / 4) full[k] = 0;
            if (full[k] || !hold || goods[k] < hold || now - filled[k] <= SEASON || now - g_warned < READ || !ui_builds(k ? STORE_FARM : STORE_BAKERY)) continue;
            char say[160];
            const char* what = k ? stores[k] > 1 ? "farms are" : "farm is" : stores[k] > 1 ? "bakeries are" : "bakery is";
            sprintf(say, "Our %s full, and any more %s will be lost! Consider building another %s.", what, k ? "milk" : "bread", k ? "farm" : "bakery");
            warn(say);
            full[k] = 1; filled[k] = now;
        }
    } else {
        well = calm[0] = calm[1] = now - SEASON; g_warned = now - SEASON;
        told[0] = told[1] = alone = 0; manned = now - SEASON;
        full[0] = full[1] = 0; filled[0] = filled[1] = now - 2 * SEASON;
    }
    if (same && sick && !ill) well = now;      /* over: one who falls ill again at once is no news */
    begun = 1; whose = me; step = now; season = (int)s; women = f; sick = ill;
}

/* ---- the alarm ----
 * A bell when somebody or something of the player's is struck by a beast or another
 * village: once, when it begins. It rings again only after a while without a blow, or
 * when it is another place that is attacked. The blows fall in the step of the world,
 * whoever is looked at then; what is kept of them is not the world's. */
static struct { uint32_t step, n; uint8_t x, y, by, kind; } g_struck[4];
void ui_struck(uint32_t victim, uint32_t from) {
    uint8_t p = MEM8(victim + 0xF7), q = MEM8(from + 0xF7);
    if (p > 3 || q == p || battle_team(p) == battle_team(q)) return;
    g_struck[p].step = MEM32(0x4842C4); g_struck[p].n++;
    g_struck[p].x = MEM8(victim + 0xD8); g_struck[p].y = MEM8(victim + 0xD9);
    g_struck[p].by = q; g_struck[p].kind = MEM8(from + 0xF4);
}
void ui_alarm(void) {
    enum { PEACE = 1000, SECONDS = 20, ELSEWHERE = 25 };       /* steps, some 30 seconds; and at any speed so many seconds; squares */
    static uint32_t seen, last, rang; static uint8_t whose, x, y; static DWORD when; static int begun;
    uint8_t me = MEM8(0x4843F0);
    uint32_t now = MEM32(0x4842C4);
    if (me > 3) return;
    if (!begun || whose != me || now < last || now < rang) { begun = 1; whose = me; seen = g_struck[me].n; last = rang = 0; when = GetTickCount() - 1000 * SECONDS; }      /* another game */
    if (g_struck[me].n == seen) return;
    seen = g_struck[me].n;
    int far_off = abs(g_struck[me].x - x) > ELSEWHERE || abs(g_struck[me].y - y) > ELSEWHERE;
    int ring = !last || now - last > PEACE || (far_off && now - rang > PEACE);
    last = now;
    if (!ring || GetTickCount() - when < 1000 * SECONDS) return;
    rang = now; when = GetTickCount(); x = g_struck[me].x; y = g_struck[me].y;
    fprintf(stderr, "[alarm] step %u: village %u struck at %u,%u by %u, kind %u%s\n", now, me, x, y, g_struck[me].by, g_struck[me].kind, g_opt.alarm ? "" : " (off)");
    if (g_opt.alarm) sound_alarm();
}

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
/* ---- groups ----
 * The game's own, ten of up to 32 kept in the village's block: +0x4D2 how many,
 * +0x4DC who. With Ctrl a number makes one of whoever is chosen, alone it chooses
 * it. What is new: twice shows where they are, with Shift the chosen join it, an
 * empty one leaves the choice alone, and there are tabs to click (ddraw.c). */
#define ME       MEM32(0x4844A8)
#define CHOSEN   MEM8(ME + 0x451)
#define SIZE(g)  MEM8(ME + 0x4D2 + (g))
#define MEMBER(g, i) MEM32(ME + 0x4DC + 0x80 * (g) + 4 * (i))
static uint32_t object(uint32_t id) { return MEM32(0x553F90) + 314 * id; }
static int ours(void) {                   /* the chosen are our villagers or beasts, not a building */
    if (!ME || !CHOSEN) return 0;
    uint32_t o = object(MEM32(ME + 0x452));
    return MEM32(o) && MEM8(o + 0xF7) == MEM8(0x4843F0) && !MEM32(0x663578 + 914 * MEM8(o + 0xD4));
}
int ui_group_size(int g) { return ME ? SIZE(g) : 0; }
static int in_group(int g, uint32_t id) { for (int i = 0; i < SIZE(g); i++) if (MEMBER(g, i) == id) return 1; return 0; }
int ui_group_chosen(int g) {
    if (!ME || !SIZE(g) || SIZE(g) != CHOSEN) return 0;
    for (int i = 0; i < CHOSEN; i++) if (!in_group(g, MEM32(ME + 0x452 + 4 * i))) return 0;
    return 1;
}
int ui_group_new(void) {
    if (!ours() || CHOSEN < 2) return -1;
    for (int g = 0; g < GROUPS; g++) if (ui_group_chosen(g)) return -1;
    for (int g = 1; g <= GROUPS; g++) if (!SIZE(g % GROUPS)) return g % GROUPS;
    return -1;
}
void ui_group(int g, int what) {
    static int last = -1;
    static DWORD when;
    char s[48];
    uint32_t a = (uint32_t)g;
    if (!ME || g < 0 || g >= GROUPS) return;
    if (what == GROUP_PICK) {
        if (!SIZE(g)) { last = -1; sprintf(s, "Group %d is empty", g); line(s); return; }
        guest(sub_00427930, ME, 1, &a);
        if (last == g && GetTickCount() - when < 500 && CHOSEN) { uint32_t o = object(MEM32(ME + 0x452)); guest(sub_0041AD70, 0, 1, &o); }
        last = g; when = GetTickCount();
        return;
    }
    last = -1;
    if (!ours()) { sound(0x4842E0); line("Choose some villagers first"); return; }
    if (what != GROUP_ADD) guest(sub_00427880, ME, 1, &a);
    else for (int i = 0; i < CHOSEN; i++) {
        uint32_t id = MEM32(ME + 0x452 + 4 * i), o = object(id);
        if (in_group(g, id)) continue;
        if (SIZE(g) >= 32) { sound(0x4842E0); break; }
        guest(sub_004279C0, ME, 1, &o);                       /* out of the one it was in */
        MEMBER(g, SIZE(g)) = id;
        SIZE(g)++;
    }
    sprintf(s, "Group %d: %d", g, SIZE(g));
    line(s);
}
/* A village man, chosen to be sent somewhere, to a guild above all: those with
 * nothing to do first, then those at work, and not who is on his way into a
 * building already. Again: the next one. The view stays, for the click that follows. */
static void a_man(void) {
    uint32_t best = 0, first = 0, bk = ~0u, fk = ~0u, was = 0;
    char s[48];
    int n = 0, at = 1;
    if (!ME) return;
    if (CHOSEN == 1 && MEM32(ME + 0x452) < 5000) was = object(MEM32(ME + 0x452));
#define MAN_KEY(o) ((MEM8((o) + 0xF6) ? 2u : MEM8((o) + 0xFC) ? 1u : 0u) << 16 | (((o) - MEM32(0x553F90)) / 314 + 1))
#define MAN(o) (MEM32(o) && !(MEM8((o) + 0x9D) & 0x10) && MEM8((o) + 0xD4) == 103 && MEM8((o) + 0xF4) == 1 && MEM8((o) + 0xF7) == MEM8(0x4843F0) \
                && (int16_t)MEM16((o) + 0xA0) > 0 && MEM8((o) + 0xF2) != 0x73 && MEM8((o) + 0xF6) != 2)
    uint32_t wk = was && MAN(was) ? MAN_KEY(was) : 0;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MAN(o)) {
        uint32_t k = MAN_KEY(o);
        n++;
        if (k < fk) fk = k, first = o;
        if (k > wk && k < bk) bk = k, best = o;
    }
    if (!n) { sound(0x4842E0); line("No village man is free"); return; }
    if (!best) best = first, bk = fk;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MAN(o) && MAN_KEY(o) < bk) at++;
    MEM8(0x5C5B64) = 0; MEM8(0x5E4740) = 0;                   /* nothing to be built, no spell */
    guest(sub_00427810, ME, 0, NULL);
    uint32_t a[2] = { best, 1 };
    guest(sub_00427560, ME, 2, a);
    sprintf(s, "Village man %d of %d", at, n);
    line(s);
}
/* A priest, who alone heals, cures and puts out fires, or a wizard. Again: the next one; twice
 * quickly goes to him, as with a group. Else the view stays: it is on who needs him. */
enum { PRIEST = 3, WIZARD = 9 };
static void a_holy(int job) {
    static DWORD when;
    uint32_t best = 0, first = 0, was = 0;
    char s[48];
    int n = 0, at = 0;
    if (!ME) return;
#define HOLY(o) (MEM32(o) && !(MEM8((o) + 0x9D) & 0x10) && MEM8((o) + 0xD4) == 103 && MEM8((o) + 0xF4) == job && MEM8((o) + 0xF7) == MEM8(0x4843F0) \
                 && (int16_t)MEM16((o) + 0xA0) > 0 && MEM8((o) + 0xF2) != 0x73 && !MEM32((o) + 0x28))
    if (CHOSEN == 1 && MEM32(ME + 0x452) < 5000) was = object(MEM32(ME + 0x452));
    if (was && !HOLY(was)) was = 0;
    if (was && GetTickCount() - when < 500) { guest(sub_0041AD70, 0, 1, &was); when = 0; return; }
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (HOLY(o)) {
        n++;
        if (!first || o < first) first = o;
        if (was && o > was && (!best || o < best)) best = o;
    }
    if (!n) { sound(0x4842E0); line(job == PRIEST ? "You have no priest. A church trains them" : "You have no wizard. A wizards guild trains them"); return; }
    if (!best) best = first;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (HOLY(o) && o <= best) at++;
    MEM8(0x5C5B64) = 0; MEM8(0x5E4740) = 0;                   /* nothing to be built, no spell */
    guest(sub_00427810, ME, 0, NULL);
    uint32_t a[2] = { best, 1 };
    guest(sub_00427560, ME, 2, a);
    when = GetTickCount();
    sprintf(s, "%s %d of %d", job == PRIEST ? "Priest" : "Wizard", at, n);
    line(s);
}
/* A click on the bar's red number: all who go without food, or drink, are chosen, and
 * the map shows the worst off. Again: the next one, who comes first in the choice, so
 * that the face is theirs. The same people as the number counts (ddraw.c). */
void ui_needy(int drink) {
    enum { MOST = 32, LOW = 0x20, DYING = 0x10 };
    static uint32_t seen[MOST]; static int n_seen, was; static DWORD when;
    uint32_t who[MOST], best = 0;
    uint8_t me = MEM8(0x4843F0);
    int n = 0, all = 0, low = 256;
    char s[48];
    if (!ME) return;
    if (was != drink || GetTickCount() - when > 15000) n_seen = 0;
    was = drink; when = GetTickCount();
    for (int turn = 0; turn < 2 && !best; turn++) {
        if (turn) n_seen = 0;                                 /* all have been shown: from the start */
        n = all = 0;
        for (uint32_t o = MEM32(0x554F98), i = 0; o && i < 5000; o = MEM32(o + 4), i++) {
            uint32_t id = (o - MEM32(0x553F90)) / 314;
            int v = MEM8(o + (drink ? 0x101 : 0x100)), k = 0;
            if (MEM8(o + 0xF7) != me || MEM8(o + 0xD4) != 103 || MEM32(o + 0x9C) & 0x200000 || (int16_t)MEM16(o + 0xA0) <= 0 || v >= LOW) continue;
            all++;
            if (n < MOST) who[n++] = o;
            while (k < n_seen && seen[k] != id) k++;
            if (k == n_seen && v < low) low = v, best = o;
        }
    }
    if (!best) return;
    if (n_seen == MOST) n_seen = 0;
    seen[n_seen++] = (best - MEM32(0x553F90)) / 314;
    MEM8(0x5C5B64) = 0; MEM8(0x5E4740) = 0;                   /* nothing to be built, no spell */
    guest(sub_00427810, ME, 0, NULL);
    guest(sub_00427560, ME, 2, (uint32_t[]){ best, 1 });
    for (int i = 0; i < n; i++) if (who[i] != best && !(MEM8(who[i] + 0x9D) & 0x10) && CHOSEN < MOST) guest(sub_00427560, ME, 2, (uint32_t[]){ who[i], 0 });    /* one of them answers */
    guest(sub_0041AD70, 0, 1, &best);
    sprintf(s, "%s: %d of %d", drink ? low < DYING ? "Dying of thirst" : "Thirsty" : low < DYING ? "Starving" : "Hungry", n_seen, all);
    line(s);
}
/* Ctrl and A: the soldiers on the screen are chosen, and nobody who works, prays or
 * casts spells. The screen is the map's, larger when it is seen from further away. */
static void army(void) {
    enum { MOST = 32 };
    int all = 0, n = 0;
    char s[48];
    if (!ME) return;
    for (int pass = 0; pass < 2; pass++) {
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
            uint8_t k = MEM8(o + 0xF4);
            if (MEM8(o + 0xD4) != 103 || MEM8(o + 0xF7) != MEM8(0x4843F0) || !(k == 6 || k == 7 || k == 8 || k == 16 || k == 19)) continue;
            if (!(MEM32(o + 0x9C) & 0x200000) || MEM8(o + 0x9D) & 0x10 || (int16_t)MEM16(o + 0xA0) <= 0 || MEM32(o + 0x28) || MEM8(o + 0xF2) == 0x73) continue;
            int x = ((int16_t)MEM16(o + 0xBE) + (int16_t)MEM16(o + 0xC2)) / 2, y = ((int16_t)MEM16(o + 0xC0) + (int16_t)MEM16(o + 0xC4)) / 2;
            if (x < 0 || y < (int)bb_map_top || x >= (int)bb_map_w || y >= (int)bb_map_h) continue;
            if (!pass) { all++; continue; }
            if (n >= MOST) break;
            uint32_t a[2] = { o, !n };                         /* one of them answers */
            guest(sub_00427560, ME, 2, a);
            n++;
        }
        if (!all) { sound(0x4842E0); line("No soldiers on the screen"); return; }
        if (!pass) { MEM8(0x5C5B64) = 0; MEM8(0x5E4740) = 0; guest(sub_00427810, ME, 0, NULL); }
    }
    if (all > n) sprintf(s, "%d of %d soldiers", n, all);
    else sprintf(s, n == 1 ? "%d soldier" : "%d soldiers", n);
    line(s);
}
/* The hand button's order, to all who are chosen (its kind 19: how they behave). */
static void guard(void) {
    enum { STAND = 22 };
    if (!ours()) { sound(0x4842E0); line("Choose some soldiers first"); return; }
    uint8_t m[16] = { 19, 0, 16, 0, MEM8(0x4843F0), 0, 0, 0, 0, 0, 2, 0, dd_told(STAND) ? 0 : STAND };
    int on = squad_hand();
    net_post(m);
    if (on >= 0) line(on ? "On guard" : "Off guard");
}
/* Mission 24 was saved in 1997 with some fifty villagers chosen: the list has
 * room for 32, and the others lie where the groups are, as groups of 43 and 44
 * that nobody made. A number chose them, at addresses there are not, and the game
 * was gone. So at a mission's beginning only who there is stays in a group. */
void ui_groups_clean(void) {
    for (uint32_t p = 0; p < 5; p++) {
        uint32_t b = 0x554FBC + 0xD00 * p;
        for (uint32_t g = 0; g < GROUPS; g++) {
            int n = 0, of = MEM8(b + 0x4D2 + g);
            for (int i = 0; i < of && i < 32; i++) {
                uint32_t id = MEM32(b + 0x4DC + 0x80 * g + 4 * i);
                if (id < 5000 && MEM32(object(id)) && MEM8(object(id) + 0xF7) == p) MEM32(b + 0x4DC + 0x80 * g + 4 * n++) = id;
            }
            if (n != of) fprintf(stderr, "[groups] village %u: group %u had %d, %d are real\n", p, g, of, n);
            MEM8(b + 0x4D2 + g) = (uint8_t)n;
        }
    }
}
/* One more is chosen. The game never looked whether there is room. */
void bb_choose(void) {
    if (MEM8(g_ecx + 0x451) >= 32 && !(MEM8(ARG(0) + 0x12D) >> MEM8(g_ecx + 0x48) & 1)) { RET(0, 2); return; }
    sub_00427560();
}
void bb_group_set(void) { ui_group((int)ARG(0), GROUP_SET); RET(0, 1); }
void bb_group_add(void) { ui_group((int)ARG(0), GROUP_ADD); RET(0, 1); }
void bb_group_pick(void) { ui_group((int)ARG(0), GROUP_PICK); RET(0, 1); }
void bb_group_stay(void) { RET(0, 0); }   /* the 1997 game went there with Shift */

/* ---- the title's menu ----
 * The game's pages of up to 32 lines (0x5CA308: +6 which page, +0xA the line
 * chosen, +0x16 how many, from +0x11E 0x11C bytes each, the text at +4). Its first
 * page gets two lines more: one begins Quick Play, for one player and so not there
 * while playing together, and after Load game one leads to pages of ours:
 * the ways to play together, who is there before a battle, and its options. */
enum { MENU = 0x5CA308, LINE = 0x11C, TOGETHER = 0x40, LOBBY, QUICKS, SETTINGS, SETTINGS_END = SETTINGS + O_PAGES, INGAME = 5, SAVE_GAME = 2, QUICK = 1 };
static volatile LONG g_ask;               /* 1 host a battle, 2 join, 3 leave, 4 host the story, 5 name the land: asked in the menu */
static void line_in(uint32_t menu, int i) {
    memmove(PTR(menu + 0x11E + LINE * (i + 1)), PTR(menu + 0x11E + LINE * i), (size_t)LINE * (MEM32(menu + 0x16) - i));
    MEM32(menu + 0x16)++;
}
static void line_out(uint32_t menu, int i) {
    MEM32(menu + 0x16)--;
    memmove(PTR(menu + 0x11E + LINE * i), PTR(menu + 0x11E + LINE * (i + 1)), (size_t)LINE * (MEM32(menu + 0x16) - i));
}
static void line_text(uint32_t menu, int i, const char* s) { strcpy((char*)PTR(menu + 0x122 + LINE * i), s); }

static int g_quick;                       /* the line is there */
/* The menu's letters are A to Z only: no numbers, no signs. */
static const struct { const char* ini; const char* name; int at, n, first; const char* is[5]; } k_option[] = {
    { "way", "FIGHT", offsetof(BattleSet, way), B_WAYS, B_FREE, { "EACH ALONE", "TWO TEAMS", "ALL AGAINST COMPUTERS" } },
    { "goal", "TO WIN", offsetof(BattleSet, goal), B_GOALS, B_LAST, { "LAST VILLAGE STANDING", "BEST IN HALF AN HOUR", "SIXTY PEOPLE FIRST", "TEN THOUSAND GOLD" } },
    { "land", "LAND", offsetof(BattleSet, land), B_LANDS, B_WOODS, { "OPEN PLAIN", "WOODS", "RIVERS", "ROCKS", "LAKES" } },
    { "level", "COMPUTERS", offsetof(BattleSet, level), B_LEVELS, B_NORMAL, { "EASY", "NORMAL", "HARD" } },
    { "gold", "GOLD", offsetof(BattleSet, gold), 4, 1, { "A LITTLE", "ENOUGH", "PLENTY", "RICHES" } },
    { "build", "BUILDINGS", offsetof(BattleSet, build), B_BUILDS, B_ALL, { "ALL AT ONCE", "STEP BY STEP", "SIMPLE ONLY" } },
    { "sick", "ILLNESS", offsetof(BattleSet, sick), 3, 0, { "NONE", "A LITTLE", "A LOT" } },
    { "fog", "UNSEEN LAND", offsetof(BattleSet, fog), 2, 1, { "SHOWN", "DARK" } },
    { "wood", "WOODS", offsetof(BattleSet, wood), 4, 3, { "NONE", "FEW", "SOME", "MANY" } },
    { "water", "WATER", offsetof(BattleSet, water), 4, 1, { "NONE", "A LITTLE", "SOME", "A LOT" } },
    { "rock", "ROCKS", offsetof(BattleSet, rock), 4, 0, { "NONE", "FEW", "SOME", "MANY" } },
    { "wild", "CORNERS", offsetof(BattleSet, wild), 2, 0, { "ALL ALIKE", "ALL DIFFERENT" } },
    { "near", "VILLAGES", offsetof(BattleSet, near_), 2, 0, { "FAR APART", "CLOSE TOGETHER" } },
    { "folk", "PEOPLE", offsetof(BattleSet, folk), 3, 0, { "A FEW", "MORE", "MANY" } },
    { "cut", "CUT CONTENT", offsetof(BattleSet, cut), 3, 1, { "OFF", "ON", "WITH DISASTERS" } },
    { "age", "AGING", offsetof(BattleSet, age), 4, 0, { "NORMAL", "SLOWER", "VERY SLOW", "NOT AT ALL" } },
    { "beasts", "WILD BEASTS", offsetof(BattleSet, beasts), 4, 0, { "OFF", "LIGHT", "MEDIUM", "HEAVY" } } };
enum { OPTS = sizeof k_option / sizeof k_option[0], WAY = 0, LAND = 2, WOOD = 8, NONE = 255 };

/* Quick Play's own. */
static BattleSet g_alone;
static int g_named, g_alone_on;           /* the land's name was typed; the last battle was Quick Play */
BattleSet* ui_quick_set(void) { return &g_alone; }
static BattleSet* the_set(void) { return net_on ? net_set() : &g_alone; }
static const char* section(void) { return net_on ? "battle" : "quick"; }
static uint8_t* option(int i) { return (uint8_t*)the_set() + k_option[i].at; }
static void new_land(void) { g_named = 0; battle_new_name(the_set()->map); }
const char* ui_map(void) { return the_set()->map; }
static void remembered(int fresh) {        /* the last one's options, or the first ones */
    BattleSet* s = the_set();
    for (int i = 0; i < OPTS; i++) {
        int first = !net_on && !strcmp(k_option[i].ini, "gold") ? 2 : !net_on && !strcmp(k_option[i].ini, "fog") ? 0 : k_option[i].first;
        int v = fresh ? first : present_ini_int(section(), k_option[i].ini, first);
        *option(i) = (uint8_t)(v < 0 || v >= k_option[i].n ? first : v);
        if (i == LAND) { int o = fresh ? -1 : present_ini_int(section(), "wood", -1); if (o < 0) { battle_amounts(s); for (int k = WOOD; k < WOOD + 3; k++) present_ini_set_int(section(), k_option[k].ini, *option(k)); } }
    }
    if (g_battle_test) {
        const char* t = g_battle_test;
        for (int i = 0; i < OPTS + 3 && *t; i++) {      /* the first eight, who, and the rest */
            int v = (int)strtol(t, (char**)&t, 10);
            if (*t) t++;
            if (i >= 8 && i < 11) { s->who[i - 7] = (uint8_t)v; continue; }
            *option(i < 8 ? i : i - 3) = (uint8_t)v;
            if (i == LAND) battle_amounts(s);
        }
        s->who[0] = B_PERSON;
        for (int p = 0; p < 4; p++) s->team[p] = (uint8_t)(p & 1);
    }
    if (!g_named || !s->map[0]) new_land();
}
/* Who is there and on which side. Quick Play had one line for both before: "foes". */
static void setup_who(int fresh) {
    BattleSet* s = the_set();
    char key[8];
    int foes = fresh || net_on ? 0 : present_ini_int("quick", "foes", 0);
    static const uint8_t n[6] = { 1, 2, 3, 2, 3, 3 }, way[6] = { B_FREE, B_FREE, B_FREE, B_TOGETHER, B_TOGETHER, B_TEAMS };
    if (foes < 0 || foes > 5) foes = 0;
    if (!net_on && !fresh && !g_battle_test && present_ini_int("quick", "who2", -1) < 0) s->way = way[foes], present_ini_set_int("quick", "way", s->way);
    for (int p = 0; p < 4; p++) {
        int first = !p ? B_PERSON : net_on ? B_OPEN : p <= n[foes] ? B_COMPUTER : B_CLOSED, side = net_on ? p & 1 : p > 1;
        sprintf(key, "who%d", p + 1);
        int v = fresh || !p ? first : present_ini_int(section(), key, first);
        s->who[p] = (uint8_t)(p && (v < (net_on ? B_OPEN : B_COMPUTER) || v > B_CLOSED) ? first : v);
        if (p) present_ini_set_int(section(), key, s->who[p]);
        sprintf(key, "team%d", p + 1);
        s->team[p] = (uint8_t)(fresh ? side : present_ini_int(section(), key, side) & 1);
        if (fresh) present_ini_set_int(section(), key, s->team[p]);
    }
}
static void setup_first(void) {            /* all as at first; the land keeps its name */
    remembered(1);
    for (int i = 0; i < OPTS; i++) present_ini_set_int(section(), k_option[i].ini, *option(i));
    setup_who(1);
}
static void battle_remembered(void) { setup_who(0); remembered(0); }
static void quick_remembered(void) {
    remembered(0);
    if (g_battle_test) battle_teams(&g_alone); else setup_who(0);
}
void ui_map_used(void) {
    g_alone_on = !net_on;
    if (!g_named) { new_land(); net_set_changed(); }
}
static volatile LONG g_fresh;             /* the page is to be written again */
void ui_map_name(const char* s) {
    char t[64];
    strncpy(t, s, 63); t[63] = 0;
    battle_name(t);
    if (net_on == NET_JOIN) return;
    if (t[0]) { strcpy(the_set()->map, t); g_named = 1; } else new_land();
    net_set_changed();
    InterlockedExchange(&g_fresh, 1);
}
/* The land to come, drawn again only when something of it changed. */
const uint32_t* ui_picture(void) {
    static uint32_t pic[PICTURE_W * PICTURE_H];
    static int had;
    static BattleSet was;
    uint32_t page = MEM32(MENU + 6);
    if (MEM32(G_MODE) != 1 || !MEM32(MENU) || page < LOBBY || page > QUICKS || (net_on && net_lobby() != 1)) return NULL;
    BattleSet s = *the_set();
    if (net_on) for (int p = 0; p < 4; p++) if (*net_seat(p)) s.who[p] = B_PERSON;
    if (had && !memcmp(&s, &was, sizeof s)) return pic;
    was = s; had = 1;
    battle_picture(&s, pic);
    return pic;
}
static void option_set(int i, int v) {
    *option(i) = (uint8_t)v;
    if (i == LAND) { battle_amounts(the_set()); for (int k = WOOD; k < WOOD + 3; k++) present_ini_set_int(section(), k_option[k].ini, *option(k)); }
    present_ini_set_int(section(), k_option[i].ini, *option(i));
    net_set_changed();
}
/* The options (options.c). Their letters are the small ones, which have
 * numbers too: a line's first word is which letters, the last whether it can
 * be chosen. */
static void settings_page(uint32_t menu, int page) {
    char s[80];
    int n = 0, plain;
    for (; options_line(page - SETTINGS, n, s, &plain); n++) {
        line_text(menu, n, s);
        MEM32(menu + 0x11E + LINE * n) = page == SETTINGS ? 0 : 1;
        MEM32(menu + 0x11E + LINE * n + 0x118) = !plain;
    }
    line_text(menu, n, "BACK");
    MEM32(menu + 0x11E + LINE * n) = 0;
    MEM32(menu + 0x11E + LINE * n + 0x118) = 1;
    MEM32(menu + 6) = (uint32_t)page;
    MEM32(menu + 0x16) = (uint32_t)++n;
    if ((int)MEM32(menu + 0xA) >= n) MEM32(menu + 0xA) = 0;
}
static void page_go(uint32_t page) { guest(sub_0041F7A0, MENU, 1, &page); }
/* ---- Load game: one list of all that was saved ----
 * The game's own saves (savegam0.sav on, ten with the names one gave them) and
 * the save states (F5, F10), the newest first. The game's own page is made
 * first, for its names and its heading, and one of its saves is loaded by it. */
enum { LOAD_INGAME = 8, SAVE_INGAME = 9, LOAD_TITLE = 13, OWN = 10, STATES = 9, ROWS = 10 };
typedef struct { int state, slot; FILETIME when; char text[80]; } Saved;
static Saved g_saved[OWN + STATES];
static int g_nsaved, g_from, g_turn_over, g_list;      /* g_list: the list is what the page shows */
static uint64_t moment(const FILETIME* t) { return (uint64_t)t->dwHighDateTime << 32 | t->dwLowDateTime; }
static int newer(const void* a, const void* b) { uint64_t x = moment(&((const Saved*)a)->when), y = moment(&((const Saved*)b)->when); return x < y ? 1 : x > y ? -1 : 0; }
static int when_was(const char* path, FILETIME* t) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &d) || d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return 0;
    *t = d.ftLastWriteTime;
    return 1;
}
static void state_what(int n, const char* path, FILETIME t, char* s) {       /* remembered: a state is large */
    static struct { FILETIME t; int known; char s[40]; } is[STATES + 1];
    if (!is[n].known || moment(&is[n].t) != moment(&t)) {
        const uint32_t at[3] = { 0x5E5CC3, G_MODE, 0x554FBC + 0xD00 * 4 + 0x3C };     /* the last: a battle's or Quick Play's mark */
        uint32_t v[3];
        is[n].t = t; is[n].known = 1;
        if (!state_peek(path, at, v, 3)) strcpy(is[n].s, "OTHER VERSION");
        else if (v[1] != 2) strcpy(is[n].s, "MENU");
        else if (v[2] == 0x33544142 || v[2] == 0x32544142 || v[2] == 0x594C5051) strcpy(is[n].s, "BATTLE");
        else if ((v[0] & 255) >= 1 && (v[0] & 255) <= 30) sprintf(is[n].s, "MISSION %u", v[0] & 255);
        else strcpy(is[n].s, "BATTLE");
    }
    strcpy(s, is[n].s);
}
static void saved_find(uint32_t menu) {
    char path[MAX_PATH], what[40];
    g_nsaved = 0;
    for (int i = 0; i < OWN + STATES; i++) {
        Saved* q = &g_saved[g_nsaved];
        FILETIME lt;
        SYSTEMTIME d;
        q->state = i >= OWN; q->slot = q->state ? i - OWN + 1 : i;
        if (q->state) state_slot(q->slot, path); else _snprintf(path, sizeof path - 1, "%ssavegam%d.sav", g_save_dir, i), path[sizeof path - 1] = 0;
        if (!when_was(path, &q->when)) continue;
        FileTimeToLocalFileTime(&q->when, &lt); FileTimeToSystemTime(&lt, &d);
        if (q->state) { state_what(q->slot, path, q->when, what); sprintf(q->text, "STATE %d  %s", q->slot, what); }
        else { sprintf(q->text, "%.40s", (const char*)PTR(menu + 0x122 + LINE * i)); }
        sprintf(q->text + strlen(q->text), "   %02d.%02d  %02d:%02d", d.wDay, d.wMonth, d.wHour, d.wMinute);
        g_nsaved++;
    }
    qsort(g_saved, (size_t)g_nsaved, sizeof g_saved[0], newer);
}
static void load_page(uint32_t menu) {
    int last = (int)MEM32(menu + 0x16) - 1, n = 0;
    uint8_t row[LINE], back[LINE];
    if (last != OWN) return;                                  /* not as we know it: the game's own */
    saved_find(menu);
    if (!g_turn_over || g_from >= g_nsaved) g_from = 0;
    g_turn_over = 0;
    memcpy(row, PTR(menu + 0x11E), LINE); memcpy(back, PTR(menu + 0x11E + LINE * last), LINE); *(uint32_t*)(row + 0x118) = 1;
    int more = g_nsaved > ROWS, show = more ? ROWS - 1 : ROWS;
    for (int i = g_from; i < g_nsaved && n < show; i++, n++) { memcpy(PTR(menu + 0x11E + LINE * n), row, LINE); line_text(menu, n, g_saved[i].text); }
    if (more) { memcpy(PTR(menu + 0x11E + LINE * n), row, LINE); line_text(menu, n++, g_from + show < g_nsaved ? "OLDER" : "NEWEST"); }
    memcpy(PTR(menu + 0x11E + LINE * n), back, LINE);
    MEM32(menu + 0x16) = (uint32_t)++n;
    MEM32(menu + 0xA) = 0;
    g_list = 1;
}
static void load_pick(uint32_t menu, uint32_t page, int i, int last) {
    int more = g_nsaved > ROWS, show = more ? ROWS - 1 : ROWS;
    if (i < last && !(more && i == last - 1) && g_from + i < g_nsaved && !g_saved[g_from + i].state) {       /* as if its own line had been chosen */
        g_list = 0;
        MEM32(menu + 0xA) = (uint32_t)g_saved[g_from + i].slot;
        MEM32(menu + 0x16) = OWN + 1;
        sub_0041F810();
        return;
    }
    if (i >= last) { g_list = 0; sub_0041F810(); return; }    /* back */
    g_esp += 4;
    if (more && i == last - 1) { g_from = g_from + show < g_nsaved ? g_from + show : 0; g_turn_over = 1; g_list = 0; page_go(page); return; }
    if (g_from + i < g_nsaved) state_want(-g_saved[g_from + i].slot);
}
/* ---- Save game: the nine save states, as in that list ----
 * One click saves into an empty one and the game goes on; one that is used asks
 * for a second click. The last line is the game's own page, with its ten saves
 * that one gives a name to. */
static int g_sure, g_own_save;            /* the state to be replaced, asked for once; the game's own page was asked for */
static void save_page(uint32_t menu) {
    char path[MAX_PATH], what[40], s[96];
    int last = (int)MEM32(menu + 0x16) - 1, n = 0;
    uint8_t row[LINE], back[LINE];
    if (last != OWN) return;
    memcpy(row, PTR(menu + 0x11E), LINE); memcpy(back, PTR(menu + 0x11E + LINE * last), LINE); *(uint32_t*)(row + 0x118) = 1;
    for (; n < STATES; n++) {
        FILETIME t, lt;
        SYSTEMTIME d;
        state_slot(n + 1, path);
        if (g_sure == n + 1) sprintf(s, "REPLACE STATE %d   CLICK AGAIN", n + 1);
        else if (!when_was(path, &t)) sprintf(s, "STATE %d  EMPTY", n + 1);
        else {
            FileTimeToLocalFileTime(&t, &lt); FileTimeToSystemTime(&lt, &d);
            state_what(n + 1, path, t, what);
            sprintf(s, "STATE %d  %s   %02d.%02d  %02d:%02d", n + 1, what, d.wDay, d.wMonth, d.wHour, d.wMinute);
        }
        memcpy(PTR(menu + 0x11E + LINE * n), row, LINE); line_text(menu, n, s);
    }
    memcpy(PTR(menu + 0x11E + LINE * n), row, LINE); line_text(menu, n++, "SAVE WITH A NAME");
    memcpy(PTR(menu + 0x11E + LINE * n), back, LINE);
    MEM32(menu + 0x16) = (uint32_t)++n;
    MEM32(menu + 0xA) = 0;
    g_list = 1;
}
static void save_pick(uint32_t menu, int i, int last) {
    char path[MAX_PATH];
    FILETIME t;
    int sure = g_sure;
    g_list = 0; g_sure = 0;
    if (i >= last) { sub_0041F810(); return; }                /* back */
    g_esp += 4;
    if (i == STATES) { g_own_save = 1; page_go(SAVE_INGAME); return; }
    state_slot(i + 1, path);
    if (when_was(path, &t) && sure != i + 1) { g_sure = i + 1; page_go(SAVE_INGAME); MEM32(menu + 0xA) = (uint32_t)i; return; }
    guest(sub_00403190, 0, 0, NULL);                          /* as CONTINUE does: the menu is not to be in the state */
    guest(sub_0041FFC0, MENU, 1, &(uint32_t){ 0 });
    state_want(i + 1);
}
void bb_menu_page(void) {
    uint32_t menu = g_ecx;
    int page = (int)ARG(0), n = 0;
    if (page == TOGETHER && net_on) page = LOBBY;
    if (page == LOBBY && !net_on) page = TOGETHER;
    if (page == QUICKS && net_on) page = LOBBY;
    if (page >= TOGETHER) ARG(0) = 1;                          /* lines like its own */
    g_list = 0;
    sub_0041ED10();
    MEM32(menu + 0x12) = MEM8(menu + 0x1E) > ' ' ? 189 : 180;   /* a heading: below the words under the logo */
    if (page == 1) {
        g_quick = !net_on;
        if (g_quick) { line_in(menu, QUICK); line_text(menu, QUICK, "QUICK PLAY"); }
        line_in(menu, 2 + g_quick); line_text(menu, 2 + g_quick, "MULTIPLAYER");
        line_in(menu, 3 + g_quick); line_text(menu, 3 + g_quick, "OPTIONS");
        line_out(menu, 4 + g_quick);                          /* INTRO: it plays at the start */
        return;
    }
    if ((page == LOAD_INGAME || page == LOAD_TITLE) && net_on != NET_JOIN) { load_page(menu); return; }
    if (page == SAVE_INGAME && !g_own_save) { save_page(menu); return; }
    if (page == INGAME) { g_own_save = g_sure = 0; line_in(menu, SAVE_GAME + 1); line_text(menu, SAVE_GAME + 1, "OPTIONS"); return; }
    if (page < TOGETHER) return;
    if (page >= SETTINGS) { settings_page(menu, page); return; }
    line_text(menu, 0, " ");                                  /* setup.h has the page */
    MEM32(menu + 0x11E) = 0; MEM32(menu + 0x11E + 0x118) = 1;
    MEM32(menu + 6) = (uint32_t)page;
    MEM32(menu + 0x16) = 1; MEM32(menu + 0xA) = 0;
}
#include "setup.h"
uint32_t ui_title_page(void) { return net_on == NET_JOIN || (net_on && net_mode() == NET_BATTLE) ? LOBBY : !net_on && battle_on() && g_alone_on ? QUICKS : 1; }
void bb_menu_pick(void) {
    uint32_t menu = g_ecx, page = MEM32(menu + 6), at = 2 + g_quick;
    int i = (int)MEM32(menu + 0xA), last = (int)MEM32(menu + 0x16) - 1;
    if (setup_on()) {                                         /* the mouse, where it is; keys come another way (setup_msg) */
        int x = (int)MEM32(g_esp + 12), y = (int)MEM32(g_esp + 16);
        g_esp += 4;
        if (g_cur_func == 0x0041EC60) setup_click(x, y);
        return;
    }
    if (g_list && (page == LOAD_INGAME || page == LOAD_TITLE || page == SAVE_INGAME)) {
        if (g_cur_func == 0x0041EC60) {                   /* the mouse, beside the lines */
            int x = (int)MEM32(g_esp + 12), y = (int)MEM32(g_esp + 16);     /* the return address is still there */
            uint32_t r = menu + 0x11E + LINE * (uint32_t)i + 0x104;
            if (x < (int)MEM32(r) || y < (int)MEM32(r + 4) || x > (int)MEM32(r + 8) || y > (int)MEM32(r + 12)) { g_esp += 4; return; }
        }
        if (page == SAVE_INGAME) save_pick(menu, i, last); else load_pick(menu, page, i, last);
        return;
    }
    if (page == 1 && g_quick && i == QUICK) { quick_remembered(); page_go(QUICKS); g_esp += 4; return; }
    if (page == 1 && i == 0) quick_forget();
    if ((page == 1 && i == (int)at + 1) || (page == INGAME && i == SAVE_GAME + 1)) { page_go(SETTINGS); g_esp += 4; return; }
    if (page == INGAME && i > SAVE_GAME) MEM32(menu + 0xA) = i - 1;
    if (page == 1 && i > QUICK && i != (int)at) MEM32(menu + 0xA) = i - g_quick - (i > (int)at);                /* two lines more by then, and INTRO left out */
    if (page < TOGETHER && !(page == 1 && i == (int)at)) { sub_0041F810(); return; }
    g_esp += 4;
    if (page >= SETTINGS) {
        if (g_cur_func == 0x0041EC60) {                   /* the mouse: a click beside the lines is not one on the last chosen */
            int x = (int)MEM32(g_esp + 8), y = (int)MEM32(g_esp + 12);
            uint32_t r = menu + 0x11E + LINE * (uint32_t)i + 0x104;
            if (x < (int)MEM32(r) || y < (int)MEM32(r + 4) || x > (int)MEM32(r + 8) || y > (int)MEM32(r + 12)) return;
        }
        if (i == last) page_go(page > SETTINGS ? SETTINGS : MEM32(G_MODE) == 2 ? INGAME : 1);
        else if (page == SETTINGS) page_go(SETTINGS + 1 + (uint32_t)i);
        else { options_step((int)page - SETTINGS, i, 1, 1); page_go(page); }
        return;
    }
    page_go(TOGETHER);
}
/* Asked between two turns of the game, as the F10 menu's commands are. */
int ui_options(void) { uint32_t p = MEM32(MENU + 6); return MEM32(MENU) && p >= SETTINGS && p < SETTINGS_END; }
void ui_page_fresh(void) { InterlockedExchange(&g_fresh, 1); }
static volatile LONG g_turn;              /* the wheel, in its own parts */
/* Escape with the tips open shuts them; the menu is for the next press, not for this one held down. */
static int tips_escape(const MSG* m) {
    static int held;
    if ((m->message != WM_KEYDOWN && m->message != WM_KEYUP) || m->wParam != VK_ESCAPE) return 0;
    if (m->message == WM_KEYUP) { int was = held; held = 0; return was; }
    if (held && m->lParam & (1 << 30)) return 1;
    held = MEM32(G_MODE) == 2 && !MEM32(MENU) && dd_tips_on();
    if (held) dd_tips(0);
    return held;
}
int ui_step(const MSG* m) {
    if (tips_escape(m)) return 1;
    if (setup_msg(m)) return 1;
    if (!ui_options()) return 0;
    if (m->message == WM_MOUSEWHEEL) InterlockedExchangeAdd(&g_turn, GET_WHEEL_DELTA_WPARAM(m->wParam));
    else if (m->message == WM_RBUTTONDOWN || m->message == WM_RBUTTONDBLCLK) InterlockedExchangeAdd(&g_turn, -WHEEL_DELTA);
    else if (m->message == WM_KEYDOWN && (m->wParam == VK_LEFT || m->wParam == VK_RIGHT)) InterlockedExchangeAdd(&g_turn, m->wParam == VK_LEFT ? -WHEEL_DELTA : WHEEL_DELTA);
    else return m->message == WM_RBUTTONUP || (m->message == WM_KEYUP && (m->wParam == VK_LEFT || m->wParam == VK_RIGHT));
    return 1;
}
static void options_tick(void) {
    if (!MEM32(MENU)) return;
    uint32_t page = MEM32(MENU + 6), i = MEM32(MENU + 0xA);
    LONG turn = g_turn / WHEEL_DELTA;
    if (!ui_options()) { InterlockedExchange(&g_turn, 0); if (page == INGAME && InterlockedExchange(&g_fresh, 0)) page_go(page); return; }
    if (turn) {
        InterlockedExchangeAdd(&g_turn, -turn * WHEEL_DELTA);
        if (page == SETTINGS || i + 1 >= MEM32(MENU + 0x16)) return;
        options_step((int)page - SETTINGS, (int)i, turn < 0 ? -1 : 1, 0);
        sound(0x484304);
        page_go(page);
    }
    static int w0, h0;
    int w = 0, h = 0;
    present_client(&w, &h);               /* the window has another size a little after it is asked to */
    if (w != w0 || h != h0) { w0 = w; h0 = h; InterlockedExchange(&g_fresh, 1); }
    if (InterlockedExchange(&g_fresh, 0)) page_go(page);
}
int ui_asked(void) { return (int)InterlockedExchange(&g_ask, 0); }
static void menu_tick(void) {
    static int was, changes;
    static uint32_t mode;
    uint32_t before = mode;
    mode = MEM32(G_MODE);
    int now = net_on, other = now != was, more = net_changes();
    uint32_t page = MEM32(MENU + 6);
    if (other && now == NET_HOST && net_mode() == NET_BATTLE) { battle_remembered(); net_set_changed(); more = net_changes(); }
    if (MEM32(G_MODE) != 1 || !MEM32(MENU) || (page < TOGETHER && page != 1)) return;
    if (page == 1 && before == 2 && ui_title_page() != 1) { uint32_t to = ui_title_page(); quick_forget(); page_go(to); return; }      /* given up */
    if (InterlockedExchange(&g_fresh, 0) && !other) { page_go(page); return; }
    was = now;
    if (!other && more == changes) return;
    changes = more;
    if (page == 1 && !other) return;
    if (other) page_go(!now ? (page == 1 ? 1 : TOGETHER) : now == NET_HOST && net_mode() == NET_STORY ? 1 : LOBBY);
    else page_go(page);
}

void ui_tick(int x, int y) {
    options_tick();
    menu_tick();
    setup_tick(x, y);
    quick_tick();
    if (!net_on && ME && MEM32(G_MODE) == 2) for (int g = 0; g < GROUPS; g++) if (SIZE(g) > 32) { ui_groups_clean(); break; }    /* a save from before */
    LONG turn = g_wheel / WHEEL_DELTA;       /* a fine wheel sends less than a notch at a time */
    if (turn) InterlockedExchangeAdd(&g_wheel, -turn * WHEEL_DELTA);
    if (turn && dd_panel(x, y, turn < 0 ? 1 : -1)) turn = 0;
    if (turn && dd_over_land(x, y)) { opt_land(turn < 0); turn = 0; }
    if (g_keys & 1 << K_OUT) turn--;
    if (g_keys & 1 << K_IN) turn++;
    for (; turn; turn += turn < 0 ? 1 : -1) dd_zoom(turn < 0 ? 1 : -1, x, y);
    for (; g_pinch.way; g_pinch.way += g_pinch.way < 0 ? 1 : -1) dd_zoom(g_pinch.way < 0 ? -1 : 1, g_pinch.x, g_pinch.y);
    build_tick(x, y);
    LONG k = InterlockedExchange(&g_keys, 0);
    if (!k || !wasd_ok()) return;
    int map = MEM32(0x48443C) == 0;
    if (k & 1 << K_WHEAT && map) place(0x4E, "Wheat can not be planted yet");
    if (k & 1 << K_HUT && map) place(0x71, "Peasant huts can not be built yet");
    if (k & 1 << K_CHICKEN && map) place(0x6F, "Chickens can not be bought yet");
    if (k & 1 << K_PAGE && map) dd_page(-1);
    if (k & 1 << K_TIPS && map) dd_tips(-1);
    if (k & 1 << K_MAN && map) a_man();
    if (k & 1 << K_PRIEST && map) a_holy(PRIEST);
    if (k & 1 << K_WIZARD && map) a_holy(WIZARD);
    if (k & 1 << K_ARMY && map) army();
    if (k & 1 << K_FREE && map) { MEM8(0x5E4740) = 0; let_go(); }
    if (k & 1 << K_GUARD && map) guard();
    if (k & 1 << K_DELETE && map) build_delete();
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

/* ---- a path, point by point (squad.c) ----
 * Shift and a click on the land, with either button. On one's own people and
 * buildings the left one goes on choosing, on an enemy the right one attacks. */
static int path_ready(void) {
    return MEM32(0x48473C) && !MEM32(0x484738) && ME && ours() && !MEM8(0x5C5B64) && !MEM8(0x5E4740) && !MEM8(0x4843E8) && !MEM32(0x48443C) && !MEM32(MENU)
        && !dd_over((int)MEM32(0x4846B8), (int)MEM32(0x4846BC)) && MEM8(object(MEM32(ME + 0x452)) + 0xD4) == 103;
}
int ui_path_next(int* x0, int* y0, int* x1, int* y1) {
    int n;
    *x1 = (int)MEM32(0x4846D0); *y1 = (int)MEM32(0x4846D4);
    return MEM32(G_MODE) == 2 && path_ready() ? squad_path_end(x0, y0, &n) : 0;
}
static int path_click(uint32_t o, int right) {
    static uint8_t to[WALK_STEPS][2];
    int x = (int)MEM32(0x4846D0), y = (int)MEM32(0x4846D4), sx, sy, n, straight;
    uint8_t type = o ? MEM8(o + 0xD4) : 0;
    if (!path_ready()) return 0;
    if (o && (type == 103 || type == 104) && (!right || MEM8(o + 0xF7) != MEM8(0x4843F0))) return 0;
    if (o && (MEM32(0x663578 + 914 * type) || (!right && type != 103 && MEM32(0x66359A + 914 * type)))) return 0;
    uint32_t who = (uint32_t)squad_path_end(&sx, &sy, &n);
    if (!who) return 0;
    if (n >= WALK_MOST) { line("This path is long enough"); return 1; }
    if (bb_route(who, sx, sy, x, y, to, &straight) < 0) {                          /* a tree, a rock: the square beside it */
        if (abs(to[0][0] - x) > 2 || abs(to[0][1] - y) > 2 || (to[0][0] == sx && to[0][1] == sy)) { line("There is no way there"); sound(0x4842E0); return 1; }
        x = to[0][0]; y = to[0][1];
    }
    uint8_t m[16] = { ORDER_PATH, 0, 12, 0, MEM8(0x4843F0), (uint8_t)x, (uint8_t)y };
    if (net_live) net_post(m); else build_order(m);
    sound(0x4842D8);
    return 1;
}

void bb_left_up(void) {
    uint32_t o = MEM32(TARGET);
    if (build_kill_click(o) || build_ballista() || path_click(o, 0)) { RET(0, 0); return; }
    if (!g_opt.mouse || MEM32(0x484738) || MEM8(0x4843E8)) { bb_net_click(); return; }      /* Ctrl: attack, destroy */
    uint8_t type = o ? MEM8(o + 0xD4) : 0, kind = MEM8(KIND);
    if (!MEM8(0x5C5B64)) build_pick(o);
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

/* The map of the land: the left button shows that place at once, whoever is
 * chosen, and the right one sends them there. With the mouse as in 1997 the
 * left one sends them, for there the right one has no orders. */
static int g_send;
void bb_land_click(void) {
    uint8_t n = ME ? CHOSEN : 0;
    uint32_t on_the_way = MEM32(0x4846EC);
    ARG(1) += bb_up; MEM32(0x4846BC) += bb_up;
    if (n && (!ours() || (g_opt.mouse && !g_send))) CHOSEN = 0;
    MEM32(0x4846EC) = 0;
    sub_004295B0();
    if (n) CHOSEN = n;
    MEM32(0x4846BC) -= bb_up;
    if (MEM32(0x4846EC)) {                /* the game glides there; this is the glide's end */
        MEM32(0x5FE288) = MEM32(0x6A8F28); MEM32(0x5FE290) = MEM32(0x6A8F24);
        MEM32(0x4846F0) = MEM32(0x4846F4) = MEM32(0x4846F8) = MEM32(0x4846FC) = 0;
        MEM32(0x4846EC) = 0;
    } else MEM32(0x4846EC) = on_the_way;
}
static int land_go(int x, int y) {
    if (!MEM32(0x5EAC80) || MEM8(0x5EAC8D) || x >= 0xAC || y + (int)bb_up <= 0x30 || y + (int)bb_up >= 0x92) return 0;
    uint32_t a[2] = { (uint32_t)y, (uint32_t)x };
    g_send = 1;
    if (ours()) guest(bb_land_click, 0x5EAC80, 2, a);
    g_send = 0;
    return 1;
}

/* A finger has one button: is this tap an order for whoever is chosen, as the
 * right one is, or does it choose, as the left one does? What it touches is known. */
int ui_tap_orders(void) {
    uint32_t o = MEM32(UNDER);
    if (!g_opt.mouse || MEM8(0x5C5B64) || build_kill_on() || MEM32(0x48443C)) return 0;
    if (MEM8(0x5E4740)) return 1;                                    /* a spell */
    if (!ours()) return 0;
    if (!o || MEM8(o + 0xF7) != MEM8(0x4843F0) || (MEM8(o + 0xD4) != 103 && MEM8(o + 0xD4) != 104)) return 1;
    return MEM8(object(MEM32(ME + 0x452)) + 0xFC) == 26 && object(MEM32(ME + 0x452)) != o;       /* the shield: that one is to be protected */
}
static int g_closed;                      /* this press shut a building's card */
/* A spell chosen on the wheel, and a click on the land: the right button casts
 * it; the left one puts it away. With the mouse as in 1997 the left one casts. */
static void spell_away(void) {
    MEM8(0x5E4740) = 0; MEM32(0x6B0858 + 0x1C) = 0;      /* and its sign on the wheel */
    guest(sub_0041B550, 0x6B0858, 1, &(uint32_t){ 0 });
}
void bb_spell_left(void) {
    if (!g_opt.mouse) { sub_0041B5D0(); return; }
    spell_away();
    line("Right click casts a spell");
    RET(0, 3);
}
static void spell_right(int x, int y) {
    uint32_t a[3] = { MEM8(0x5E4740), MEM32(0x4846D0), MEM32(0x4846D4) };
    int land = MEM32(0x5EAC80) && !MEM8(0x5EAC8D) && x < 0xAC && y + (int)bb_up > 0x30 && y + (int)bb_up < 0x92;
    if (g_closed) return;
    if (land || MEM32(0x48443C) || dd_over(x, y)) { spell_away(); return; }
    guest(sub_0041B5D0, 0x6B0858, 3, a);   /* too far, or no room there: it says so and stays chosen */
}
void bb_right_down(void) {
    g_closed = MEM32(0x640CE8) != 0 || dd_page_on() || dd_tips_on();
    if (dd_tips_on()) { dd_tips(0); RET(0, 0); return; }
    if (dd_page_on()) { dd_page(0); RET(0, 0); return; }
    sub_0041C490();
}

void bb_right_up(void) {                  /* let go again without having scrolled */
    uint32_t me = MEM32(0x4844A8);
    int x = (int)MEM32(0x4846B8), y = (int)MEM32(0x4846BC);
    if (!g_opt.mouse) { sub_00427810(); return; }
    RET(0, 0);
    if (build_kill_end() || build_right(x, y)) return;
    if (MEM8(0x5C5B64)) { MEM8(0x5E4740) = 0; return; }        /* not here after all */
    if (MEM8(0x5E4740)) { spell_right(x, y); return; }
    if (!g_closed && !MEM32(0x48443C) && land_go(x, y)) return;
    if (g_closed || !me || !MEM8(me + 0x451) || MEM32(0x48443C) || dd_over(x, y)) return;
    if (path_click(MEM32(UNDER), 1)) return;
    uint32_t o = MEM32(0x553F90) + 314 * MEM32(me + 0x452);
    if (MEM8(o + 0xF7) != MEM8(0x4843F0) || MEM32(0x663578 + 914 * MEM8(o + 0xD4))) return;      /* not ours, or a building */
    if (MEM8(KIND) == 0x20) MEM8(KIND) = 0x21;                       /* nothing to do with that: go there */
    if (MEM8(KIND) < 0x21) return;
    MEM32(TARGET) = MEM32(UNDER);
    guest(bb_net_click, 0, 0, NULL);
}
