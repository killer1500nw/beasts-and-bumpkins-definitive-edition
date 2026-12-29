/*
 * Beasts & Bumpkins - keys and mouse buttons as games have them now.
 *
 * Shortcuts: F a wheat field, H a peasant hut, C a chicken, G the game's speed
 * (+ and - too), Home or V the own village,
 * M a village man to be trained, again the next one,
 * 1 to 9 and 0 a group of villagers (see there),
 * Delete removes what is chosen (build.c),
 * the mouse's wheel or Page Up and Page Down how far out the map is seen from. And with the mouse the left button
 * chooses, or lets go on bare ground, and the right one gives the order whose
 * sign the pointer shows.
 */
#include "bb.h"
#include "net.h"
#include "battle.h"
#include "recomp_funcs.h"
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include <ctype.h>
#include <stdlib.h>
#include "present/present.h"

void bb_net_click(void);

/* ---- keys: seen where messages are, done at the main loop's next turn ---- */

enum { K_WHEAT, K_HUT, K_CHICKEN, K_SPEED, K_FASTER, K_SLOWER, K_HOME, K_OUT, K_IN, K_DELETE, K_PAGE, K_MAN, K_GUARD, K_ARMY };
static volatile LONG g_keys, g_wheel;

void ui_wheel(int delta) { if (wasd_ok()) InterlockedExchangeAdd(&g_wheel, delta); }

void ui_key(const MSG* m) {
    static const struct { uint8_t vk, what; } k[] = {
        { 'F', K_WHEAT }, { 'H', K_HUT }, { 'C', K_CHICKEN }, { 'G', K_SPEED }, { VK_HOME, K_HOME }, { 'V', K_HOME },
        { VK_ADD, K_FASTER }, { VK_OEM_PLUS, K_FASTER }, { VK_SUBTRACT, K_SLOWER }, { VK_OEM_MINUS, K_SLOWER },
        { VK_NEXT, K_OUT }, { VK_PRIOR, K_IN }, { VK_DELETE, K_DELETE }, { 'I', K_PAGE }, { 'M', K_MAN }, { 'T', K_GUARD } };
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
static void no(uint32_t text) { sound(0x4842E0); line(MEM32(text) ? (const char*)PTR(MEM32(text)) : ""); }
/* ---- the royal advisor's own warnings, about the player's village ----
 * Wheat planted in spring is ripe in autumn, and a bakery makes bread of it: the
 * farm is for milk. Only what changes is news, so a game that is loaded or begun
 * says nothing about how it already is; but for those who are dying of thirst or
 * hunger, who are told of then too: once, until nobody is and half a season is over. */
int g_test_plague;                       /* --plague N: every N steps a woman is gone, and halfway somebody falls ill, to test */
static int builds(uint8_t id) {
    uint32_t me = MEM32(0x4844A8);
    for (int i = 0; me && i < MEM8(me + 0x2BE); i++) if (MEM8(me + 0x27E + i) == id) return 1;
    return 0;
}
static uint32_t g_warned;                /* the step of the last one: a second at once would push it away */
static void warn(const char* s) {
    g_warned = MEM32(0x4842C4);
    if (g_test_plague) fprintf(stderr, "[advice] step %u: %s\n", MEM32(0x4842C4), s);
    line(s);
}
/* Whoever goes into the guild of his own trade comes out as a village man again, for
 * nothing (0x454FC0). Of those the village has, with such a guild: the first of these. */
static const struct { uint8_t kind, house; const char *who, *where; } k_trade[] = {
    { 7, 207, "a footman", "a footmans guild" }, { 19, 145, "an archer", "an archers guild" }, { 8, 152, "a knight", "a knights guild" }, { 6, 154, "a pikeman", "a prison" },
    { 9, 86, "a wizard", "a wizards guild" }, { 4, 69, "a builder", "a builders guild" }, { 20, 150, "a minstrel", "a minstrels guild" }, { 5, 66, "a tax man", "a town hall" }, { 3, 1, "a priest", "a church" } };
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
    enum { READ = 200 };
    int f = 0, men = 0, boys = 0, ill = 0, bakery = 0, all = 0, dying[2] = { 0 };
    if (begun && now == step) return;
    if (begun && g_test_plague > 1 && (now + (uint32_t)g_test_plague / 2) / (uint32_t)g_test_plague != (step + (uint32_t)g_test_plague / 2) / (uint32_t)g_test_plague)
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xF7) == me && MEM8(o + 0xD4) == 0x67 && (int16_t)MEM16(o + 0xA0) > 0 && !MEM8(o + 0x11E)) { MEM8(o + 0x11E) = 1; break; }
    if (begun && g_test_plague > 1 && now / (uint32_t)g_test_plague != step / (uint32_t)g_test_plague)
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xF7) == me && MEM8(o + 0xD4) == 0x67 && MEM8(o + 0xF4) == 2) { MEM8(o + 0xF4) = 3; break; }
    for (uint32_t o = MEM32(0x554F98), i = 0; o && i < 5000; o = MEM32(o + 4), i++) {
        uint8_t t = MEM8(o + 0xD4);
        if (MEM8(o + 0xF7) != me) continue;
        if (t == 0x67 && !(MEM32(o + 0x9C) & 0x200000) && (int16_t)MEM16(o + 0xA0) > 0) for (int k = 0; k < 2; k++) dying[k] += MEM8(o + 0x100 + k) < 0x10;      /* as in the bar */
        if (t == 0x67) all++, f += MEM8(o + 0xF4) == 2 || MEM8(o + 0xF4) == 33, men += MEM8(o + 0xF4) == 1 || MEM8(o + 0xF4) == 32, boys += MEM8(o + 0xF4) == 13, ill += MEM8(o + 0x11E) && (int16_t)MEM16(o + 0xA0) > 0;
        else if (MEM8(0x6638C7 + 914 * t) == 7) bakery = 1;
    }
    int same = begun && whose == me && now > step && now - step < SEASON && all;
    if (same) {
        if (season == 3 && s == 0 && bakery && builds(0x4E))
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
            if (j >= 0) sprintf(say, "No village men are left! Send %s back into %s, and he becomes a villager again.", k_trade[j].who, k_trade[j].where);
            else strcpy(say, boys ? "No village men are left! We must wait for our boys to grow up. Keep them safe!" : "No village men are left, and no boys to become men!");
            warn(say);
            alone = 1;
        }
    } else {
        well = calm[0] = calm[1] = now - SEASON; g_warned = now - SEASON;
        told[0] = told[1] = alone = 0; manned = now - SEASON;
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
    uint8_t m[16] = { 19, 0, 16, 0, MEM8(0x4843F0), 0, 0, 0, 0, 0, 2, 0, MEM8(object(MEM32(ME + 0x452)) + 0xFC) == STAND ? 0 : STAND };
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
enum { MENU = 0x5CA308, LINE = 0x11C, TOGETHER = 0x40, LOBBY, OPTIONS, LANDS, QUICKS, MORE, SETTINGS, SETTINGS_END = SETTINGS + O_PAGES, INGAME = 5, SAVE_GAME = 2, QUICK = 1 };
static volatile LONG g_ask;               /* 1 host a battle, 2 join, 3 leave, 4 host the story, 5 name the land: asked in the menu */
static void line_in(uint32_t menu, int i) {
    memmove(PTR(menu + 0x11E + LINE * (i + 1)), PTR(menu + 0x11E + LINE * i), (size_t)LINE * (MEM32(menu + 0x16) - i));
    MEM32(menu + 0x16)++;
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
/* What is on which page, from its first line on. */
static const uint8_t k_battle[] = { 0, 1, 3, NONE }, k_more[] = { 4, 13, 5, 14, 16, 6, 15, 7, NONE }, k_lands[] = { LAND, 8, 9, 10, 11, 12, NONE };
static const uint8_t* page_options(uint32_t page) { return page == OPTIONS ? k_battle : page == MORE ? k_more : k_lands; }

/* Quick Play's own: whom one fights says who is there and on which side. */
static BattleSet g_alone;
static int g_foes, g_named, g_alone_on;   /* the land's name was typed; the last battle was Quick Play */
static const char* k_foes[] = { "ONE ENEMY", "TWO ENEMIES", "THREE ENEMIES", "TWO WHO ARE ALLIES", "THREE WHO ARE ALLIES", "TWO WITH AN ALLY" };
enum { FOES = sizeof k_foes / sizeof k_foes[0] };
static void foes_set(void) {
    static const uint8_t n[FOES] = { 1, 2, 3, 2, 3, 3 }, way[FOES] = { B_FREE, B_FREE, B_FREE, B_TOGETHER, B_TOGETHER, B_TEAMS };
    g_alone.way = way[g_foes]; g_alone.who[0] = B_PERSON;
    for (int p = 0; p < 4; p++) { if (p) g_alone.who[p] = p <= n[g_foes] ? B_COMPUTER : B_CLOSED; g_alone.team[p] = p > 1; }
    battle_teams(&g_alone);
}
BattleSet* ui_quick_set(void) { return &g_alone; }
static BattleSet* the_set(void) { return net_on ? net_set() : &g_alone; }
static const char* section(void) { return net_on ? "battle" : "quick"; }
static uint8_t* option(int i) { return (uint8_t*)the_set() + k_option[i].at; }
static void new_land(void) { g_named = 0; battle_new_name(the_set()->map); }
const char* ui_map(void) { return the_set()->map; }
static void remembered(void) {             /* the last one's options */
    BattleSet* s = the_set();
    for (int i = 0; i < OPTS; i++) {
        int first = !net_on && !strcmp(k_option[i].ini, "gold") ? 2 : !net_on && !strcmp(k_option[i].ini, "fog") ? 0 : k_option[i].first;
        int v = present_ini_int(section(), k_option[i].ini, first);
        *option(i) = (uint8_t)(v < 0 || v >= k_option[i].n ? first : v);
        if (i == LAND) { int o = present_ini_int(section(), "wood", -1); if (o < 0) { battle_amounts(s); for (int k = WOOD; k < WOOD + 3; k++) present_ini_set_int(section(), k_option[k].ini, *option(k)); } }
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
static void battle_remembered(void) {
    char key[8];
    for (int p = 1; p < 4; p++) {
        sprintf(key, "who%d", p + 1);
        int v = present_ini_int("battle", key, B_OPEN);
        net_set()->who[p] = (uint8_t)(v < 0 || v > B_CLOSED ? B_OPEN : v);
    }
    net_set()->who[0] = B_PERSON;
    for (int p = 0; p < 4; p++) net_set()->team[p] = (uint8_t)(p & 1);
    remembered();
}
static void quick_remembered(void) {
    g_foes = present_ini_int("quick", "foes", 0);
    if (g_foes < 0 || g_foes >= FOES) g_foes = 0;
    remembered();
    if (g_battle_test) battle_teams(&g_alone); else foes_set();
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
    static uint32_t pic[PICTURE_W * PICTURE_H], me = 9;
    static BattleSet was;
    uint32_t page = MEM32(MENU + 6), i = net_on ? (uint32_t)net_my_seat() : 0;
    if (MEM32(G_MODE) != 1 || !MEM32(MENU) || page < LOBBY || page > MORE || (net_on && net_lobby() != 1)) return NULL;
    BattleSet s = *the_set();
    if (net_on) for (int p = 0; p < 4; p++) if (*net_seat(p)) s.who[p] = B_PERSON;
    if (me == i && !memcmp(&s, &was, sizeof s)) return pic;
    was = s; me = i;
    battle_picture(&s, i, pic);
    return pic;
}
static void village_text(int p, char* s) {
    const BattleSet* b = net_set();
    static const char* who[4] = { "OPEN", "COMPUTER", "NOBODY", "OPEN" };
    char name[24];
    static const char* nth[4] = { "FIRST", "SECOND", "THIRD", "FOURTH" };
    int n = 0;
    for (const char* c = net_seat(p); *c; c++) if (isalpha((uint8_t)*c) || (*c == ' ' && n)) name[n++] = (char)toupper((uint8_t)*c);
    name[n] = 0;
    if (!n) strcpy(name, *net_seat(p) ? "A FRIEND" : who[b->who[p]]);
    sprintf(s, "%s  %s", nth[p], name);
    if (b->who[p] != B_CLOSED && b->way == B_TEAMS) strcat(s, b->team[p] ? "  TEAM TWO" : "  TEAM ONE");
}
/* A village's line: open, the computer's, nobody's; with two teams the side too. */
static void village_next(int p) {
    BattleSet* b = net_set();
    int teams = b->way == B_TEAMS;
    if (*net_seat(p)) { if (!teams) return; b->team[p] ^= 1; }
    else if (teams && b->who[p] != B_CLOSED && !b->team[p]) b->team[p] = 1;
    else { b->team[p] = 0; b->who[p] = b->who[p] == B_COMPUTER ? B_CLOSED : b->who[p] == B_CLOSED ? B_OPEN : B_COMPUTER; }
    char key[8];
    sprintf(key, "who%d", p + 1);
    if (p) present_ini_set_int("battle", key, b->who[p]);
    net_set_changed();
}
static void option_text(int i, char* s) { sprintf(s, "%s  %s", k_option[i].name, k_option[i].is[*option(i) < k_option[i].n ? *option(i) : 0]); }
static void option_next(int i) {
    *option(i) = (uint8_t)((*option(i) + 1) % k_option[i].n);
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
void bb_menu_page(void) {
    uint32_t menu = g_ecx;
    int page = (int)ARG(0), n = 0;
    if (page == TOGETHER && net_on) page = LOBBY;
    if ((page == LOBBY || page == OPTIONS) && !net_on) page = TOGETHER;
    if (page == QUICKS && net_on) page = LOBBY;
    if (page >= TOGETHER) ARG(0) = 1;                          /* lines like its own */
    sub_0041ED10();
    if (page == 1) {
        g_quick = !net_on;
        if (g_quick) { line_in(menu, QUICK); line_text(menu, QUICK, "QUICK PLAY"); }
        line_in(menu, 2 + g_quick); line_text(menu, 2 + g_quick, "MULTIPLAYER");
        line_in(menu, 3 + g_quick); line_text(menu, 3 + g_quick, "OPTIONS");
        return;
    }
    if (page == INGAME) { line_in(menu, SAVE_GAME + 1); line_text(menu, SAVE_GAME + 1, "OPTIONS"); return; }
    if (page < TOGETHER) return;
    char s[80];
    if (page >= SETTINGS) { settings_page(menu, page); return; }
    int host = net_on == NET_HOST, lobby = net_lobby();
    if (page == TOGETHER) {
        line_text(menu, n++, "BATTLE"); line_text(menu, n++, "CO OP STORY"); line_text(menu, n++, "JOIN A GAME"); line_text(menu, n++, "BACK");
    } else if (page == LOBBY) {
        if (lobby == 1) {
            for (int p = 0; p < 4; p++) { village_text(p, s); line_text(menu, n++, s); }
            line_text(menu, n++, host ? "OPTIONS" : "SEE THE OPTIONS");
            line_text(menu, n++, host ? "THE LAND" : "SEE THE LAND");
            if (host) line_text(menu, n++, "START THE BATTLE");
        } else if (host) {
            strcpy(s, "WITH YOU "); for (int p = 1; p < 4; p++) if (*net_seat(p)) sprintf(s + strlen(s), " %.16s", net_seat(p));
            for (char* c = s; *c; c++) *c = (char)toupper((uint8_t)*c);
            line_text(menu, n++, s[9] ? s : "NOW BEGIN OR LOAD A GAME");
        } else line_text(menu, n++, lobby == 2 ? "WAITING FOR THE HOST" : "JOINING");
        line_text(menu, n++, host ? "STOP HOSTING" : "LEAVE THE GAME");
        if (host && lobby != 1) line_text(menu, n++, "BACK");
    } else if (page == QUICKS) {
        line_text(menu, n++, "START THE BATTLE");
        sprintf(s, "FIGHT  %s", k_foes[g_foes]); line_text(menu, n++, s);
        for (int i = 1; i < 4; i += 2) { option_text(i, s); line_text(menu, n++, s); }
        line_text(menu, n++, "THE LAND"); line_text(menu, n++, "MORE OPTIONS"); line_text(menu, n++, "BACK");
    } else {
        if (page == LANDS) {
            sprintf(s, "CALLED  %s", the_set()->map); line_text(menu, n++, s);
            if (net_on != NET_JOIN) line_text(menu, n++, "TYPE ITS NAME");
        }
        for (const uint8_t* o = page_options((uint32_t)page); *o != NONE; o++) { option_text(*o, s); line_text(menu, n++, s); }
        if (page == OPTIONS) line_text(menu, n++, "MORE OPTIONS");
        line_text(menu, n++, "BACK");
    }
    MEM32(menu + 6) = (uint32_t)page;
    MEM32(menu + 0x16) = (uint32_t)n;
    for (int i = 0; i < n; i++) { memset(PTR(menu + 0x11E + LINE * i), 0, 4); }
    if ((int)MEM32(menu + 0xA) >= n) MEM32(menu + 0xA) = 0;
}
uint32_t ui_title_page(void) { return net_on == NET_JOIN || (net_on && net_mode() == NET_BATTLE) ? LOBBY : !net_on && battle_on() && g_alone_on ? QUICKS : 1; }
static void page_go(uint32_t page) { guest(sub_0041F7A0, MENU, 1, &page); }
void bb_menu_pick(void) {
    uint32_t menu = g_ecx, page = MEM32(menu + 6), at = 2 + g_quick;
    int i = (int)MEM32(menu + 0xA), last = (int)MEM32(menu + 0x16) - 1, host = net_on == NET_HOST;
    if (page == 1 && g_quick && i == QUICK) { quick_remembered(); page_go(QUICKS); g_esp += 4; return; }
    if (page == 1 && i == 0) quick_forget();
    if ((page == 1 && i == (int)at + 1) || (page == INGAME && i == SAVE_GAME + 1)) { page_go(SETTINGS); g_esp += 4; return; }
    if (page == INGAME && i > SAVE_GAME) MEM32(menu + 0xA) = i - 1;
    if (page == 1 && i > QUICK && i != (int)at) MEM32(menu + 0xA) = i - g_quick - 2 * (i > (int)at);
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
    if (page == 1) page_go(TOGETHER);
    else if (page == TOGETHER) {
        if (i == last) page_go(1);
        else InterlockedExchange(&g_ask, i == 0 ? 1 : i == 1 ? 4 : 2);
    } else if (page == LOBBY && net_lobby() == 1) {
        if (i < 4) { if (host) { village_next(i); page_go(LOBBY); } }
        else if (i == 4) page_go(OPTIONS);
        else if (i == 5) page_go(LANDS);
        else if (i == last) InterlockedExchange(&g_ask, 3);
        else net_start();
    } else if (page == LOBBY) {
        if (host && i == last) page_go(1);
        else if (i == 1) InterlockedExchange(&g_ask, 3);
    } else if (page == QUICKS) {
        if (i == last) { page_go(1); return; }
        if (i == 0) { quick_start(); return; }
        if (i == 4 || i == 5) { page_go(i == 4 ? LANDS : MORE); return; }
        if (i == 1) { g_foes = (g_foes + 1) % FOES; present_ini_set_int("quick", "foes", g_foes); foes_set(); }
        else option_next(i == 2 ? 1 : 3);
        page_go(QUICKS);
    } else if (i == last) page_go(!net_on ? QUICKS : page == MORE ? OPTIONS : LOBBY);
    else if (page == OPTIONS && i == last - 1) page_go(MORE);
    else if (host || !net_on) {
        if (page == LANDS && i == 0) { new_land(); net_set_changed(); }
        else if (page == LANDS && i == 1) { InterlockedExchange(&g_ask, 5); return; }
        else option_next(page_options(page)[page == LANDS ? i - 2 : i]);
        page_go(page);
    }
}
/* Asked between two turns of the game, as the F10 menu's commands are. */
int ui_options(void) { uint32_t p = MEM32(MENU + 6); return MEM32(MENU) && p >= SETTINGS && p < SETTINGS_END; }
void ui_page_fresh(void) { InterlockedExchange(&g_fresh, 1); }
static volatile LONG g_turn;              /* the wheel, in its own parts */
int ui_step(const MSG* m) {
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
    quick_tick();
    if (!net_on && ME && MEM32(G_MODE) == 2) for (int g = 0; g < GROUPS; g++) if (SIZE(g) > 32) { ui_groups_clean(); break; }    /* a save from before */
    LONG turn = g_wheel / WHEEL_DELTA;       /* a fine wheel sends less than a notch at a time */
    if (turn) InterlockedExchangeAdd(&g_wheel, -turn * WHEEL_DELTA);
    if (turn && dd_panel(x, y, turn < 0 ? 1 : -1)) turn = 0;
    if (turn && dd_over_land(x, y)) { opt_land(turn < 0); turn = 0; }
    if (g_keys & 1 << K_OUT) turn--;
    if (g_keys & 1 << K_IN) turn++;
    for (; turn; turn += turn < 0 ? 1 : -1) dd_zoom(turn < 0 ? 1 : -1, x, y);
    build_tick(x, y);
    LONG k = InterlockedExchange(&g_keys, 0);
    if (!k || !wasd_ok()) return;
    int map = MEM32(0x48443C) == 0;
    if (k & 1 << K_WHEAT && map) place(0x4E, "Wheat can not be planted yet");
    if (k & 1 << K_HUT && map) place(0x71, "Peasant huts can not be built yet");
    if (k & 1 << K_CHICKEN && map) place(0x6F, "Chickens can not be bought yet");
    if (k & 1 << K_PAGE && map) dd_page(-1);
    if (k & 1 << K_MAN && map) a_man();
    if (k & 1 << K_ARMY && map) army();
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

void bb_left_up(void) {
    uint32_t o = MEM32(TARGET);
    if (build_kill_click(o) || build_ballista()) { RET(0, 0); return; }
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
    g_closed = MEM32(0x640CE8) != 0 || dd_page_on();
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
    uint32_t o = MEM32(0x553F90) + 314 * MEM32(me + 0x452);
    if (MEM8(o + 0xF7) != MEM8(0x4843F0) || MEM32(0x663578 + 914 * MEM8(o + 0xD4))) return;      /* not ours, or a building */
    if (MEM8(KIND) == 0x20) MEM8(KIND) = 0x21;                       /* nothing to do with that: go there */
    if (MEM8(KIND) < 0x21) return;
    MEM32(TARGET) = MEM32(UNDER);
    guest(bb_net_click, 0, 0, NULL);
}
