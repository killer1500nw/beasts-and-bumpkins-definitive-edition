/*
 * Beasts & Bumpkins - building as games have it now.
 *
 * What stands in the way and is one square big goes, for 25 gold each; with
 * something to build at the pointer the right button takes such a thing away;
 * the left one, held, goes on building; Delete removes the building one has
 * chosen or kills whoever is; and there is a campfire to build.
 *
 * All that changes the world is an order (net.c), looked at again when it is
 * carried out: when playing together the land may be another by then.
 */
#include "bb.h"
#include "net.h"
#include "battle.h"
#include "recomp_funcs.h"
#include <stdlib.h>
#include <string.h>

#define TYPE(t)   (0x663538u + 914u * (t))
#define BIG(t)    MEM32(TYPE(t) + 0x40)
#define FOOT(t)   (TYPE(t) + 0x150)
#define COST(t)   MEM16(TYPE(t) + 0x380)
#define KEEP(t)   MEM32(TYPE(t) + 0x386)
#define CELL(x, y) (0x559B60u + 12u * ((y) * 192u + (x)))
#define BLOCK(p)  (0x554FBCu + 0xD00u * (p))
#define GOLD(p)   (int)MEM32(BLOCK(p) + 0x4A)
#define LOCAL     MEM8(0x4843F0)
#define PLACING   MEM8(0x5C5B64)
#define WHY       MEM32(0x48472C)         /* one can not build there: the game's reasons are 1 to 4 */
#define LINE      0x6033D8u
#define FIRE      143
#define FIRE_ICON 0x7F
#define PRICE     25
#define WALL      122
#define TREBUCHET 166                     /* its site: finished, it is a unit */
#define BALLISTA  70
#define ITS_SITE  128
/* More of what was left out: things to build, and what comes down on a place. */
#define CRATE     25
#define BOMBS     40
#define CLOUD     42
#define QUAKE     44
#define BRIDGE    74
#define THUMPER   80
#define TOWER     81
#define ARCH      82
#define BOMBER    91
#define BUSHMAN   92
extern int g_net_log;                     /* --net-log */

static uint32_t obj(uint32_t id) { return MEM32(0x553F90) + 314 * id; }
static uint32_t id_of(uint32_t o) { return (o - MEM32(0x553F90)) / 314; }
static int gone(uint32_t o) { return !MEM32(o) || MEM8(o + 0x9D) & 0x10; }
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
static void sound(uint32_t which) { uint32_t s = MEM32(which); guest(sub_00415860, 0, 1, &s); }
static void line(const char* s) { uint32_t a[2] = { LINE, 1 }; strcpy((char*)PTR(LINE), s); guest(sub_0041E310, 0x5ECF38, 2, a); }

/* ---- the campfire ----
 * The game has it, but not to be built: without a price or a square of its own,
 * and wanting a path to its door. The price and the tile's picture stay in the
 * table; the square and the door only while one is built, for the villages'
 * own fires are to go on as they were (and cost nothing: bb_price). */
static int g_buying;
/* What the makers left out, in the bar's order: walls and the like, weapons,
 * disasters. The tile shows the thing itself: its picture, which one of it,
 * and how far down it stands. */
enum { SIMPLE = 3, ALL = 7 };
static const struct { uint8_t t; const char* name; uint32_t pic; uint8_t frame, down; } k_cut[] = {
    { WALL, NULL, 0, 0, 0 }, { ARCH, "stone arch", 0x5CF3E8, 0, 48 }, { BRIDGE, "bridge", 0x5D1554, 0, 26 },
    { TOWER, "stone tower", 0x5E4744, 0, 44 }, { THUMPER, "thumper", 0x63F05C, 0, 40 },
    { TREBUCHET, "trebuchet", 0x5C77B0, 0, 40 }, { ITS_SITE, "ballista", 0x604648, 0, 40 },
    { BUSHMAN, "walking tree", 0x63F0C0, 0, 50 }, { BOMBER, "bomber", 0x600150, 0, 48 },
    { CRATE, "plague crate", 0x6AD1EC, 0, 44 },     /* its green gas makes everybody near it ill, whatever the battle's illness */
    { CLOUD, "cloud of fire", 0x6634D0, 0, 48 }, { BOMBS, "fire bombing", 0x5F6E18, 0, 40 }, { QUAKE, "earthquake", 0x6AFB30, 0, 40 } };
enum { CUTS = sizeof k_cut / sizeof k_cut[0] };
static int cut_on(void) { return battle_on() ? battle_set()->cut : 0; }
void build_fire(void) {
    if (MEM32(G_MODE) != 2) return;
    COST(FIRE) = 150;
    MEM8(TYPE(FIRE) + 0x38C) = FIRE_ICON;
    MEM8(TYPE(FIRE) + 0x38D) = 1;
    if (!battle_on()) return;
    for (int i = 0; i < CUTS; i++) if (k_cut[i].name) { strcpy((char*)PTR(TYPE(k_cut[i].t)), k_cut[i].name); MEM8(TYPE(k_cut[i].t) + 0x38C) = (uint8_t)(FIRE_ICON - i); }
    strcpy((char*)PTR(TYPE(BALLISTA)), "ballista");
    KEEP(BRIDGE) = cut_on() != 0;
    if (cut_on() && MEM32(0x6024C4)) MEM32(MEM32(0x6024C4) + 0x5C) = 1;      /* the walking tree's eyes: the game never draws a picture without see-through parts */
}
/* Some have no square of their own, like the fire: they get one while the
 * player looks for a place. */
static int bare(uint32_t t) { return t == FIRE || (cut_on() && (t == CRATE || t == BOMBS || t == CLOUD || t == QUAKE || t == BOMBER)); }
static void fire_square(uint32_t t, int on) { MEM32(FOOT(t) + 4 * 60) = (uint32_t)on; if (t == FIRE) MEM32(TYPE(FIRE) + 0x382) = !on; }
uint32_t bb_price(uint32_t type, uint32_t at) { return type == FIRE && !g_buying ? 0 : MEM16(at); }
static uint32_t add(uint32_t block, uint32_t n, uint8_t t) {
    if (n >= 60 || memchr(PTR(block + 0x27E), t, n)) return n;
    MEM8(block + 0x27E + n) = t;
    MEM8(block + 0x2BE) = (uint8_t)(n + 1);
    return n + 1;
}
void build_list(uint32_t block) {
    uint32_t n = MEM8(block + 0x2BE);
    if (MEM8(0x4843E8) || MEM32(block + 0x44) != 1 || !n || n > 60) return;
    n = add(block, n, FIRE);
    /* For battles whose setup says so, and when the rest is unlocked; weapons are not simple. */
    if (cut_on() && !quick_all(block)) return;
    for (int i = 0; i < CUTS; i++) if (cut_on() > (i >= ALL) && (i < SIMPLE || i >= ALL || battle_set()->build != B_SIMPLE)) n = add(block, n, k_cut[i].t);
}
void bb_icon(void) {                       /* a tile's picture; the fire has none, so it is shown itself */
    uint32_t what = FIRE_ICON - ARG(2);
    if (what && (what >= CUTS || !k_cut[what].name)) { sub_0042FD90(); return; }
    int x = (int)ARG(0), y = (int)ARG(1);
    dd_grass(x, y, 60, 60);
    dd_tile(x, y, 60, 60, 0);
    uint32_t a[4] = { (uint32_t)x + 30, (uint32_t)y + (what ? k_cut[what].down : 48), what ? k_cut[what].frame : 0, ARG(3) };
    if (what && k_cut[what].t == TOWER) { a[0] += 38; guest(sub_0042FD90, MEM32(k_cut[what].pic), 4, a); guest(sub_0042FD90, MEM32(0x602298), 4, a); }
    else guest(sub_0042FD90, MEM32(what ? k_cut[what].pic : 0x663510), 4, a);
    dd_tile(x, y, 60, 60, 1);
    RET(0, 4);
}

/* ---- what is in the way ---- */

static int in(const uint8_t* list, size_t n, uint8_t t) { return memchr(list, t, n) != NULL; }
#define ANY(list, t) in(list, sizeof list, t)
/* What grows and lies about, anybody's: trees, mushrooms, stumps, logs, rocks, crosses, shrubs. */
static const uint8_t k_wild[] = { 0, 5, 6, 48, 49, 55, 57, 83, 131, 142, 201, 205, 215, 218 };
/* What a village makes and is one square: walls, wheat, apple trees, traps, fences, young trees, gates, the fire. */
static const uint8_t k_small[] = { 29, 36, 61, 78, 79, 93, 94, 122, CRATE, BRIDGE, THUMPER, ARCH, BUSHMAN, 129, 130, 134, FIRE, 169, 170, 219, 220 };
/* The stones, wood and hammer of a building begun belong to it (+0x1C), and go with it. */
static int pile(uint32_t o) { return MEM8(o + 0xD4) >= 114 && MEM8(o + 0xD4) <= 116; }
static uint32_t whole(uint32_t o) { return pile(o) && MEM32(o + 0x1C) ? MEM32(o + 0x1C) : o; }
static int small_of(uint32_t p, uint32_t o) {
    uint8_t t = MEM8((o = whole(o)) + 0xD4);
    if (pile(o)) return !gone(o);          /* left behind */
    return !gone(o) && (ANY(k_wild, t) || (ANY(k_small, t) && MEM8(o + 0xF7) == p));
}
static int covers(uint8_t t, int bx, int by, int x, int y) {
    int u = x - bx + 5, v = y - by + 5;
    return u >= 0 && v >= 0 && u < 11 && v < 11 && MEM32(FOOT(t) + 4 * (v * 11 + u));
}
/* A line of fences drawn over fences is to go on behind them, not to replace them. */
static int in_way(uint32_t p, uint8_t t, uint32_t o) {
    return small_of(p, o) && (pile(whole(o)) || ANY(k_wild, MEM8(whole(o) + 0xD4)) || !KEEP(t) || t == 170);
}

static struct { int on; uint32_t p; uint8_t t; } g_past;
static uint32_t past(uint32_t o, uint32_t x, uint32_t y) {
    while (g_past.on && o && in_way(g_past.p, g_past.t, o)) { uint32_t a[3] = { o, x, y }; o = ask(sub_00433F10, 0x553F90, 3, a); }
    return o;
}
void bb_first_at(void) { uint32_t x = ARG(0), y = ARG(1); sub_00433E20(); g_eax = past(g_eax, x, y); }
void bb_next_at(void) { uint32_t x = ARG(1), y = ARG(2); sub_00433F10(); g_eax = past(g_eax, x, y); }

/* Whether p can build t there once what is small is gone: how much of that there is, or -1. */
/* The game wants all without a door of its own within ten squares of a laid
 * path. Not so a fence, a gate or a field: they go where the marker is. */
/* The game's bolt flew one way however the ballista stood. */
void bb_bolt(uint32_t bolt, uint32_t speed) {
    static const int8_t dx[4] = { 0, -1, 0, 1 }, dy[4] = { 1, 0, -1, 0 };
    int way = MEM8(bolt + 0xE5) >> 6;
    MEM32(bolt + 0x6E) = speed * dx[way]; MEM32(bolt + 0x72) = speed * dy[way];
}
/* The trebuchet takes the order to go somewhere, which the game has for people only. */
int bb_drives(uint32_t o) { return battle_on() && MEM8(o + 0xD4) == 104 && MEM8(o + 0xF4) == 15; }
int bb_far(uint32_t type) { return type == 78 || type == 130 || type == 170 || ((type == 122 || type == ARCH || type == CRATE) && battle_on()); }
/* Beside woods, water and rocks lies ground one walks on but does not build on,
 * so a fence never quite closed and the wolves came round its end. Fences and
 * gates stand wherever one can walk. */
int bb_edge(uint32_t type, uint32_t ground) { return (type == 130 || type == 170 || ((type == 122 || type == ARCH) && battle_on())) && ground & 4; }

/* A bridge goes over water, square by square from the shore; what comes from
 * the sky goes anywhere. The game's rules for these are not asked: 1 yes, 0 no,
 * -1 it is not one of them. */
#define GROUND(x, y) MEM32(0x6A9092u + 8u * MEM8(CELL(x, y)))
static uint32_t bridge_at(int x, int y) {
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == BRIDGE && MEM8(o + 0xD8) == x && MEM8(o + 0xD9) == y && !gone(o)) return o;
    return 0;
}
static int strike(uint32_t t) { return t == BOMBS || t == CLOUD || t == QUAKE; }
static int other_rule(uint32_t t, int x, int y) {
    if (!cut_on() || (t != BRIDGE && !strike(t))) return -1;
    if (x < 2 || y < 2 || x > 189 || y > 189) return 0;
    if (t != BRIDGE) return 1;
    if (!(GROUND(x, y) & 8) || bridge_at(x, y)) return 0;
    for (int i = 0; i < 4; i++) {
        int u = x + (i == 1) - (i == 3), v = y + (i == 0) - (i == 2);
        if (GROUND(u, v) & 4 || bridge_at(u, v)) return 1;
    }
    return 0;
}

static int g_ordered;                      /* in the world, by an order: the player asked, and only their own copy knows what land they have seen */
static int look(uint32_t p, uint8_t t, int x, int y) {
    static uint32_t held[121];
    uint32_t a[4] = { p, t, (uint32_t)x, (uint32_t)y }, was = LOCAL;
    int n = 0, h = 0, other = other_rule(t, x, y);
    if (other >= 0) return other - 1;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
        int ox = MEM8(o + 0xD8), oy = MEM8(o + 0xD9);
        if (!covers(t, x, y, ox, oy) || !in_way(p, t, o)) continue;
        n += whole(o) == o;
        if (MEM32(CELL(ox, oy) + 8) & 0x200000 && h < 121) { held[h++] = CELL(ox, oy) + 8; MEM32(CELL(ox, oy) + 8) &= ~0x200000u; }
    }
    g_past.on = 1; g_past.p = p; g_past.t = t;
    LOCAL = (uint8_t)(g_ordered ? 4 : p);
    int can = ask(sub_004033F0, 0, 4, a) != 0;
    guest(sub_00403950, 0, 4, a);          /* its outline */
    LOCAL = (uint8_t)was;
    g_past.on = 0;
    while (h--) MEM32(held[h]) |= 0x200000;
    return can ? n : -1;
}
static int look_at(uint32_t p, uint8_t t, int x, int y) {
    int n;
    if (bare(t)) fire_square(t, 1);
    n = look(p, t, x, y);
    if (bare(t)) fire_square(t, 0);
    return n;
}
/* The game's own two calls, with a square for those without. */
void bb_mark(void) {
    uint32_t t = MEM8(g_esp + 8), x = MEM8(g_esp + 12), y = MEM8(g_esp + 16);
    int f = bare(t), other = other_rule(t, (int)x, (int)y);
    if (f) fire_square(t, 1);
    sub_004033F0();
    if (f) fire_square(t, 0);
    if (other < 0) return;
    g_eax = (uint32_t)other;
    if (other) MEM32(CELL(x, y) + 8) &= ~0x100u; else if (x < 192 && y < 192) { MEM32(CELL(x, y) + 8) |= 0x100; WHY = 1; }
}
void bb_unmark(void) { uint32_t t = MEM8(g_esp + 8); int f = bare(t); if (f) fire_square(t, 1); sub_00403950(); if (f) fire_square(t, 0); }
static void outline(void) {                /* what is marked red under the pointer, anew */
    uint32_t a[4] = { LOCAL, PLACING, MEM32(0x4846D0), MEM32(0x4846D4) };
    if (!PLACING) return;
    guest(bb_unmark, 0, 4, a);
    guest(bb_mark, 0, 4, a);
}

/* ---- the world's side ---- */

static void pay(uint32_t p, int gold) { uint32_t a[2] = { p, (uint32_t)-gold }; guest(sub_0041AEF0, 0x554FB8, 2, a); }
static void bridge_off(int x, int y) { uint32_t a[2] = { (uint32_t)x, (uint32_t)y }; MEM8(CELL(x, y) + 1) = 0; guest(sub_00418360, 0, 2, a); }
static void take(uint32_t o) {
    o = whole(o);
    if (gone(o)) return;
    if (MEM8(o + 0xD4) == BRIDGE && battle_on()) bridge_off(MEM8(o + 0xD8), MEM8(o + 0xD9));
    if (MEM8(TYPE(MEM8(o + 0xD4)) + 0x84)) for (uint32_t q = MEM32(0x554F98); q; q = MEM32(q + 4)) if (pile(q) && MEM32(q + 0x1C) == o && !gone(q)) guest(sub_004342C0, 0x553F90, 1, &q);
    guest(sub_004342C0, 0x553F90, 1, &o);
}
static void flush(void) { guest(sub_004347E0, 0x553F90, 0, NULL); }      /* at once, or it would clear the marks of what is built there */

static int build_do(uint32_t p, uint8_t t, int x, int y, uint32_t z) {
    g_ordered = 1;
    int n = look_at(p, t, x, y);
    g_ordered = 0;
    if (n < 0 || GOLD(p) < (int)COST(t) + n * PRICE) return 0;
    if (n) {
        for (uint32_t o = MEM32(0x554F98), next; o; o = next) {
            next = MEM32(o + 4);
            if (covers(t, x, y, MEM8(o + 0xD8), MEM8(o + 0xD9)) && in_way(p, t, o)) take(o);
        }
        flush();
        pay(p, n * PRICE);
    }
    uint32_t a[5] = { p, t, (uint32_t)x, (uint32_t)y, z };
    if (t == FIRE) {
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (!gone(o) && MEM8(o + 0xD4) == FIRE && MEM8(o + 0xD8) == x && MEM8(o + 0xD9) == y) return 0;
    }
    g_buying = 1;
    guest(sub_0042E4E0, 0, 5, a);
    g_buying = 0;
    if (t == BRIDGE && cut_on()) { uint32_t b[2] = { (uint32_t)x, (uint32_t)y }; guest(sub_004176A0, 0, 2, b); }      /* one walks on it as on a path */
    return 1;
}
/* The small thing of p's or nobody's on this square, or 0. */
static uint32_t small_at(uint32_t p, int x, int y) {
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD8) == x && MEM8(o + 0xD9) == y && small_of(p, o)) return o;
    return 0;
}
/* A path that was laid. Whose it is nobody knows, so not one near another's building. */
static int path_at(uint32_t p, int x, int y) {
    if (GROUND(x, y) & 8 || !MEM8(CELL(x, y) + 1) || MEM32(CELL(x, y) + 8) & 0x200000) return 0;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4))
        if (BIG(MEM8(o + 0xD4))) {
            int dx = MEM8(o + 0xD8) - x, dy = MEM8(o + 0xD9) - y;
            if (MEM8(o + 0xF7) != p && dx > -14 && dx < 14 && dy > -14 && dy < 14) return 0;
            if (covers(MEM8(o + 0xD4), MEM8(o + 0xD8), MEM8(o + 0xD9), x, y)) return 0;
        }
    return 1;
}
static void clear_do(uint32_t p, int x, int y) {
    uint32_t o = small_at(p, x, y);
    if (GOLD(p) < PRICE) return;
    if (o) { take(o); flush(); }
    else if (path_at(p, x, y)) { uint32_t a[2] = { (uint32_t)x, (uint32_t)y }; MEM8(CELL(x, y) + 1) = 0; guest(sub_00418360, 0, 2, a); }
    else return;
    pay(p, PRICE);
}
/* Of p's own: a building, finished or not, or what is small. Not the flag, which is the village. */
static int structure(uint32_t o) {
    uint8_t t = MEM8(o + 0xD4);
    return t != 98 && (BIG(t) || MEM8(TYPE(t) + 0x84) || ANY(k_small, t) || t == 70 || t == TOWER);
}
static int person(uint32_t o) { uint8_t t = MEM8(o + 0xD4); return t == 103 || t == 104 || t == 96 || t == 110 || t == 111; }
static void remove_do(uint32_t p, uint32_t o) {
    if (gone(o) || MEM8(o + 0xF7) != p) return;
    if (structure(o)) {
        uint32_t t = TYPE(MEM8(o + 0xD4)), door[2] = { (uint8_t)(MEM8(o + 0xD8) + MEM8(t + 0x36E)), (uint8_t)(MEM8(o + 0xD9) + MEM8(t + 0x372)) };
        int way = BIG(MEM8(o + 0xD4)) && MEM32(t + 0x382);
        if (MEM8(o + 0xD4) == BALLISTA && MEM32(o + 0x10) && MEM32(MEM32(o + 0x10) + 0x18) == o) take(MEM32(o + 0x10));
        take(o);
        if (way) guest(sub_0041AB80, 0, 2, door);      /* the path from its door, as when one falls down */
    }
    else if (person(o)) {
        uint32_t a[2] = { 20000, 0 };      /* the game's way to die, with all that follows */
        MEM32(o + 0x9C) &= ~0x40800000u;
        MEM8(o + 0x11B) = 0x70;            /* neither tough nor frail */
        guest(sub_004508A0, o, 2, a);
        if (!gone(o) && (int16_t)MEM16(o + 0xA0) > 0) take(o);
    }
}
static void remove_all(uint32_t p, uint32_t id) {
    if (id < 5000) { remove_do(p, obj(id)); flush(); return; }
    uint32_t who[32], b = BLOCK(p);
    int n = MEM8(b + 0x451) > 32 ? 32 : MEM8(b + 0x451);
    memcpy(who, PTR(b + 0x452), sizeof who);
    for (int i = 0; i < n; i++) if (who[i] < 5000) remove_do(p, obj(who[i]));
    flush();
}
/* The ballista is worked by hand, as it was meant to be: it turns a quarter, or
 * shoots what its bolt then meets, and a villager comes to load it again. */
static void bolt_do(uint32_t p, uint32_t o, int shoot) {
    if (gone(o) || MEM8(o + 0xD4) != BALLISTA || MEM8(o + 0xF7) != p) return;
    uint32_t bolt = MEM32(o + 0x10);
    if (shoot) { if (bolt && !MEM8(o + 0xF2)) MEM8(o + 0xF2) = 0x15; return; }
    MEM8(o + 0xE5) += 0x40;
    if (bolt) MEM8(bolt + 0xE5) = MEM8(o + 0xE5);
    guest(sub_00437EE0, o, 0, NULL);
}
/* ---- what was left unfinished ----
 * All of this is in the world: the same on every computer. */
static uint32_t dice(uint32_t n) { return ask(sub_0046BE20, 0, 0, NULL) % n; }
static void hurt(uint32_t o, uint32_t damage) { uint32_t a[2] = { damage, 0 }; guest(sub_004508A0, o, 2, a); }
static void state(uint32_t o, uint32_t s) { guest(sub_00454ED0, o, 1, &s); }
static void at_place(uint32_t o, uint32_t which) { uint32_t s = MEM32(which); guest(sub_00453AB0, o, 1, &s); }
static int away(uint32_t a, uint32_t b) { int dx = abs(MEM8(a + 0xD8) - MEM8(b + 0xD8)), dy = abs(MEM8(a + 0xD9) - MEM8(b + 0xD9)); return dx > dy ? dx : dy; }
static int being(uint32_t o) { return (MEM8(o + 0xD4) == 103 || MEM8(o + 0xD4) == 104) && (int16_t)MEM16(o + 0xA0) > 0; }
static int foe(uint32_t a, uint32_t b) { return !gone(b) && battle_team(MEM8(a + 0xF7)) != battle_team(MEM8(b + 0xF7)); }
static int house(uint32_t o) { return structure(o) && MEM8(o + 0xF7) < 4; }
static uint32_t nearest(uint32_t o, int far_, int houses) {
    uint32_t best = 0;
    for (uint32_t q = MEM32(0x554F98); q; q = MEM32(q + 4)) {
        if (q == o || !foe(o, q) || !(being(q) || (houses && house(q)))) continue;
        int d = away(o, q) - (houses && BIG(MEM8(q + 0xD4)) ? 1 : 0);
        if (d <= far_) far_ = d - 1, best = q;
    }
    return best;
}
static void around(uint32_t o, int far_, uint32_t people, uint32_t houses, int all) {
    for (uint32_t q = MEM32(0x554F98); q; q = MEM32(q + 4)) {
        if (q == o || gone(q) || away(o, q) > far_ || (!all && !foe(o, q))) continue;
        if (being(q)) hurt(q, people); else if (house(q)) hurt(q, houses);
    }
}
/* One of a quake's dozen shocks: together they kill nearly all near its middle,
 * few at its edge, and leave the buildings in ruins or close to it. */
static void quake(uint32_t o) {
    for (uint32_t q = MEM32(0x554F98); q; q = MEM32(q + 4)) {
        uint32_t d = (uint32_t)away(o, q);
        if (q == o || gone(q) || d > 7) continue;
        if (being(q)) hurt(q, 16 - 2 * d + dice(4)); else if (house(q)) hurt(q, 50 - 5 * d + dice(20));
    }
}
static void boom(uint32_t o) {
    uint32_t a[5] = { MEM8(o + 0xF7), 7, MEM32(o + 0x62), MEM32(o + 0x66), MEM32(o + 0x6A) };
    guest(sub_00433BA0, 0x553F90, 5, a);
    at_place(o, 0x484330);
    around(o, 2, 250, 250, 1);
    MEM32(0x4846B4) = 10;
}
/* --build for several copies at once: 3000 + type for the first village, 4000 + for the
 * second, and the battle's tick for the time, so that all do it in the same step. */
static void test_step(uint32_t ticks) {
    static const char* all;                /* test_build goes on along its own */
    int t, x, y; uint32_t at, kind = 2;
    if (!all) all = g_test_build;
    for (const char* s = all; s && sscanf(s, "%d,%d,%d@%u", &t, &x, &y, &at) == 4; s = strchr(s, '/') ? strchr(s, '/') + 1 : NULL) {
        if (t < 3000 || t >= 5000 || at != ticks) continue;
        uint32_t a[5] = { (uint32_t)t / 1000 - 3, (uint32_t)t % 1000, (uint32_t)x << 16 | 0x8000, (uint32_t)y << 16 | 0x8000, (uint32_t)MEM8(CELL(x, y) + 5) << 16 }, o = ask(sub_00433BA0, 0x553F90, 5, a);
        if (a[1] == 103) guest(sub_00437F30, o, 1, &kind);
        if (g_net_log) fprintf(stderr, "[test] tick %u: %d at %d,%d\n", ticks, t, x, y);
    }
}
void build_step(uint32_t ticks) {
    test_step(ticks);
    if (!cut_on()) return;
    for (uint32_t o = MEM32(0x554F98), next; o; o = next) {
        uint32_t t = MEM8(o + 0xD4), q, k = ticks + id_of(o);
        next = MEM32(o + 4);
        if (gone(o) || (t != BOMBS && t != QUAKE && t != TOWER && t != THUMPER && t != BUSHMAN && (t != 103 || MEM8(o + 0xF4) != 17))) continue;
        if (t == BOMBS) take(o);           /* its bombs are on their way; it stayed for good */
        else if (t == QUAKE) {             /* never ended, and hurt nobody */
            if (++MEM8(o + 0xF5) % 12 == 0) quake(o);
            if (MEM8(o + 0xF5) >= 144) { MEM32(0x4846B4) = 0; take(o); }
        }
        else if (t == TOWER) {             /* turns and shoots by itself, but nobody told it at whom */
            if (k % 6 == 0 && !MEM8(o + 0xF5) && !MEM8(o + 0xF2) && (q = nearest(o, 9, 0)) != 0) { MEM8(o + 0xE3) = MEM8(q + 0xD8); MEM8(o + 0xE4) = MEM8(q + 0xD9); }
        }
        else if (t == THUMPER) {           /* only moved */
            if (k % 48 == 0 && nearest(o, 4, 1)) { around(o, 4, 30, 30, 0); at_place(o, 0x484330); MEM32(0x4846B4) = 4; }
        }
        else if (t == BUSHMAN) {           /* could walk and eat, but had nowhere to go */
            if (!MEM32(o + 0x8A)) MEM32(o + 0x8A) = 0x900;
            if (k % 24 || MEM8(o + 0xF2) == 0x30 || MEM8(o + 0xF2) == 0x31) continue;
            int idle = MEM8(o + 0xF1) >= MEM8(o + 0xF0);
            q = nearest(o, 14, 0);
            if (q && away(o, q) < 2 && MEM8(q + 0xD4) == 103) {      /* as when it walks into somebody (0x448F22) */
                state(o, 0x31);
                MEM8(o + 0xF4) = MEM8(q + 0xF4); MEM8(o + 0xF9) = 0;
                at_place(o, 0x484318);
                take(q);
                continue;
            }
            if (q || (idle && !dice(8))) {
                uint32_t a[2] = { q ? MEM8(q + 0xD8) : MEM8(o + 0xD8) + dice(9) - 4, q ? MEM8(q + 0xD9) : MEM8(o + 0xD9) + dice(9) - 4 };
                if (a[0] - 1 < 190 && a[1] - 1 < 190) { guest(sub_0043FB50, o, 2, a); if (!MEM8(o + 0xF2)) state(o, 0x2D); }
            }
            else if (idle && MEM8(o + 0xF2) == 0x2E) state(o, 0x2F);
        }
        else if ((q = nearest(o, 1, 1)) != 0) { boom(o); if (!gone(o)) hurt(o, 20000); }
    }
}
/* The tower's arrow fell short: now it comes down where it was aimed at. */
void bb_tower_shot(uint32_t tower, uint32_t arrow) {
    enum { FLIGHT = 12 };
    if (!battle_on()) return;
    for (int i = 0; i < 2; i++) {
        int v = (int)((MEM8(tower + 0xE3 + i) << 16 | 0x8000) - MEM32(arrow + 0x62 + 4 * i)) / FLIGHT;
        MEM32(arrow + 0x7A + 4 * i) = MEM32(arrow + 0x6E + 4 * i) = (uint32_t)v;
    }
}
/* The tree does not eat its own (0x448F22, 0x4490DF). */
int bb_spares(uint32_t tree, uint32_t who) { return battle_on() && !foe(tree, who); }
/* A bridge falls: the water is still there (0x451346). */
void bb_bridge_down(void) {
    if (!battle_on()) { sub_00421A80(); return; }
    bridge_off((int)MEM8(g_esp + 4), (int)MEM8(g_esp + 8));
    RET(0, 4);
}
/* m as the game's orders are: +4 the player, from +5 on what it is about. */
int build_order_ok(const uint8_t* m) {
    uint32_t id;
    switch (m[0]) {
    case ORDER_BUILD: return m[5] < 232 && COST(m[5]) && m[6] < 192 && m[7] < 192;
    case ORDER_CLEAR: return m[5] < 192 && m[6] < 192;
    case ORDER_BOLT: memcpy(&id, m + 6, 4); return id < 5000 && m[5] < 2;
    case ORDER_REMOVE: memcpy(&id, m + 6, 4); return id < 5000 || id == 0xFFFFFFFFu;
    }
    return 0;
}
void build_order(const uint8_t* m) {
    uint32_t id;
    if (!build_order_ok(m) || m[4] > 3) return;
    if (m[0] == ORDER_BUILD) build_do(m[4], m[5], m[6], m[7], m[8]);
    else if (m[0] == ORDER_CLEAR) clear_do(m[4], m[5], m[6]);
    else if (m[0] == ORDER_BOLT) { memcpy(&id, m + 6, 4); bolt_do(m[4], obj(id), m[5]); }
    else { memcpy(&id, m + 6, 4); remove_all(m[4], id); }
    if (g_net_log) fprintf(stderr, "[build] %u of %u: %u %u %u, gold %d\n", m[0], m[4], m[5], m[6], m[7], GOLD(m[4]));
}
static void post(uint8_t kind, uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
    uint8_t m[16] = { kind, 0, 12, 0, LOCAL, a, b, c, d };
    if (net_live) net_post(m); else build_order(m);
}

/* ---- the player's side ---- */

static int g_left;                         /* the button is down */
static uint8_t g_hold;                     /* and building this */
static int g_extra, g_hx, g_hy;            /* extra: 119, put back for as long as the button is held */
static int g_clear;

void build_button(const MSG* m) {
    if (m->message == WM_LBUTTONDOWN) g_left = 1;
    else if (m->message == WM_LBUTTONUP || (m->message == WM_MOUSEMOVE && !(m->wParam & MK_LBUTTON))) g_left = 0;
}
/* A press on the map with something to build (0x405ACA). */
void bb_can_build(void) {
    uint32_t p = ARG(0) & 0xFF, x = ARG(2) & 0xFF, y = ARG(3) & 0xFF;
    uint8_t t = (uint8_t)ARG(1);
    g_clear = 0;
    bb_mark();
    if (g_net_log) fprintf(stderr, "[can] %u at %u,%u: %u, why %u\n", t, x, y, g_eax, WHY);
    if (MEM8(0x4843E8)) return;
    if (KEEP(t) || t == 119) { g_hold = t; g_hx = (int)x; g_hy = (int)y; g_extra = 0; }
    if (strike(t) && other_rule(t, (int)x, (int)y) == 1 && !(MEM32(CELL(x, y) + 8) & 0x1800)) { g_eax = 0; WHY = 9; strcpy((char*)PTR(LINE), "Nobody has seen that land yet"); return; }
    if (g_eax || GOLD(p) < (int)COST(t)) return;
    if (other_rule(t, (int)x, (int)y) == 0) { WHY = 9; strcpy((char*)PTR(LINE), t == BRIDGE ? "A bridge goes over water, from the shore on" : "Too near the edge of the land"); return; }
    uint32_t why = WHY;
    int n = look_at(p, t, (int)x, (int)y);
    if (n < 0) { WHY = why; return; }
    if (GOLD(p) < (int)COST(t) + n * PRICE) { WHY = 9; sprintf((char*)PTR(LINE), "Clearing this costs %d more", n * PRICE); return; }
    g_clear = n;
    g_eax = 1;
}
/* And now it is built (0x405C02). */
void bb_build(void) {
    if (MEM8(0x4843E8)) { sub_0042E4E0(); return; }
    post(ORDER_BUILD, (uint8_t)ARG(1), (uint8_t)ARG(2), (uint8_t)ARG(3), (uint8_t)ARG(4));
    if (g_clear) { char s[60]; sprintf(s, "Cleared for %d gold", g_clear * PRICE); line(s); }
    g_clear = 0;
    RET(0, 0);
}
static int hold_at(int x, int y) {         /* 0: out of money */
    uint32_t p = LOCAL;
    int n = look_at(p, g_hold, x, y);
    if (n < 0) return 1;
    if (GOLD(p) < (int)COST(g_hold) + n * PRICE) { sound(0x4842E0); line(MEM32(0x603934) ? (const char*)PTR(MEM32(0x603934)) : ""); return 0; }
    post(ORDER_BUILD, g_hold, (uint8_t)x, (uint8_t)y, (uint8_t)(MEM8(CELL(x, y) + 5) * 2));
    sound(0x4842D4);
    return 1;
}
static void hold_tick(int mx, int my) {
    if (!g_hold) return;
    if (!g_left || MEM32(G_MODE) != 2 || MEM32(0x48443C) || (PLACING && PLACING != g_hold) || MEM8(0x5E4740)) {
        if (g_extra && PLACING == g_hold) PLACING = 0;
        g_hold = 0; g_extra = 0;
        return;
    }
    if (!PLACING) {
        if (g_hold != 119) { g_hold = 0; return; }
        PLACING = 119; g_extra = 1;
    }
    int x = (int)MEM32(0x4846D0), y = (int)MEM32(0x4846D4);
    if (dd_over(mx, my) || (x == g_hx && y == g_hy)) return;
    if (g_hold == 119) { g_hx = x; g_hy = y; hold_at(x, y); return; }
    for (int i = 0; i < 64 && (x != g_hx || y != g_hy); i++) {      /* square by square, for the pointer jumps and a fence is not to have holes */
        int dx = x - g_hx, dy = y - g_hy;
        if (abs(dx) >= abs(dy)) g_hx += dx > 0 ? 1 : -1; else g_hy += dy > 0 ? 1 : -1;
        if (!hold_at(g_hx, g_hy)) { g_hold = 0; break; }
    }
    outline();
}
/* The right button let go with something to build at the pointer: 1, there was
 * something small there, and it goes on. */
static uint8_t g_kept;
int build_right(int mx, int my) {
    int x = (int)MEM32(0x4846D0), y = (int)MEM32(0x4846D4);
    uint32_t p = LOCAL;
    g_kept = 0;
    if (!PLACING || MEM8(0x4843E8) || MEM32(0x48443C) || dd_over(mx, my) || (!small_at(p, x, y) && !path_at(p, x, y))) return 0;
    g_kept = PLACING;
    if (GOLD(p) < PRICE) { sound(0x4842E0); line(MEM32(0x603934) ? (const char*)PTR(MEM32(0x603934)) : ""); return 1; }
    post(ORDER_CLEAR, (uint8_t)x, (uint8_t)y, 0, 0);
    sound(0x4842F8);
    outline();
    return 1;
}
uint32_t bb_kept(void) { uint8_t k = g_kept; g_kept = 0; return k; }

static uint32_t g_picked = 5000;
int build_ballista(void) {
    int x = (int)MEM32(0x4846D0), y = (int)MEM32(0x4846D4), shoot = MEM32(0x484738) || GetKeyState(VK_CONTROL) < 0;
    if (!battle_on() || MEM32(G_MODE) != 2 || PLACING || MEM8(0x4843E8) || MEM32(0x48443C)) return 0;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
        int dx = MEM8(o + 0xD8) - x;
        if (MEM8(o + 0xD4) != BALLISTA || MEM8(o + 0xF7) != LOCAL || gone(o) || dx != MEM8(o + 0xD9) - y || dx < 0 || dx > 1) continue;
        uint8_t m[16] = { ORDER_BOLT, 0, 12, 0, LOCAL, (uint8_t)shoot };
        uint32_t id = id_of(o);
        int empty = MEM8(o + 0xF2) != 0;
        memcpy(m + 6, &id, 4);
        if (net_live) net_post(m); else build_order(m);
        g_picked = id;
        if (shoot && empty) line("Not loaded: a villager is needed");
        else if (!shoot) line("Ballista: click turns it, Ctrl and click shoots, Delete removes it");
        return 1;
    }
    return 0;
}
/* Delete: whoever is chosen, or else the building whose card is open, or else
 * the fence or whatever else has no card that was clicked last. */
void build_pick(uint32_t o) {
    if (g_net_log) fprintf(stderr, "[pick] %u at %u,%u, %u chosen, card %u\n", o ? MEM8(o + 0xD4) : 999, o ? MEM8(o + 0xD8) : 0, o ? MEM8(o + 0xD9) : 0, MEM8(BLOCK(LOCAL) + 0x451), MEM32(0x640CE8));
    g_picked = 5000;
    if (!o) { o = MEM32(0x484488); if (o) o = whole(o); }
    if (!o || gone(o) || !structure(o)) { o = small_at(LOCAL, (int)MEM32(0x4846D0), (int)MEM32(0x4846D4)); if (o) o = whole(o); }
    if (!o) for (o = MEM32(0x554F98); o; o = MEM32(o + 4))       /* the stone tower: the game does not know it can be clicked */
        if (MEM8(o + 0xD4) == TOWER && MEM8(o + 0xF7) == LOCAL && !gone(o) && covers(TOWER, MEM8(o + 0xD8), MEM8(o + 0xD9), (int)MEM32(0x4846D0), (int)MEM32(0x4846D4))) break;
    if (!o || gone(o) || MEM8(o + 0xF7) != LOCAL || !structure(o)) return;
    g_picked = id_of(o);
    if (!MEM32(TYPE(MEM8(o + 0xD4)) + 0x62)) { char s[80]; _snprintf(s, 79, "%.40s: press Delete to remove it", (const char*)PTR(TYPE(MEM8(o + 0xD4)))); s[79] = 0; if (s[0] >= 'a' && s[0] <= 'z') s[0] -= 32; line(s); }
}
void build_delete(void) {
    uint32_t b = BLOCK(LOCAL), p = LOCAL, id = 5000, zero = 0, card = MEM32(0x4847A4);
    int n = MEM8(b + 0x451) > 32 ? 32 : MEM8(b + 0x451), any = 0;
    for (int i = 0; i < n; i++) { uint32_t w = MEM32(b + 0x452 + 4 * i); if (w < 5000 && !gone(obj(w)) && MEM8(obj(w) + 0xF7) == p) any = 1; }
    if (any) id = 0xFFFFFFFFu;
    else if (MEM32(0x640CE8) && card && !gone(card) && MEM8(card + 0xF7) == p && structure(card)) id = id_of(card);
    else if (g_picked < 5000 && !gone(obj(g_picked)) && MEM8(obj(g_picked) + 0xF7) == p && structure(obj(g_picked))) id = g_picked;
    g_picked = 5000;
    if (id == 5000) { sound(0x4842E0); line("Choose someone or something first"); return; }
    if (MEM32(0x640CE8)) { MEM32(0x4847A4) = 0; guest(sub_0041C490, 0x640CE8, 1, &zero); }
    uint8_t m[16] = { ORDER_REMOVE, 0, 12, 0, LOCAL };
    memcpy(m + 6, &id, 4);
    if (net_live) net_post(m); else build_order(m);
    sound(0x4842F8);
}
const char* g_test_build;
static void test_build(void) {
    static DWORD begun;
    int t, x, y, ms;
    if (!g_test_build || MEM32(G_MODE) != 2) return;
    if (!begun) begun = GetTickCount();
    while (sscanf(g_test_build, "%d,%d,%d@%d", &t, &x, &y, &ms) == 4 && (int)(GetTickCount() - begun) >= ms) {
        if (t >= 3000 && t < 5000) ;       /* test_step */
        else if (t >= 9000) {                   /* whoever of the first village is nearest goes t - 9000 squares west */
            uint32_t who = 0;
            for (uint32_t o = MEM32(0x554F98), d = 999; o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 103 && !MEM8(o + 0xF7) && !gone(o)) { uint32_t e = (uint32_t)(abs(MEM8(o + 0xD8) - x) + abs(MEM8(o + 0xD9) - y)); if (e < d) d = e, who = o; }
            uint32_t a[3] = { (uint32_t)(x - t + 9000), (uint32_t)y, 0 };
            if (who) guest(sub_0043FAE0, who, 3, a);
        }
        else if (t >= 1000) {                   /* just put there, whatever the rules: 1000 for the first village's, 2000 the second's */
            uint32_t a[5] = { (uint32_t)t / 1000 - 1, (uint32_t)t % 1000, (uint32_t)x << 16 | 0x8000, (uint32_t)y << 16 | 0x8000, (uint32_t)MEM8(CELL(x, y) + 5) << 16 }, o = ask(sub_00433BA0, 0x553F90, 5, a), kind = 2;
            if (a[1] == 103) guest(sub_00437F30, o, 1, &kind);
        }
        else {
        int room = look_at(LOCAL, (uint8_t)t, x, y);
        fprintf(stderr, "[test] build %d at %d,%d: room %d, why %u\n", t, x, y, room, WHY);
        post(ORDER_BUILD, (uint8_t)t, (uint8_t)x, (uint8_t)y, (uint8_t)(MEM8(CELL(x, y) + 5) * 2));
        }
        g_test_build = strchr(g_test_build, '/');
        if (!g_test_build++) { g_test_build = NULL; return; }
    }
}
void build_tick(int mx, int my) {
    test_build();
    if (MEM32(G_MODE) == 2) { build_fire(); build_list(BLOCK(LOCAL)); }      /* a state from before has the list without it */
    hold_tick(mx, my);
}
