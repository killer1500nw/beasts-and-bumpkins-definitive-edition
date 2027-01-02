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
#include "walk.h"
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
#define FEE(p)    (int)bb_cost(PRICE, p)  /* half in an easy story, as the rest */
#define ASKS(p,t) (int)bb_cost(COST(t), p)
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
#define BARRACKS  76                      /* only in the bar: what stands there is a footmans guild with a mark */
#define GUILD     207
#define GUILD_SITE 208
#define ARCH      82
#define BOMBER    91
#define BUSHMAN   92
#define BREEDER   33
#define WORM      84
/* The makers' cabin, a building nobody could build. The pub and the castle,
 * of which only the pictures were left, stand on its ground: same type, another mark. */
#define LODGE     136
#define CABIN     137                     /* its site, and its tile in the bar */
#define PUB       133                     /* only in the bar, as the barracks */
#define CASTLE    135
extern int g_net_log;                     /* --net-log */

#define MARK(o)   MEM8((o) + 0x132)       /* a byte the game never uses; cleared when something is made */
#define SPRAY(o)  MEM8((o) + 0x133)
#define PREY(o)   MEM16((o) + 0x134)      /* of a villager: the animal to be killed, its number and 1 */
#define MEAT(o)   MEM16((o) + 0x134)      /* of a village's flag: portions left */
#define TRIED(o)  MEM8((o) + 0x136)
enum { MARKED = 0x5A, GUNNER, M_CABIN, M_PUB, M_CASTLE };
enum { FOOTMAN = 7, FLAME_FEE = 1000, FLAME_HP = 800, BLOW = 20, GUN_FEE = 500, GUN_HP = 400, GUN_FAR = 7, GUN_LOAD = 16, SHOT_SOUND = 0x48438C, BLOW_SOUND = 0x484390 };      /* as flames burn and the wizard's fireball flies */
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
enum { SIMPLE = 6, ALL = 11, PUB_TILE = 1 };
static const struct { uint8_t t; const char* name; uint32_t pic; uint8_t frame, down; } k_cut[] = {
    { WALL, NULL, 0, 0, 0 }, { ARCH, "stone arch", 0x5CF3E8, 0, 48 }, { BRIDGE, "bridge", 0x5D1554, 0, 48 },
    { CABIN, "cabin", 0x6A9944, 0, 50 }, { PUB, "pub", PUB_TILE, 0, 50 }, { CASTLE, "castle", 0x604674, 0, 50 },
    { TOWER, "stone tower", 0x5E4744, 0, 44 }, { THUMPER, "thumper", 0x63F05C, 0, 40 },
    { TREBUCHET, "trebuchet", 0x5C77B0, 0, 40 }, { ITS_SITE, "ballista", 0x604648, 0, 40 },
    { BARRACKS, "barracks", 0x5FE3F8, 0, 50 },
    { BREEDER, "worm egg", 0x5C9550, 0, 42 }, { BUSHMAN, "walking tree", 0x63F0C0, 0, 50 }, { BOMBER, "bomber", 0x600150, 0, 48 },
    { CRATE, "plague crate", 0x6AD1EC, 0, 44 },     /* its green gas makes everybody near it ill, whatever the battle's illness */
    { CLOUD, "cloud of fire", 0x6634D0, 0, 48 }, { BOMBS, "fire bombing", 0x5F6E18, 0, 40 }, { QUAKE, "earthquake", 0x6AFB30, 0, 40 } };
enum { CUTS = sizeof k_cut / sizeof k_cut[0] };
static int cut_on(void) { return battle_on() ? battle_set()->cut : 0; }
static void pic_load(void);
static void shaded(void);
static uint32_t pub_pic(void);
/* What stands under another's type: its tile, the site and the house it is, and the mark that tells them apart. */
static const struct { uint8_t bar, site, house, mark; uint16_t cost, hp; } k_guise[] = {
    { BARRACKS, GUILD_SITE, GUILD, MARKED, 4000, 0 }, { CABIN, CABIN, LODGE, M_CABIN, 500, 400 },
    { PUB, CABIN, LODGE, M_PUB, 1500, 700 }, { CASTLE, CABIN, LODGE, M_CASTLE, 5000, 3000 } };
enum { GUISES = sizeof k_guise / sizeof k_guise[0] };
static int guise_of(uint32_t o) {
    for (int i = 0; i < GUISES; i++) if (MARK(o) == k_guise[i].mark && (MEM8(o + 0xD4) == k_guise[i].site || MEM8(o + 0xD4) == k_guise[i].house)) return i;
    return -1;
}
static int lodge(uint32_t o, int mark) { return MEM8(o + 0xD4) == LODGE && MARK(o) == mark; }
static void dress(uint32_t o, int i) {
    MARK(o) = k_guise[i].mark;
    if (k_guise[i].hp) MEM16(o + 0xA0) = MEM16(o + 0xA2) = MEM16(o + 0xA4) = k_guise[i].hp;
}
void build_fire(void) {
    if (MEM32(G_MODE) != 2) return;
    if (MEM32(0x5D1554)) MEM32(MEM32(0x5D1554) + 0x58) = battle_on() ? 37 : 15;      /* the bridge lies under who walks on it, not beside them */
    pic_load();                            /* here, where every copy of a battle does it alike */
    COST(FIRE) = 150;
    MEM8(TYPE(FIRE) + 0x38C) = FIRE_ICON;
    MEM8(TYPE(FIRE) + 0x38D) = 1;
    if (!battle_on()) {
        for (int i = 0; i < GUISES; i++) if (COST(k_guise[i].bar) == k_guise[i].cost) { COST(k_guise[i].bar) = 0; if (k_guise[i].bar != k_guise[i].site) MEM8(TYPE(k_guise[i].bar) + 0x84) = 0; }
        return;
    }
    for (int i = 0; i < GUISES; i++) {
        if (k_guise[i].bar != k_guise[i].site) memcpy(PTR(TYPE(k_guise[i].bar)), PTR(TYPE(k_guise[i].site)), 914);
        COST(k_guise[i].bar) = k_guise[i].cost;
    }
    COST(BREEDER) = 1500;
    MEM8(TYPE(BREEDER) + 0x38D) = MEM8(TYPE(THUMPER) + 0x38D);
    for (int i = 0; i < CUTS; i++) if (k_cut[i].name) { strcpy((char*)PTR(TYPE(k_cut[i].t)), k_cut[i].name); MEM8(TYPE(k_cut[i].t) + 0x38C) = (uint8_t)(FIRE_ICON - i); }
    strcpy((char*)PTR(TYPE(BALLISTA)), "ballista");
    shaded();
    KEEP(BRIDGE) = cut_on() != 0;
    if (cut_on() && MEM32(0x6024C4)) MEM32(MEM32(0x6024C4) + 0x5C) = 1;      /* the walking tree's eyes: the game never draws a picture without see-through parts */
}
/* The night falls on a picture that says so (+0x64). Those of what was left out
 * never did, and shone in the dark. */
static const uint32_t k_shade[] = { 0x604674, 0x5FE3F8, 0x63F05C, 0x604648, 0x5E4744, 0x602298, 0x6634C8, 0x553E84, 0x5C9508, 0x5C9550, 0x662C64, 0x5F918C, 0x5D1554, 0x63F0C0, 0x600150, 0x6AD1EC, 0x5ECF34 };
enum { SHADES = sizeof k_shade / sizeof *k_shade };
static void shaded(void) { if (cut_on()) for (int i = 0; i < SHADES; i++) if (MEM32(k_shade[i])) MEM32(MEM32(k_shade[i]) + 0x64) = 1; }
/* Some have no square of their own, like the fire: they get one while the
 * player looks for a place. */
static int bare(uint32_t t) { return t == FIRE || (cut_on() && (t == CRATE || t == BOMBS || t == CLOUD || t == QUAKE || t == BOMBER || t == BREEDER)); }
static void fire_square(uint32_t t, int on) { MEM32(FOOT(t) + 4 * 60) = (uint32_t)on; if (t == FIRE) MEM32(TYPE(FIRE) + 0x382) = !on; }
uint32_t bb_price(uint32_t type, uint32_t at) { return type == FIRE && !g_buying ? 0 : MEM16(at); }
/* In 1997 a fire was a new village: with it came a hut and four people (0x436EC8).
 * Not with one that is built. */
int bb_only_fire(void) { return g_buying; }
static uint32_t add(uint32_t block, uint32_t n, uint8_t t) {
    if (n >= 60 || memchr(PTR(block + 0x27E), t, n)) return n;
    MEM8(block + 0x27E + n) = t;
    MEM8(block + 0x2BE) = (uint8_t)(n + 1);
    return n + 1;
}
void build_list(uint32_t block) {
    uint32_t n = MEM8(block + 0x2BE);
    if (MEM8(0x4843E8) || MEM32(block + 0x44) != 1 || !n || n > 60) return;
    if (quick_on() || battle_on()) n = add(block, n, FIRE);
    else for (uint32_t i = 0; i < n; i++) if (MEM8(block + 0x27E + i) == FIRE) {      /* not in the story's missions; a save from before has it */
        memmove(PTR(block + 0x27E + i), PTR(block + 0x27F + i), n - i - 1);
        MEM8(block + 0x2BE) = (uint8_t)--n;
        MEM8(block + 0x27E + n) = 0;
        break;
    }
    /* For battles whose setup says so, and when the rest is unlocked; weapons are not simple. */
    if (cut_on() && !quick_all(block)) return;
    for (int i = 0; i < CUTS; i++) if (cut_on() > (i >= ALL) && (i < SIMPLE || i >= ALL || battle_set()->build != B_SIMPLE)) n = add(block, n, k_cut[i].t);
}
static uint32_t tile_pic(int i) { return k_cut[i].pic == PUB_TILE ? pub_pic() : MEM32(k_cut[i].pic); }
static void tile_draw(int what, int x, int y) {
    uint32_t a[4] = { (uint32_t)x + 30, (uint32_t)y + (what ? k_cut[what].down : 48), what ? k_cut[what].frame : 0, 1 };
    uint8_t t = what ? k_cut[what].t : 0;
    uint32_t pic = what ? tile_pic(what) : MEM32(0x663510);
    if (!pic) return;
    if (t == CABIN || t == PUB || t == CASTLE || t == BARRACKS) { dd_whole(pic, 0, x + 2, y + 2, 56, 56); return; }
    if (t == TOWER) a[0] += 38;
    guest(sub_0042FD90, pic, 4, a);
    if (t == TOWER) guest(sub_0042FD90, MEM32(0x602298), 4, a);
}
void bb_icon(void) {                       /* a tile's picture; the fire has none, so it is shown itself */
    uint32_t what = FIRE_ICON - ARG(2);
    if (what && (what >= CUTS || !k_cut[what].name)) { sub_0042FD90(); return; }
    int x = (int)ARG(0), y = (int)ARG(1);
    uint32_t pic = what ? tile_pic((int)what) : MEM32(0x663510), top = what && k_cut[what].t == TOWER ? MEM32(0x602298) : 0;
    uint32_t key = pic + MEM8(0x4842BC) * 0x1000001u;      /* and in whose colors */
    dd_grass(x, y, 60, 60);
    if (pic && !dd_kept((int)what, key, x, y)) {
        int night = dd_day(pic), night2 = 0;
        if (top) { if (night) MEM32(0x484288) = 1; night2 = dd_day(top); }
        dd_keep((int)what, key, x, y, tile_draw);
        dd_day_end(top, night2);
        dd_day_end(pic, night);
    }
    RET(0, 4);
}

/* ---- what is in the way ---- */

static int in(const uint8_t* list, size_t n, uint8_t t) { return memchr(list, t, n) != NULL; }
#define ANY(list, t) in(list, sizeof list, t)
/* What grows and lies about, anybody's: trees, mushrooms, stumps, logs, rocks, crosses, shrubs. */
static const uint8_t k_wild[] = { 0, 5, 6, 48, 49, 55, 57, 83, 131, 142, 201, 205, 215, 218 };
/* What a village makes and is one square: walls, wheat, apple trees, traps, fences, young trees, gates, the fire. */
static const uint8_t k_small[] = { 29, 36, 61, 78, 79, 93, 94, 122, CRATE, BRIDGE, THUMPER, ARCH, BUSHMAN, BREEDER, 129, 130, 134, FIRE, 169, 170, 219, 220 };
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
/* The trebuchet takes the order to go somewhere, which the game has for people only. */
int bb_drives(uint32_t o) { return battle_on() && MEM8(o + 0xD4) == 104 && MEM8(o + 0xF4) == 15; }
int bb_far(uint32_t type) { return type == 78 || type == 130 || type == 170 || ((type == 122 || type == ARCH || type == CRATE || type == BREEDER) && battle_on()); }
/* ---- where a computer's village builds ----
 * One throw within 4 squares of its flag, one within 8, and so on up to 36, and the
 * first that would do was taken. A path within ten squares had to be there, but anyone's
 * would do: so a hut went up beside the player's village, joined to the player's own
 * road. Now it stays within AI_FAR of its flag and only its own paths count, those that
 * join up with its own buildings; and it keeps as far from a building site of another
 * village as the game keeps from what is finished. For that it gets more throws. */
enum { AI_FAR = 18, AI_THROWS = 8, AI_APART = 14, AI_SPAN = 2 * AI_FAR + 25 };
static struct { uint32_t block; int x, y, any, throws; uint8_t road[AI_SPAN][AI_SPAN]; } g_ai;
static uint8_t* ai_road(int x, int y) {
    int u = x - g_ai.x + AI_SPAN / 2, v = y - g_ai.y + AI_SPAN / 2;
    return u < 0 || v < 0 || u >= AI_SPAN || v >= AI_SPAN || x < 0 || y < 0 || x > 191 || y > 191 ? 0 : &g_ai.road[v][u];
}
static int homely(uint32_t o) { uint32_t t = TYPE(MEM8(o + 0xD4)); return !gone(o) && (MEM32(t + 0x40) || MEM32(t + 0x382)); }      /* a building or its site */
void bb_ai_site(uint32_t block, uint32_t beside) {      /* the search begins, or with 0 it is over */
    static uint16_t todo[AI_SPAN * AI_SPAN];
    int n = 0;
    g_ai.block = 0;
    if (!block || beside || !MEM32(block)) return;      /* fields and hens go beside their building, as ever */
    uint32_t flag = MEM32(0x553F90) + 314u * MEM32(block), p = MEM8(block + 0x48);
    memset(&g_ai, 0, sizeof g_ai);
    g_ai.block = block; g_ai.x = MEM8(flag + 0xD8); g_ai.y = MEM8(flag + 0xD9);
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
        int x = MEM8(o + 0xD8), y = MEM8(o + 0xD9);
        if (MEM8(o + 0xF7) != p || abs(x - g_ai.x) > AI_FAR || abs(y - g_ai.y) > AI_FAR || !homely(o)) continue;
        for (int v = y - 2; v <= y + 2; v++) for (int u = x - 2; u <= x + 2; u++) {
            uint8_t* r = ai_road(u, v);
            if (r && !*r && MEM8(CELL(u, v) + 1)) { *r = 1; todo[n++] = (uint16_t)(v * 192 + u); }
        }
    }
    g_ai.any = n;
    while (n) {
        int c = todo[--n], x = c % 192, y = c / 192;
        for (int v = y - 1; v <= y + 1; v++) for (int u = x - 1; u <= x + 1; u++) {
            uint8_t* r = ai_road(u, v);
            if (r && !*r && MEM8(CELL(u, v) + 1)) { *r = 1; todo[n++] = (uint16_t)(v * 192 + u); }
        }
    }
}
int bb_ai_spot(uint32_t ux, uint32_t uy) {
    int x = (int)ux, y = (int)uy;
    if (!g_ai.block) return 1;
    if (abs(x - g_ai.x) > AI_FAR || abs(y - g_ai.y) > AI_FAR) return 0;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4))
        if (abs(MEM8(o + 0xD8) - x) < AI_APART && abs(MEM8(o + 0xD9) - y) < AI_APART && MEM8(o + 0xF7) != MEM8(g_ai.block + 0x48) && MEM8(o + 0xF7) < 4 && homely(o)) return 0;
    return 1;
}
uint32_t bb_ai_ring(void) {                /* how much farther the next throw may go: 4, or not yet */
    if (!g_ai.block) return 4;
    return ++g_ai.throws % AI_THROWS ? 0 : 4;
}
uint8_t bb_ai_road(uint32_t at) {          /* is there a path at this square, for who asks? */
    if (!g_ai.block || !g_ai.any || !MEM8(at)) return MEM8(at);
    uint32_t c = (at - CELL(0, 0)) / 12;
    uint8_t* r = ai_road((int)(c % 192), (int)(c / 192));
    return r && *r ? MEM8(at) : 0;
}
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

static void at_place(uint32_t o, uint32_t which);
/* The thumper sets off the earthquake: without one of p's own there is none. */
static uint32_t thumper_of(uint32_t p) {
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == THUMPER && MEM8(o + 0xF7) == p && !gone(o)) return o;
    return 0;
}
static int build_do(uint32_t p, uint8_t t, int x, int y, uint32_t z) {
    uint32_t thump = t == QUAKE ? thumper_of(p) : 0;
    if (t == QUAKE && !thump) return 0;
    g_ordered = 1;
    int n = look_at(p, t, x, y);
    g_ordered = 0;
    if (n < 0 || GOLD(p) < ASKS(p, t) + n * FEE(p)) return 0;
    if (n) {
        for (uint32_t o = MEM32(0x554F98), next; o; o = next) {
            next = MEM32(o + 4);
            if (covers(t, x, y, MEM8(o + 0xD8), MEM8(o + 0xD9)) && in_way(p, t, o)) take(o);
        }
        flush();
        pay(p, n * FEE(p));
    }
    uint32_t a[5] = { p, t, (uint32_t)x, (uint32_t)y, z };
    if (thump) at_place(thump, 0x484330);  /* and one hears it */
    if (t == FIRE) {
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (!gone(o) && MEM8(o + 0xD4) == FIRE && MEM8(o + 0xD8) == x && MEM8(o + 0xD9) == y) return 0;
    }
    int g = GUISES - 1;
    while (g >= 0 && k_guise[g].bar != t) g--;
    uint32_t site = g < 0 ? 0 : k_guise[g].site;
    uint16_t was = COST(site);
    if (site) a[1] = site, COST(site) = COST(t);
    g_buying = 1;
    guest(sub_0042E4E0, 0, 5, a);
    g_buying = 0;
    if (site) COST(site) = was;
    if (site) for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == site && MEM8(o + 0xD8) == x && MEM8(o + 0xD9) == y && !gone(o)) dress(o, g);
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
/* A chicken of p's own on its nest. Only with a chicken at the pointer: it was
 * bought, and who puts something else away over it does not mean to lose it. */
enum { HEN = 111, APPLE = 94, APPLE_GROWN = 79 };
static uint32_t hen_at(uint32_t p, int x, int y) {
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == HEN && MEM8(o + 0xF7) == p && MEM8(o + 0xD8) == x && MEM8(o + 0xD9) == y && !gone(o)) return o;
    return 0;
}
static void clear_do(uint32_t p, int x, int y, int hens) {
    uint32_t o = hens ? hen_at(p, x, y) : 0;
    if (!o) o = small_at(p, x, y);
    if (GOLD(p) < FEE(p)) return;
    if (o) { take(o); flush(); }
    else if (path_at(p, x, y)) { uint32_t a[2] = { (uint32_t)x, (uint32_t)y }; MEM8(CELL(x, y) + 1) = 0; guest(sub_00418360, 0, 2, a); }
    else return;
    pay(p, FEE(p));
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
/* ---- what was left unfinished ----
 * All of this is in the world: the same on every computer. */
static uint32_t dice(uint32_t n) { return ask(sub_0046BE20, 0, 0, NULL) % n; }
static void hurt(uint32_t o, uint32_t damage) { uint32_t a[2] = { damage, 0 }; guest(sub_004508A0, o, 2, a); }
static void state(uint32_t o, uint32_t s) { guest(sub_00454ED0, o, 1, &s); }
static void at_place(uint32_t o, uint32_t which) { uint32_t s = MEM32(which); guest(sub_00453AB0, o, 1, &s); }
static int away(uint32_t a, uint32_t b) { int dx = abs(MEM8(a + 0xD8) - MEM8(b + 0xD8)), dy = abs(MEM8(a + 0xD9) - MEM8(b + 0xD9)); return dx > dy ? dx : dy; }
int bb_safe(uint32_t o);
static int being(uint32_t o) { return (MEM8(o + 0xD4) == 103 || MEM8(o + 0xD4) == 104 || MEM8(o + 0xD4) == WORM) && (int16_t)MEM16(o + 0xA0) > 0 && !bb_safe(o); }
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
static void around(uint32_t o, int far_, uint32_t people, uint32_t houses) {
    for (uint32_t q = MEM32(0x554F98); q; q = MEM32(q + 4)) {
        if (q == o || gone(q) || away(o, q) > far_ || !foe(o, q)) continue;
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
/* How far it is to the nearest square that q stands on: a castle's middle is far from its walls. */
static int gap(uint32_t o, uint32_t q) {
    int best = away(o, q);
    uint8_t t = MEM8(q + 0xD4);
    if (best > 24 || !BIG(t)) return best;
    for (int v = -5; v < 6; v++) for (int u = -5; u < 6; u++) {
        if (!MEM32(FOOT(t) + 4 * (uint32_t)((v + 5) * 11 + u + 5))) continue;
        int dx = abs(MEM8(q + 0xD8) + u - MEM8(o + 0xD8)), dy = abs(MEM8(q + 0xD9) + v - MEM8(o + 0xD9)), d = dx > dy ? dx : dy;
        if (d < best) best = d;
    }
    return best;
}
static void boom(uint32_t o) {
    uint32_t a[5] = { MEM8(o + 0xF7), 7, MEM32(o + 0x62), MEM32(o + 0x66), MEM32(o + 0x6A) };
    guest(sub_00433BA0, 0x553F90, 5, a);
    at_place(o, 0x484330);
    for (uint32_t q = MEM32(0x554F98); q; q = MEM32(q + 4)) if (q != o && !gone(q) && (being(q) || house(q)) && gap(o, q) <= 2) hurt(q, 250);
    MEM32(0x4846B4) = 10;
}
/* The bomber. To the game he was a villager with nothing to do: whenever he
 * stood still he strolled home, or went to eat. Now he waits where he is, as
 * the fighters do, and makes for the nearest foe he sees; where he is sent he
 * goes first. PREY is the square he chose himself, TRIED how often in vain. */
enum { SIGHT = 12, IN_VAIN = 4 };
static void bomber(uint32_t o, uint32_t k) {
    uint32_t best = 0;
    int far_ = SIGHT;
    if ((int16_t)MEM16(o + 0xA0) <= 0) return;
    MEM32(o + 0x9C) |= 0x200000;           /* a fighter: no strolls, no hunger */
    for (uint32_t q = MEM32(0x554F98); q; q = MEM32(q + 4)) {
        if (q == o || !foe(o, q) || !(being(q) || house(q))) continue;
        int d = gap(o, q);
        if (d <= far_) far_ = d - 1, best = q;
    }
    if (best && far_ < 1) { boom(o); if (!gone(o)) hurt(o, 20000); return; }
    if (k % 16) return;
    int still = MEM8(o + 0xF1) >= MEM8(o + 0xF0) && !MEM32(o + 0x6E) && !MEM32(o + 0x72), own = PREY(o) && PREY(o) == MEM8(o + 0xDE) * 192 + MEM8(o + 0xDD) + 1;
    if (!own) { PREY(o) = 0; if (!still) { TRIED(o) = 0; return; } }      /* on his way to where he was sent */
    if (!best) { PREY(o) = 0; TRIED(o) = 0; return; }
    if (still && own && TRIED(o) < 255) TRIED(o)++;
    if (TRIED(o) >= IN_VAIN && k % 256 >= 16) return;      /* no way there: he looks again now and then */
    uint32_t a[2] = { MEM8(best + 0xD8), MEM8(best + 0xD9) };
    guest(sub_0043FB50, o, 2, a);
    PREY(o) = (uint16_t)(MEM8(o + 0xDE) * 192 + MEM8(o + 0xDD) + 1);
}
/* --build for several copies at once: 3000 + type for the first village, 4000 + for the
 * second, and the battle's tick for the time, so that all do it in the same step. */
static void armed(uint32_t who, int fire);
static void train_do(uint32_t p, uint32_t o);
uint32_t bb_brew(uint32_t brewery); static uint32_t house_of(uint32_t p, int mark); static void shelter_do(uint32_t p, uint32_t castle); static int guests(uint32_t castle); static int women_of(uint32_t home);
static int butcher(uint32_t p, uint32_t o);
static int target(uint32_t p, uint32_t o);
static void kill_do(uint32_t p, uint32_t who, uint32_t beast);
static void test_step(uint32_t ticks) {
    static const char* all;                /* test_build goes on along its own */
    int t, x, y; uint32_t at, kind = 2;
    if (!all) all = g_test_build;
    for (const char* s = all; s && sscanf(s, "%d,%d,%d@%u", &t, &x, &y, &at) == 4; s = strchr(s, '/') ? strchr(s, '/') + 1 : NULL) {
        static int once;
        if (t == 6000 && ticks >= at && !once) {     /* a woman of the first village who has a home is expecting */
            for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 103 && MEM8(o + 0xF4) == 2 && !MEM8(o + 0xF7)) { if (MEM32(o + 0x28)) { MEM8(o + 0x108) = 10; once = 1; if (g_net_log) fprintf(stderr, "[test] tick %u: expecting\n", ticks); break; } }
        }
        if (t == 7006 && ticks >= at && ticks % 64 == 0) for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 103 && !MEM8(o + 0xF7)) MEM8(o + 0x100) = MEM8(o + 0x101) = 0x80;      /* fed */
        if (t == 7009 && ticks >= at && ticks % 16 == 0) for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if ((MEM8(o + 0xD4) == STORE_BAKERY || MEM8(o + 0xD4) == STORE_FARM) && !MEM8(o + 0xF7) && MEM8(o + 0xD8) <= x) MEM16(MEM32(o + 0x38)) = (uint16_t)y;      /* always so full */
        if (at != ticks) continue;
        if (t == 7000) {                   /* the first village's first man goes to be trained */
            uint32_t who = 0, house = 0;
            for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (!MEM8(o + 0xF7) && !gone(o)) { if (MEM8(o + 0xD4) == 103 && MEM8(o + 0xF4) == 1 && !who) who = o; if (MEM8(o + 0xD4) == GUILD) house = o; }
            uint32_t a[2] = { 2, house };
            if (who && house) guest(sub_0043F740, who, 2, a);
            fprintf(stderr, "[test] %x to %x\n", who, house);
            continue;
        }
        if (t == 7008) { squad_test(x, y); continue; }
        if (t == 7002) {
            uint32_t who = 0, beast = 0;
            for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) { if (!who && butcher(0, o) && MEM8(o + 0xF4) == (uint32_t)y) who = o; if (!beast && target(0, o) && MEM8(o + 0xD4) == (uint32_t)x && MEM8(o + 0xD8) > 50 && MEM8(o + 0xD8) < 75 && MEM8(o + 0xD9) > 115) beast = o; }
            if (who && beast) kill_do(0, who, beast);
            fprintf(stderr, "[test] %x kills %x\n", who, beast);
            continue;
        }
        if (t == 7003) {                   /* the first village's first x people to its castle, or all out */
            uint32_t b = BLOCK(0), c = house_of(0, M_CASTLE);
            int n = 0;
            for (uint32_t o = MEM32(0x554F98); o && n < x; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 103 && !MEM8(o + 0xF7) && !gone(o)) MEM32(b + 0x452 + 4 * (uint32_t)n++) = id_of(o);
            MEM8(b + 0x451) = (uint8_t)n;
            if (c) shelter_do(0, c);
            for (int i = 0; i < n; i++) { uint32_t w = obj(MEM32(b + 0x452 + 4 * (uint32_t)i)); fprintf(stderr, "[test] sent %u kind %u at %u,%u: task %u steps %u of %u\n", id_of(w), MEM8(w + 0xF4), MEM8(w + 0xD8), MEM8(w + 0xD9), MEM8(w + 0xF6), MEM8(w + 0xF1), MEM8(w + 0xF0)); }
            MEM8(b + 0x451) = 0;
            continue;
        }
        if (t == 7007) {                   /* the first village's bombers and fighters are sent there, as by a click on the map of the land */
            uint32_t b = BLOCK(0), a[2] = { (uint32_t)x, (uint32_t)y };
            int n = 0;
            for (uint32_t o = MEM32(0x554F98); o && n < 32; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 103 && !MEM8(o + 0xF7) && !gone(o) && (MEM8(o + 0xF4) == 17 || MEM8(o + 0xF4) == FOOTMAN)) MEM32(b + 0x452 + 4 * (uint32_t)n++) = id_of(o);
            MEM8(b + 0x451) = (uint8_t)n;
            guest(sub_0042DA00, b, 2, a);
            fprintf(stderr, "[test] tick %u: %d sent to %d,%d\n", ticks, n, x, y);
            continue;
        }
        if (t == 7005) { for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 54 && !MEM8(o + 0xF7)) fprintf(stderr, "[test] a load of ale: %u\n", bb_brew(o)); continue; }
        if (t == 7004) { uint32_t c = house_of(0, M_CASTLE); if (c) take(c); continue; }
        if (t == 7001) { for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == GUILD) train_do(0, o); continue; }
        if (t >= 9000) { int done = build_do(0, (uint8_t)(t - 9000), x, y, (uint32_t)MEM8(CELL(x, y) + 5) * 2); fprintf(stderr, "[test] ordered %d: %d, why %u, gold %d\n", t - 9000, done, WHY, GOLD(0)); continue; }
        int marked = t >= 8000;
        if (marked) t = t % 1000 + 3000, kind = 7;
        if (t < 3000 || t >= 5000) { kind = 2; continue; }
        uint32_t a[5] = { (uint32_t)t / 1000 - 3, (uint32_t)t % 1000, (uint32_t)x << 16 | 0x8000, (uint32_t)y << 16 | 0x8000, (uint32_t)MEM8(CELL(x, y) + 5) << 16 }, o = ask(sub_00433BA0, 0x553F90, 5, a);
        if (a[1] == 103) guest(sub_00437F30, o, 1, &kind);
        if (marked && a[1] == LODGE) dress(o, x % 3 + 1);
        else if (marked) { MARK(o) = MARKED; if (a[1] == 103) armed(o, x & 1); }
        kind = 2;
        if (g_net_log) fprintf(stderr, "[test] tick %u: %d at %d,%d\n", ticks, t, x, y);
    }
}
enum { SHELTERED = 0xFE };
static void hunt(uint32_t who, uint32_t k); static void dinner(uint32_t o);
static void sheltered(uint32_t o, uint32_t k); static void lodgers(uint32_t o); static void breeder(uint32_t o, uint32_t k); static void worm(uint32_t o, uint32_t k);
static void ballista(uint32_t o); static void flame(uint32_t o); static int flamer(uint32_t o); static int toward(uint32_t o, uint32_t q, int ways);
void build_step(uint32_t ticks) {
    test_step(ticks);
    if (g_net_log && g_test_build) { static uint8_t was[2]; for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 2 && MEM8(o + 0xF7) < 2 && was[MEM8(o + 0xF7)] != MEM8(o + 0xF9)) fprintf(stderr, "[test] tick %u: hut of %u shows %u\n", ticks, MEM8(o + 0xF7), was[MEM8(o + 0xF7)] = MEM8(o + 0xF9)); }
    if (g_net_log && g_test_build && ticks % 32 == 0) for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 103 && !MEM8(o + 0xF7) && (MEM8(o + 0xF4) == 17 || MEM8(o + 0xF4) == FOOTMAN))
        fprintf(stderr, "[test] tick %u at %u: walker %u kind %u at %u,%u to %u,%u step %u of %u state %u task %u may %u flags %x\n", ticks, MEM32(0x484764) % 1440, id_of(o), MEM8(o + 0xF4), MEM8(o + 0xD8), MEM8(o + 0xD9), MEM8(o + 0xDD), MEM8(o + 0xDE), MEM8(o + 0xF1), MEM8(o + 0xF0), MEM8(o + 0xF2), MEM8(o + 0xF6), MEM8(o + 0xD5), MEM32(o + 0x9C));
    if (g_net_log && g_test_build && ticks % 200 == 0) {
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
            if (guise_of(o) >= 0 && !gone(o)) fprintf(stderr, "[test] tick %u: %s of %u at %u,%u type %u hp %u, women %d guests %d\n", ticks, (char*)PTR(TYPE(k_guise[guise_of(o)].bar)), MEM8(o + 0xF7), MEM8(o + 0xD8), MEM8(o + 0xD9), MEM8(o + 0xD4), MEM16(o + 0xA0), women_of(o), guests(o));
            if ((MEM8(o + 0xD4) == BREEDER || MEM8(o + 0xD4) == WORM) && !gone(o)) fprintf(stderr, "[test] tick %u: %s at %u,%u state %u\n", ticks, MEM8(o + 0xD4) == WORM ? "worm" : "egg", MEM8(o + 0xD8), MEM8(o + 0xD9), MEM8(o + 0xF2));
        }
        int n = 0, kids = 0, happy = 0, law = 0, years = 0; for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 103 && !MEM8(o + 0xF7) && !gone(o)) n++, kids += MEM8(o + 0xF4) == 13 || MEM8(o + 0xF4) == 14, happy += MEM8(o + 0x111), law += MEM8(o + 0x10D), years += MEM8(o + 0xF4) != 13 && MEM8(o + 0xF4) != 14 ? MEM8(o + 0xCE) : 0;
        fprintf(stderr, "[test] tick %u: %d people, %d children, happy %d, law %d, grown-ups %d years\n", ticks, n, kids, n ? happy / n : 0, n ? law / n : 0, n > kids ? years / (n - kids) : 0);
    }
    if (!cut_on()) return;
    for (uint32_t o = MEM32(0x554F98), next; o; o = next) {
        uint32_t t = MEM8(o + 0xD4), q, k = ticks + id_of(o);
        next = MEM32(o + 4);
        if (t == 103 && !gone(o)) {
            if (TRIED(o) == SHELTERED) sheltered(o, k);
            else if (PREY(o) && MEM8(o + 0xF4) != 17 && !(MEM32(o + 0x9C) & 0x200000)) hunt(o, k);      /* a soldier has his post there (squad.c) */
            if (k % 256 == 0) lodgers(o);
            if (k % 64 == 0 && MEM8(o + 0xF7) < 4 && (int16_t)MEM16(o + 0xA0) > 0) dinner(o);
        }
        if ((t == LODGE || t == CABIN || t == GUILD) && !gone(o)) {      /* its own picture says how much is drawn anew */
            uint32_t pic = MARK(o) == M_PUB ? pub_pic() : MARK(o) == M_CASTLE ? MEM32(0x604674) : t == GUILD && MARK(o) == MARKED ? MEM32(0x5FE3F8) : 0;
            if (pic) MEM32(o + 0x58) = pic;
        }
        if (!gone(o) && t == BREEDER) { breeder(o, k); continue; }
        if (!gone(o) && t == WORM) { worm(o, k); continue; }
        if (gone(o) || (t != BOMBS && t != QUAKE && t != TOWER && t != THUMPER && t != BUSHMAN && t != BALLISTA && (t != 103 || (MEM8(o + 0xF4) != 17 && !flamer(o))))) continue;
        if (t == BOMBS) take(o);           /* its bombs are on their way; it stayed for good */
        else if (t == QUAKE) {             /* never ended, and hurt nobody */
            if (++MEM8(o + 0xF5) % 12 == 0) quake(o);
            if (MEM8(o + 0xF5) >= 144) { MEM32(0x4846B4) = 0; take(o); }
        }
        else if (t == TOWER) {             /* turns and shoots by itself, but nobody told it at whom */
            if (k % 6 == 0 && !MEM8(o + 0xF5) && !MEM8(o + 0xF2) && (q = nearest(o, 9, 0)) != 0) { MEM8(o + 0xE3) = MEM8(q + 0xD8); MEM8(o + 0xE4) = MEM8(q + 0xD9); }
        }
        else if (t == BALLISTA) ballista(o);
        else if (t == 103 && MEM8(o + 0xF4) == FOOTMAN) flame(o);
        else if (t == THUMPER) {           /* only moved */
            if (k % 48 == 0 && nearest(o, 4, 1)) { around(o, 4, 30, 30); at_place(o, 0x484330); MEM32(0x4846B4) = 4; }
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
        else bomber(o, k);
    }
}
/* A birth, counted down from 10: from 7 the mother sits by the cradle at her
 * hut, at 3 the baby is there, at 0 it is a child that walks. The last two went
 * by in a moment; now the baby stays until a night has passed. */
uint32_t bb_cradle(uint32_t left) {
    int night = MEM32(0x484764) % 1440 >= 1120;
    return left == (night ? 1 : 2) ? left : left - 1;
}
/* ---- the barracks ----
 * Its picture was left over, and so were those of a man with a flamethrower,
 * eight ways and ten frames each, and of a soldier with a gun. The building is
 * a footmans guild and they are footmen, marked, so that the game's own rules
 * for these hold. In the building the byte SPRAY is what it trains. */
static int flamer(uint32_t o) { return MEM8(o + 0xD4) == 103 && MEM8(o + 0xF4) == FOOTMAN && (MARK(o) == MARKED || MARK(o) == GUNNER); }
void bb_raised(uint32_t site, uint32_t house) { int i = battle_on() && house ? guise_of(site) : -1; if (i >= 0) dress(house, i), SPRAY(house) = SPRAY(site); }
uint32_t bb_house_pic(uint32_t o) { return battle_on() && MARK(o) == MARKED && MEM32(0x5FE3F8) ? MEM32(0x5FE3F8) : MEM32(o + 0x58); }
uint32_t bb_fee(uint32_t house) { return battle_on() && MARK(house) == MARKED ? SPRAY(house) ? FLAME_FEE : GUN_FEE : 150; }
static void armed(uint32_t who, int fire) {
    MARK(who) = fire ? MARKED : GUNNER;
    SPRAY(who) = 0;
    MEM16(who + 0xA0) = MEM16(who + 0xA2) = MEM16(who + 0xA4) = fire ? FLAME_HP : GUN_HP;
}
void bb_trained(uint32_t who) {
    uint32_t house = MEM32(who + 0x28);
    if (MEM8(who + 0xF4) != FOOTMAN || !house) return;
    MARK(who) = 0;
    if (battle_on() && MARK(house) == MARKED) armed(who, SPRAY(house));
}
enum { PICS = 15, SOLDIER = 8, FIRING, PAGE, PUB_PIC, PUB_DOOR, PUB_NIGHT, CABIN_NIGHT };
static uint32_t g_pic[PICS];
static const char* const k_pic[PICS] = { "fl_sout.mfb", "fl_sowe.mfb", "fl_west.mfb", "fl_nowe.mfb", "fl_nort.mfb", "fl_noea.mfb", "fl_east.mfb", "fl_soea.mfb", "soldier.mfb", "firing.mfb", "statscre.mfb", "pub.mfb", "pubover.mfb", "ni_pub.mfb", "ni_cabin.mfb" };
static int pic_is(int i) { return g_pic[i] && !strcmp((const char*)PTR(g_pic[i]), k_pic[i]); }
static void pic_load(void) {               /* the game never did; it keeps its pictures in a list */
    static uint32_t none;
    for (int i = 0; i < PICS; i++) {
        if (pic_is(i)) continue;
        g_pic[i] = 0;
        for (uint32_t p = MEM32(0x4EEBC8 + 0x20EC2); p; p = MEM32(p + 0x2F6)) if (!strcmp((const char*)PTR(p), k_pic[i])) { g_pic[i] = p; break; }
        if (g_pic[i] || none & 1u << i) continue;
        uint32_t a[2] = { LINE, 1 };
        char was[16];
        memcpy(was, PTR(LINE), 16);
        strcpy((char*)PTR(LINE), k_pic[i]);
        g_pic[i] = ask(sub_0042F320, 0x4EEBC8, 2, a);
        memcpy(PTR(LINE), was, 16);
        if (!g_pic[i]) none |= 1u << i;
        if (g_net_log) fprintf(stderr, "[pic] %s: %x\n", k_pic[i], g_pic[i]);
    }
}
uint32_t build_pic(const char* name) {
    for (uint32_t p = MEM32(0x4EEBC8 + 0x20EC2); p; p = MEM32(p + 0x2F6)) if (!strcmp((const char*)PTR(p), name)) return p;
    uint32_t a[2] = { LINE, 1 };
    char was[16];
    memcpy(was, PTR(LINE), 16);
    strcpy((char*)PTR(LINE), name);
    uint32_t p = ask(sub_0042F320, 0x4EEBC8, 2, a);
    memcpy(PTR(LINE), was, 16);
    return p;
}
/* At nightfall the game goes through a list of its own of the pictures it keeps ready; at dawn it loads whatever was darkened again. */
void bb_night(void) {
    if (!cut_on()) return;
    for (int i = 0; i < SHADES; i++) if (MEM32(k_shade[i])) guest(sub_00430160, MEM32(k_shade[i]), 0, NULL);
    if (pic_is(SOLDIER)) guest(sub_00430160, g_pic[SOLDIER], 0, NULL);
}
static uint32_t pub_pic(void) { return pic_is(PUB_PIC) ? g_pic[PUB_PIC] : 0; }
enum { FELLING = 11, SWINGS = 6, AT_IT = 0xFF };
uint32_t build_page(void) { return pic_is(PAGE) ? g_pic[PAGE] : 0; }
const char* build_soldier(uint32_t o) { return !battle_on() || MEM8(o + 0xF4) != FOOTMAN ? NULL : MARK(o) == GUNNER ? "soldier" : MARK(o) == MARKED ? "flamethrower man" : NULL; }
int bb_flame_draw(uint32_t o) {
    if (MEM8(o + 0xF2) == FELLING && TRIED(o) == AT_IT && PREY(o)) {
        uint32_t pic = MEM32(MEM8(o + 0xF4) == 1 ? 0x604628 : 0x5590E0), n = pic ? MEM32(pic + 0x4C) : 0;
        if (n) {
            uint32_t a[4] = { MEM32(o + 0x120), MEM32(o + 0x124), 0xFF, 1 };
            MEM32(pic + 0x50) = (MEM8(o + 0xF9) >> 2) % n;
            guest(sub_0042FD90, pic, 4, a);
            return 1;
        }
    }
    if (!battle_on() || !flamer(o)) return 0;
    /* Way and step as the game has them for its own footman (0x43AFE9): 0xEA goes from 0 to 11 while they walk. */
    int way = (MEM8(o + 0xE5) + 0x10) >> 5 & 7, on = SPRAY(o), gun = MARK(o) == GUNNER, step = way * 6 + (MEM8(o + 0xEA) >> 1) % 6;
    uint32_t pic = gun ? pic_is(SOLDIER) ? g_pic[SOLDIER] : 0 : MEM32(0x5ECF34), a[4] = { MEM32(o + 0x120), MEM32(o + 0x124), 0xFF, 1 };
    if (on && gun && pic_is(FIRING)) pic = g_pic[FIRING], step = way * 2 + (on > GUN_LOAD - 4);
    else if (on && !gun && pic_is(way)) pic = g_pic[way], step = (BLOW - on) / 2;
    if (!pic) return 0;
    MEM32(pic + 0x50) = (uint32_t)step;
    guest(sub_0042FD90, pic, 4, a);
    return 1;
}
static void flame(uint32_t o) {
    uint32_t q;
    int gun = MARK(o) == GUNNER, near_ = gun ? GUN_FAR : 2;
    if ((int16_t)MEM16(o + 0xA0) <= 0 || MEM32(o + 0x6E) || MEM32(o + 0x72)) { SPRAY(o) = 0; return; }
    if (!SPRAY(o)) {
        if (!(q = nearest(o, near_, 0)) && !(q = nearest(o, near_ + 1, 1))) return;
        int way = toward(o, q, 8);
        if (way >= 0) MEM8(o + 0xE5) = (uint8_t)(way * 0x20);
        SPRAY(o) = gun ? GUN_LOAD : BLOW;
        at_place(o, gun ? SHOT_SOUND : BLOW_SOUND);
        if (gun) hurt(q, being(q) ? 28 + dice(24) : 20);
    }
    else if (--SPRAY(o) == BLOW / 2 && !gun) {
        int way = MEM8(o + 0xE5) >> 5;
        for (uint32_t next, w = MEM32(0x554F98); w; w = next) {
            next = MEM32(w + 4);
            if (gone(w) || w == o || !foe(o, w)) continue;
            int far_ = away(o, w), at = toward(o, w, 8);
            if (being(w) && far_ <= 2 && (at < 0 || at == way || far_ < 2)) hurt(w, 50 + dice(40));
            else if (house(w) && far_ <= 3 && (at < 0 || (at - way + 9) % 8 < 3)) hurt(w, 60);
        }
    }
    guest(sub_00437EE0, o, 0, NULL);
}
/* What it trains next, by a click on it. */
static void train_do(uint32_t p, uint32_t o) {
    if (!cut_on() || gone(o) || MEM8(o + 0xF7) != p || MARK(o) != MARKED || (MEM8(o + 0xD4) != GUILD && MEM8(o + 0xD4) != GUILD_SITE)) return;
    SPRAY(o) = !SPRAY(o);
    if (p != LOCAL) return;
    char s[80];
    sprintf(s, "Barracks: now trains %s, %d gold each", SPRAY(o) ? "flamethrower men" : "soldiers", SPRAY(o) ? FLAME_FEE : GUN_FEE);
    line(s);
}
/* ---- meat ----
 * The game can still kill a cow and a chicken, with pictures for a man and a
 * woman, a sound, and whoever does it eats (states 3 and 4); nothing ever began
 * it. The pictures of the goods have a steak too. So: an order of its own, and
 * what is left over feeds the hungry of the village. */
enum { COW = 110, JOB_KILL = 99, FROM_COW = 12, FROM_HEN = 3, HUNGRY = 48, FULL_MEAL = 56 };
static uint32_t flag_at(uint32_t p) {
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 98 && MEM8(o + 0xF7) == p && !gone(o)) return o;
    return 0;
}
int build_meat(uint32_t p) { uint32_t f = cut_on() ? flag_at(p) : 0; return f && MEAT(f) < 1000 ? MEAT(f) : 0; }
static int prey(uint32_t p, uint32_t o) { uint8_t t = MEM8(o + 0xD4); return (t == COW || t == HEN) && MEM8(o + 0xF7) == p && !gone(o) && (int16_t)MEM16(o + 0xA0) > 0; }
static int butcher(uint32_t p, uint32_t o) { return MEM8(o + 0xD4) == 103 && (MEM8(o + 0xF4) == 1 || MEM8(o + 0xF4) == 2) && MEM8(o + 0xF7) == p && !gone(o) && (int16_t)MEM16(o + 0xA0) > 0; }
/* Trees, anybody's; the apple trees of a farm are not among them. The makers
 * had a man and a woman felling a pine, which is in the picture with them
 * (state 11): that one goes as they begin. Beside any other tree they swing the
 * axe of the cow's pictures, and it falls when they are done. */
static int tree(uint32_t o) { static const uint8_t k[] = { 0, 5, 6, 131 }; return ANY(k, MEM8(o + 0xD4)) && !gone(o); }
static int target(uint32_t p, uint32_t o) { return prey(p, o) || tree(o); }
static int busy(uint32_t o) { return MEM8(o + 0xD4) == COW && (MEM8(o + 0xF2) == 0x5A || MEM8(o + 0xF2) == 0x5E); }      /* led, or milked */
/* In 1997 whoever leads a cow had to reach it to let it go, and at work nobody
 * could be told to: with a fence in between they called it for ever. Now the
 * sign on the cow lets it go at once, and nobody walks; and so does the hand
 * (stand still) for the cows of those who are chosen. */
enum { LET_GO = 10, LED = 0x5A, STAND = 22 };
static void cow_free(uint32_t cow, uint32_t who) {
    uint32_t sound = MEM32(0x484334);
    state(cow, 0);
    MEM32(cow + 0x14) = 0;
    guest(sub_00453AB0, who, 1, &sound);
}
void bb_task(void) {                      /* an order to do something with a thing */
    uint32_t cow = ARG(1), who = g_ecx;
    if ((ARG(0) & 0xFF) != LET_GO || !cow || MEM8(cow + 0xD4) != COW || MEM8(who + 0xD4) != 103) { sub_0043F740(); return; }
    if (MEM8(cow + 0xF2) == LED && MEM8(cow + 0xF7) == MEM8(who + 0xF7)) cow_free(cow, who);
    RET(0, 2);
}
void bb_manner(void) {                    /* a button beside the face */
    uint32_t who = g_ecx;
    if ((ARG(0) & 0xFF) == 2 && MEM8(who + 0xD4) == 103 && ((ARG(1) & 0xFF) == STAND || MEM8(who + 0xFC) == STAND))     /* on or off */
        for (uint32_t o = MEM32(0x554F98), next; o; o = next) {
            next = MEM32(o + 4);
            if (MEM8(o + 0xD4) == COW && MEM8(o + 0xF2) == LED && MEM32(o + 0x14) == who) cow_free(o, who);
        }
    if ((ARG(0) & 0xFF) == 2 && (ARG(1) & 0xFF) == STAND) build_sent(who, 1);
    if ((ARG(0) & 0xFF) == 2 && ((ARG(1) & 0xFF) == STAND || (!ARG(1) && MEM8(who + 0xFC) == STAND))) squad_stand(who);      /* not when the shield goes out */
    else if ((ARG(0) & 0xFF) == 2) squad_leave(who);
    g_ecx = who;
    sub_00453BA0();
}
static void go_to(uint32_t who, uint32_t beast) {
    uint32_t a[2] = { MEM8(beast + 0xD8), MEM8(beast + 0xD9) };
    guest(sub_0043FB50, who, 2, a);
    MEM8(who + 0xF6) = JOB_KILL;
}
static void kill_do(uint32_t p, uint32_t who, uint32_t beast) {
    if (!cut_on() || !butcher(p, who) || !target(p, beast)) return;
    uint32_t a[2] = { JOB_KILL, 0 };
    guest(sub_0043F740, who, 2, a);        /* leaves what it did */
    PREY(who) = (uint16_t)(id_of(beast) + 1);
    TRIED(who) = 0;
    go_to(who, beast);
}
static void hunt(uint32_t who, uint32_t k) {
    if (g_net_log && g_test_build && k % 32 == 0) fprintf(stderr, "[test] hunter %u at %u,%u prey %u state %u task %u tried %u\n", id_of(who), MEM8(who + 0xD8), MEM8(who + 0xD9), PREY(who), MEM8(who + 0xF2), MEM8(who + 0xF6), TRIED(who));
    uint32_t beast = PREY(who) <= 5000 ? obj(PREY(who) - 1u) : 0, p = MEM8(who + 0xF7), f;
    if (TRIED(who) == AT_IT) {             /* felling a tree */
        if (beast && MEM8(who + 0xF2) == FELLING) return;
        if (beast && tree(beast) && !MEM8(who + 0xE8) && butcher(p, who)) take(beast);
        PREY(who) = 0; TRIED(who) = 0;
        return;
    }
    if (!beast || !butcher(p, who) || !target(p, beast) || TRIED(who) > 60) { PREY(who) = 0; return; }
    if (away(who, beast) <= 1) {
        int cow = MEM8(beast + 0xD4) == COW;
        if (busy(beast)) return;
        MEM8(who + 0xF6) = 0;
        MEM32(who + 0x6E) = MEM32(who + 0x72) = MEM32(who + 0x7A) = MEM32(who + 0x7E) = 0;
        MEM8(who + 0xF9) = 0;
        if (tree(beast)) {
            MEM8(who + 0xE8) = SWINGS;
            if (MEM32(beast + 0x58) == MEM32(0x6AD264)) {        /* the pine: they stand where the picture has it */
                MEM32(who + 0x62) = MEM32(beast + 0x62) + 0x5C00;
                MEM32(who + 0x66) = MEM32(beast + 0x66);
                take(beast);
                PREY(who) = 0;
            }
            else TRIED(who) = AT_IT;
            state(who, FELLING);
            return;
        }
        PREY(who) = 0;
        take(beast);
        state(who, cow ? 3 : 4);
        if ((f = flag_at(p)) != 0) MEAT(f) = (uint16_t)((MEAT(f) < 1000 ? MEAT(f) : 0) + (cow ? FROM_COW : FROM_HEN));
        return;
    }
    if (MEM8(who + 0xF6) != JOB_KILL && MEM8(who + 0xF6)) { PREY(who) = 0; return; }       /* told something else */
    if (k % 16 == 0) { TRIED(who)++; go_to(who, beast); }
}
static void dinner(uint32_t o) {
    uint32_t f, a = FULL_MEAL;
    if (MEM8(o + 0x100) >= HUNGRY || !(f = flag_at(MEM8(o + 0xF7))) || !MEAT(f) || MEAT(f) >= 1000) return;
    MEAT(f)--;
    guest(sub_00454280, o, 1, &a);
}
/* The player's side of it: the button, then a click on the animal. */
static int g_kill;
int build_killer(void) {                   /* the one chosen can: there is a button */
    uint32_t b = BLOCK(LOCAL);
    if (!cut_on() || !MEM8(b + 0x451) || MEM32(b + 0x452) >= 5000 || !butcher(LOCAL, obj(MEM32(b + 0x452)))) { g_kill = 0; return 0; }
    return 1;
}
int build_kill_on(void) { return build_killer() ? g_kill : 0; }
int build_kill_over(void) { uint32_t o = MEM32(0x484488); return !o ? 0 : prey(LOCAL, o) ? MEM8(o + 0xD4) == COW ? 1 : 2 : 0; }
void build_kill_button(int which) {
    g_kill = g_kill == which ? 0 : which;
    if (g_kill) line(g_kill == 1 ? "Click one of your cows or chickens to kill it for meat" : "Click a tree to have it cut down");
}
int build_kill_click(uint32_t o) {
    int which = build_kill_on();
    if (!which) return 0;
    g_kill = 0;
    if (!o || !(which == 1 ? prey(LOCAL, o) : tree(o))) { line(which == 1 ? "Only a cow or a chicken of your own" : "That is not a tree"); return 1; }
    uint32_t who = id_of(obj(MEM32(BLOCK(LOCAL) + 0x452))), beast = id_of(o);
    uint8_t m[16] = { ORDER_KILL, 0, 12, 0, LOCAL, 0, (uint8_t)who, (uint8_t)(who >> 8), (uint8_t)beast, (uint8_t)(beast >> 8) };
    if (net_live) net_post(m); else build_order(m);
    return 1;
}
int build_kill_end(void) { int was = g_kill; g_kill = 0; return was; }
/* The makers' ballista had to be turned, shot and loaded by hand. It does all
 * of it by itself now: a quarter turn at a time, then the bolt, then the next. */
enum { B_FAR = 12, B_TURN = 12, B_LOAD = 60, B_EMPTY = 0x19 };
static int toward(uint32_t o, uint32_t q, int ways) {      /* 0 is down the map's y, and on as the pictures go */
    static const int8_t dx[8] = { 0, -1, -1, -1, 0, 1, 1, 1 }, dy[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
    int x = MEM8(q + 0xD8) - MEM8(o + 0xD8), y = MEM8(q + 0xD9) - MEM8(o + 0xD9), best = -1, most = 0;
    for (int i = 0; i < 8; i += 8 / ways) {
        int along = (x * dx[i] + y * dy[i]) * (dx[i] && dy[i] ? 181 : 256);
        if (along > most) most = along, best = i * ways / 8;
    }
    return best;
}
static void ballista(uint32_t o) {
    uint32_t bolt = MEM32(o + 0x10), q;
    if (MEM8(o + 0xF2) == 0x16) MEM8(o + 0xF2) = B_EMPTY, MEM8(o + 0xF5) = B_LOAD;      /* 0x16 calls a villager */
    if (MEM8(o + 0xF5)) { MEM8(o + 0xF5)--; return; }
    if (MEM8(o + 0xF2) == B_EMPTY) {
        uint32_t a[5] = { MEM8(o + 0xF7), 71, (uint32_t)MEM8(o + 0xD8) << 16 | 0x8000, (uint32_t)MEM8(o + 0xD9) << 16 | 0x8000, MEM32(o + 0x6A) + 0x18000 };
        MEM32(o + 0x10) = bolt = ask(sub_00433BA0, 0x553F90, 5, a);
        MEM8(bolt + 0xE5) = MEM8(o + 0xE5);
        MEM8(o + 0xF2) = 0;
        guest(sub_00437EE0, o, 0, NULL);
        return;
    }
    if (MEM8(o + 0xF2) || !bolt || !(q = nearest(o, B_FAR, 0))) return;
    int want = toward(o, q, 4), way = MEM8(o + 0xE5) >> 6;
    if (want < 0) return;
    if (want == way) { MEM8(o + 0xF2) = 0x15; return; }
    MEM8(o + 0xE5) = MEM8(bolt + 0xE5) = (uint8_t)((way + ((want - way + 4) % 4 == 3 ? 3 : 1)) % 4 * 0x40);
    MEM8(o + 0xF5) = B_TURN;
    guest(sub_00437EE0, o, 0, NULL);
}
/* The game's bolt flew one way however the ballista stood. */
void bb_bolt(uint32_t bolt, uint32_t speed) {
    static const int8_t dx[4] = { 0, -1, 0, 1 }, dy[4] = { 1, 0, -1, 0 };
    int way = MEM8(bolt + 0xE5) >> 6, x = dx[way], y = dy[way], n = 1;
    uint32_t q = nearest(bolt, B_FAR + 1, 0);
    if (q && toward(bolt, q, 8) >= 0) {
        x = (int)(MEM32(q + 0x62) - MEM32(bolt + 0x62)) >> 8; y = (int)(MEM32(q + 0x66) - MEM32(bolt + 0x66)) >> 8;     /* 256 to a square */
        n = abs(x) > abs(y) ? abs(x) : abs(y);
        if (!n) n = 1;
        MEM8(bolt + 0xE5) = (uint8_t)(toward(bolt, q, 8) * 0x20);
    }
    MEM32(bolt + 0x6E) = MEM32(bolt + 0x7A) = (uint32_t)((int)speed * x / n);      /* its speed, and the one it eases to */
    MEM32(bolt + 0x72) = MEM32(bolt + 0x7E) = (uint32_t)((int)speed * y / n);
}
/* It shoots over its own side. */
int bb_bolt_past(uint32_t bolt, uint32_t who) { return battle_on() && (being(who) || house(who)) && !foe(bolt, who); }
/* The makers drew the turret with its gun in as well: until it aims. */
uint32_t bb_turret(uint32_t tower) { return MEM32(MEM8(tower + 0xF2) == 0x3B || MEM8(tower + 0xF5) || !battle_on() ? 0x602298 : 0x6634C8); }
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
/* Does this birthday count? (0x4434F4) By the battle's option every one, half of
 * them, a quarter or none, by the time and who it is: the same on every copy. Children grow
 * up as ever, and a fighter's year is taken back by the game itself. */
int bb_ages(uint32_t o) {
    static const uint8_t every[] = { 1, 2, 4, 0 };
    int n = battle_on() ? every[battle_set()->age & 3] : easy_for(MEM8(o + 0xF7)) ? 2 : 1;      /* the easy story: half as fast */
    if (n == 1 || MEM8(o + 0xCE) < 12 || MEM8(o + 0xF4) == 13 || MEM8(o + 0xF4) == 14 || MEM32(o + 0x9C) & 0x200000) return 1;
    if (!n) return 0;
    uint32_t a = MEM32(0x484764) * 0x9E3779B1u + id_of(o) * 0x85EBCA6Bu;
    a = (a ^ a >> 15) * 0x2C1B3C6Du;
    return (a >> 16) % (uint32_t)n == 0;
}
/* By day all beside water is mirrored in it (0x438524). Of a bridge that made a
 * second one, on the squares where one walks. */
void bb_mirror(void) {
    if (MEM8(g_ecx + 0xD4) != BRIDGE || !battle_on()) { sub_0043F310(); return; }
    RET(0, 0);
}
/* ---- the cabin, the pub and the castle ---- */
static int women_of(uint32_t home) {
    int n = 0;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 103 && MEM32(o + 0x1C) == home && !gone(o) && MEM8(0x5E5EFFu + 292u * MEM8(o + 0xF4)) == 2) n++;
    return n;
}
/* ---- who cannot get there ----
 * With no way to where they are sent, people go as near as they can and count as having
 * arrived (0x43FE30). For a field, a hen or a cow the game then looks whether they stand
 * beside it; for the wood, the stone and the rest of a building site it forgot to, and
 * put them there wherever it was: over rocks and walls, and they never came home again.
 * They walked round and round their village. Now those of a computer's village give it up,
 * a site that cannot be reached from its flag is cleared away,
 * and who was shut out like that is let in again there. A player's builders do as in
 * 1997: with them one may well have closed the fence round what is being built. */
int bb_reaches(uint32_t who, int sx, int sy, int gx, int gy);
static uint32_t g_hopeless;
static int bars(int x, int y) { return x < 1 || y < 1 || x > 190 || y > 190 || MEM8(CELL(x, y) + 6) || (!(GROUND(x, y) & 4) && !MEM8(CELL(x, y) + 1)); }
int bb_stranded(uint32_t o, uint32_t beside) {      /* 0: they are there, or it is no matter; 1: give it up; else the square to stand on */
    enum { REACH = 3 };
    uint32_t to = MEM32(o + 0x2C), p = MEM8(o + 0xF7);
    if (beside || !to || MEM8(o + 0xD4) != 103 || MEM32(o + 0x28) == to) return 0;
    uint32_t t = MEM8(to + 0xD4), b = BLOCK(p);
    int x = MEM8(o + 0xD8), y = MEM8(o + 0xD9), tx = MEM8(to + 0xD8), ty = MEM8(to + 0xD9);
    if (p > 3 || MEM32(b + 0x44) == 1 || !MEM32(b) || (abs(x - tx) <= REACH && abs(y - ty) <= REACH)) return 0;
    int site = t >= 114 && t <= 116;
    if (MEM8(to + 0xF7) != p || (!site && !MEM32(TYPE(t) + 0x40))) return 0;
    int gx = site ? tx : (tx + (int)MEM32(TYPE(t) + 0x36E)) & 255, gy = site ? ty : (ty + (int)MEM32(TYPE(t) + 0x372)) & 255;      /* its door */
    if (bb_reaches(o, x, y, gx, gy)) return 0;
    uint32_t flag = MEM32(0x553F90) + 314u * MEM32(b);
    for (int i = 0; i < 25; i++) {
        int u = MEM8(flag + 0xD8) + i % 5 - 2, v = MEM8(flag + 0xD9) + i / 5 - 2;
        if (!bars(u, v) && bb_reaches(o, u, v, gx, gy)) return u << 16 | v << 8;
    }
    if (site) g_hopeless = to;             /* nor from the village: it is given up after this step */
    return site;
}
/* ---- who has arrived already ---- */
/* Sent to a building while standing at its door, or to a hen on the same square,
 * the game marks them as arriving and takes the mark away in the next line
 * (0x44199E, 0x4419A7). With an old way still in mind (+0xF0) they counted as on
 * their way for ever: they neither ate nor drank nor looked for anybody, and
 * starved at their own door. Now they arrive (0x44A2E2, every step). */
int bb_there(uint32_t o) {
    uint32_t to = MEM32(o + 0x18);
    if (!to || MEM8(o + 0xD4) != 103 || MEM8(o + 0x11D) || MEM8(o + 0xF2) || gone(o) || (int16_t)MEM16(o + 0xA0) <= 0 || (MEM32(0x484764) + id_of(o)) & 15) return 0;
    if (gone(to)) { MEM32(o + 0x18) = 0; return 0; }
    uint32_t t = 914u * MEM8(to + 0xD4);
    int x = MEM8(o + 0xD8), y = MEM8(o + 0xD9), tx = MEM8(to + 0xD8), ty = MEM8(to + 0xD9);
    if (MEM32(0x663578 + t)
        ? !(x == ((tx + MEM8(0x66389E + t)) & 255) && y == ((ty + MEM8(0x6638A2 + t)) & 255)) && !(x == ((tx + MEM8(0x6638AE + t)) & 255) && y == ((ty + MEM8(0x6638B2 + t)) & 255))
        : x != tx || y != ty) return 0;
    return 1;
}
/* ---- old soldiers ----
 * Fighters do not age. Trained in the very days in which a man turns old he became
 * an old man all the same, but still counted as a fighter: he never aged, never was
 * hungry and lived for ever. Now he stays a soldier; and who is one of those already,
 * from an old save, is an old man like any other. (0x443389, each time somebody ages) */
uint32_t bb_aged(uint32_t o) {                             /* his marks */
    enum { FIGHTER = 0x200000, OLD_MAN = 11, OLD_WOMAN = 12, OLD = 0x58 };
    uint8_t k = MEM8(o + 0xF4);
    if ((MEM32(o + 0x9C) & FIGHTER) && MEM8(o + 0xCE) >= OLD) {
        if (k == OLD_MAN || k == OLD_WOMAN) MEM32(o + 0x9C) &= ~(uint32_t)FIGHTER;      /* not mission 26's young witch */
        else MEM8(o + 0xCE) = OLD - 1;
    }
    return MEM32(o + 0x9C);
}
/* ---- the gate and the cow ----
 * Gates are for people: before a way is looked for, for a cow or a beast, all of them
 * are made walls (0x435270), and they open for nobody but a villager. So a cow that
 * was led stayed outside, or looked for a way round, and mission 18, where she has to
 * go in to the healer, could hardly be won. Now a cow that is led goes through. */
int bb_led(uint32_t o) { return MEM8(o + 0xD4) == COW && MEM8(o + 0xF2) == LED && MEM32(o + 0x14); }      /* 0x441A39, 0x441A90 */
void bb_bump(void) {                                       /* 0x449ADD: ecx has come to the square of the first argument */
    uint32_t cow = g_ecx, gate = ARG(0);
    if (bb_led(cow) && MEM8(gate + 0xD4) == 169 && MEM8(gate + 0xF2) == 0x5F) {
        uint32_t open = 0x61, creak = MEM32(0x484320);
        guest(sub_00454ED0, gate, 1, &open);
        guest(sub_00453AB0, gate, 1, &creak);
        MEM8(gate + 0xF5) = 24;
        guest(sub_00437EE0, gate, 0, NULL);
    }
    g_ecx = cow;
    sub_00448D70();
}
/* ---- mission 12 ----
 * He who is to be freed is one of the player's, and so "one of the player's people is
 * at the prison" was true of himself. (0x423326) */
int bb_rescuer(uint32_t o) {
    enum { MISSION12_BOMBER = 730 };
    return !(MEM8(0x5E5CC3) == 12 && id_of(o) == MISSION12_BOMBER && MEM8(o + 0xF4) == 17 && !battle_on() && !quick_on());
}
/* ---- the hungry ----
 * Whoever looks for something to eat (0x446110) went to the nearest egg or to the
 * nearest building with anything in it, a well too: they drank and paid there, again
 * and again, with bread and eggs waiting, and starved. Now it is a bakery or a farm;
 * a brewery, whose ale hardly feeds, only where there is nothing better. */
uint32_t bb_larder(uint32_t o) {                           /* its stock, if that is food */
    enum { BAKERY = 7, BREWERY = 9, FARM = 18 };
#define KIND_OF(o) MEM8(0x6638C7 + 914 * MEM8((o) + 0xD4))
    uint32_t have = MEM32(o + 0x38);
    if (!have) return 0;
    uint8_t kind = KIND_OF(o);
    if (kind == BAKERY || kind == FARM) return have;
    if (kind != BREWERY) return 0;
    for (uint32_t q = MEM32(0x554F98); q; q = MEM32(q + 4)) if (MEM8(q + 0xF7) == MEM8(o + 0xF7)) {
        if (MEM8(q + 0xD4) == 111 && MEM8(q + 0xF2) == 0x5C) return 0;       /* an egg */
        uint8_t k = KIND_OF(q);
        if ((k == BAKERY || k == FARM) && MEM32(q + 0x38) && MEM16(MEM32(q + 0x38))) return 0;
    }
    return have;
#undef KIND_OF
}
/* ---- where a load goes ----
 * Whoever carried wheat or milk took it to the nearest bakery or farm (0x446880), a full
 * one too, and there it was lost. Now it goes to the nearest with room for all of it,
 * what others are bringing counted, else to the one with the most room. (0x442DE3) */
static int store_room(uint32_t q, uint32_t who, int load, int brings) {
    int room = STORE_HOLDS - MEM16(MEM32(q + 0x38));
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (o != who && MEM32(o + 0x18) == q && MEM8(o + 0xD4) == 103 && MEM8(o + 0xFB) == load && !gone(o)) room -= brings;
    return room;
}
uint32_t bb_store(uint32_t who, uint32_t nearby) {
    enum { WHEAT = 6, MILK = 0x13 };
    int load = MEM8(who + 0xFB), type = load == WHEAT ? STORE_BAKERY : STORE_FARM, brings = load == WHEAT ? 3 : 4;
    if (!nearby || (load != WHEAT && load != MILK) || MEM8(nearby + 0xD4) != type || !MEM32(nearby + 0x38)) return nearby;
    int most = store_room(nearby, who, load, brings), best = 0;
    if (most >= brings) return nearby;
    uint32_t to = nearby;
    if (most < 0) most = 0;
    for (uint32_t q = MEM32(0x554F98); q; q = MEM32(q + 4)) {
        if (q == nearby || MEM8(q + 0xD4) != type || MEM8(q + 0xF7) != MEM8(who + 0xF7) || !MEM32(q + 0x38) || gone(q)) continue;
        int room = store_room(q, who, load, brings), dx = MEM8(q + 0xD8) - MEM8(who + 0xD8), dy = MEM8(q + 0xD9) - MEM8(who + 0xD9), way = dx * dx + dy * dy;
        if (room > brings) room = brings;
        if (room > most || (room == most && to != nearby && way < best)) most = room, best = way, to = q;
    }
    if (g_net_log && to != nearby) fprintf(stderr, "[store] tick %u: %u takes load %d to %u,%u, not %u,%u\n", MEM32(0x4842C4), id_of(who), load, MEM8(to + 0xD8), MEM8(to + 0xD9), MEM8(nearby + 0xD8), MEM8(nearby + 0xD9));
    return to;
}
/* ---- expectant mothers ----
 * From the day a child is on the way until it is born, most of a season, she stays in
 * her hut. She looked for food and water like anybody, but could not go there, and who
 * was hungry on the first day starved beside full bakeries. Now it is brought to her:
 * from where she would have gone, at the same price, and only if there is any. */
static void buy(uint32_t she, uint32_t from, uint32_t kind) {     /* over the counter, as if she stood there (0x441FC0) */
    uint32_t a[2] = { from, kind }, was = MEM32(she + 0x2C);
    MEM32(she + 0x2C) = from;
    guest(sub_00441FC0, she, 2, a);
    MEM32(she + 0x2C) = was;
    if (!MEM16(MEM32(from + 0x38))) guest(sub_00437EE0, from, 0, NULL);      /* it looks empty now */
}
static void buy_egg(uint32_t she, uint32_t hen) {                 /* as 0x44095C does it */
    enum { EGG = 5 };
    uint32_t p = MEM8(she + 0xF7), price = MEM16(0x55500Au + 0xD00 * p + 2 * EGG), food = 32 + dice(12), pay[2] = { p, price }, show[2] = { she, price }, snd = MEM32(0x5C78E4);
    guest(sub_00453A80, she, 1, &snd);
    guest(sub_00454280, she, 1, &food);
    state(hen, 0);
    MEM8(hen + 0xF5) = 20;
    guest(sub_00437EE0, hen, 0, NULL);
    guest(sub_0041AEF0, 0x554FB8, 2, pay);
    MEM32(she + 0x96) -= price;
    if (p == LOCAL) guest(sub_0041E180, 0x5EACA8, 2, show);
    MEM32(0x555C38u + 0xD00 * p)++;
    MEM32(0x555C2Cu + 0xD00 * p) += price;
}
static void dip(uint32_t she, uint32_t pond) {                    /* a pond costs nothing (0x440C51) */
    uint32_t a[4] = { MEM8(pond + 0xD8), MEM8(pond + 0xD9), 0x2D, 1 }, drink = 0x30, snd = MEM32(0x5E474C);
    guest(sub_00453A80, she, 1, &snd);
    MEM8(pond + 0x101) = 0;
    guest(sub_00421A80, 0x5E470C, 4, a);
    guest(sub_004542D0, she, 1, &drink);
}
static void expecting(uint32_t she) {
    enum { WANTS = 0x60, WELL = 1, BAKERY = 7, BREWERY = 9, FARM = 18, HEN = 111, LAID = 0x5C, POND = 144 };
    uint32_t p = MEM8(she + 0xF7), at, best = 0;
    int food = MEM8(she + 0x100), drink = MEM8(she + 0x101), least = 1 << 20;
    if (food < WANTS && (at = ask(sub_00446110, she, 0, NULL)) != 0) {       /* the nearest, with bb_larder */
        if (MEM8(at + 0xD4) == HEN) buy_egg(she, at);
        else buy(she, at, MEM8(0x6638C7 + 914 * MEM8(at + 0xD4)));
        drink = MEM8(she + 0x101);         /* milk is both */
    }
    if (drink >= WANTS) return;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xF7) == p && !gone(o)) {
        uint32_t kind = MEM8(0x6638C7 + 914 * MEM8(o + 0xD4));
        int pond = MEM8(o + 0xD4) == POND && MEM8(o + 0x101) == 3 && !MEM8(o + 0xEA);
        int sold = (kind == WELL || kind == BREWERY) && MEM32(o + 0x38) && MEM16(MEM32(o + 0x38));
        int d = away(she, o) + (kind == BREWERY ? 1000 : 0);      /* ale only where there is nothing else */
        if ((pond || sold) && d < least) least = d, best = o;
    }
    if (!best) return;
    if (MEM8(best + 0xD4) == POND) dip(she, best);
    else buy(she, best, MEM8(0x6638C7 + 914 * MEM8(best + 0xD4)));
}
/* ---- sent somewhere, and then forgotten ----
 * Whoever was sent somewhere was told to stand still there as well (0x43FB1E), and that
 * order keeps from looking for food too: a villager sent for a walk stood until she
 * starved, unless the hand button was pressed. Now it wears off for villagers and
 * builders: at once when one is hungry or thirsty, else after a few seconds, longer
 * while they are chosen. The hand button's own order wears off too, after two minutes
 * or with hunger or thirst: it is easily pressed on one who was free already. */
#define SENT(o) MEM8((o) + 0x137)          /* squad.c's REST, which only soldiers use */
enum { BY_HAND = 0x20, WAIT_HAND = 89, BY_HAND_OLD = 0xF0, WALKED = 0xA0, EACH_WAIT = 32, WAIT = 5, WAIT_CHOSEN = 19 };      /* in 32 steps, a second and a third */
static int worker(uint32_t o) { uint8_t j = MEM8(o + 0xF4); return MEM8(o + 0xD4) == 103 && !(MEM32(o + 0x9C) & 0x200000) && (j == 1 || j == 2 || j == 4); }
void build_sent(uint32_t o, int by_hand) { if (worker(o)) SENT(o) = by_hand ? BY_HAND : WALKED; }
static void back_to_work(uint32_t o) {
    uint32_t p = MEM8(o + 0xF7), b = BLOCK(p);
    if (SENT(o) == BY_HAND_OLD) SENT(o) = BY_HAND;
    int hungry = MEM8(o + 0x100) < 0x60 || MEM8(o + 0x101) < 0x60, chosen = 0, hand = SENT(o) >= BY_HAND && SENT(o) <= BY_HAND + WAIT_HAND, walked = SENT(o) >= WALKED && SENT(o) <= WALKED + WAIT_CHOSEN;      /* else from an older save */
    if (MEM8(o + 0xFC) != STAND || !(hungry || walked || hand)) return;
    if (MEM8(o + 0xF2) || MEM8(o + 0xF6) || MEM32(o + 0x18) || MEM8(o + 0xFB) == 13 || MEM32(o + 0x6E) || MEM32(o + 0x72) || (MEM8(o + 0x11D) && MEM8(o + 0xF1) < MEM8(o + 0xF0))) return;
    if (MEM32(b + 0x44) != 1) return;                          /* a person's village */
    for (uint32_t c = MEM32(0x554F98); c; c = MEM32(c + 4)) if (bb_led(c) && MEM32(c + 0x14) == o) return;
    for (uint32_t i = 0; i < MEM8(b + 0x451) && i < 32; i++) chosen |= MEM32(b + 0x452 + 4 * i) == id_of(o);
    if (!hungry && SENT(o) < (hand ? BY_HAND + WAIT_HAND : WALKED + (chosen ? WAIT_CHOSEN : WAIT))) { SENT(o)++; return; }
    SENT(o) = 0;
    MEM8(o + 0xFC) = 0;                                        /* as the button does it */
}
/* ---- the dead, and those who killed them ----
 * By day a priest goes to the nearest body within twenty squares, to bury it (0x446CB0), and never
 * asked who stands there: he walked up to the enemies, ran from them, and came back. A body with an armed
 * enemy or a beast within ten squares is left alone until they are gone; and he turns
 * round when they come while he is on his way, unless he is chosen: then he does as he is told. */
enum { BODY = 58, HOLY = 3, GRAVE = 10 };
int bb_unsafe(uint32_t body, uint32_t priest) {
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
        uint32_t t = MEM8(o + 0xD4);
        if ((t != 103 && t != 104) || MEM32(o + 0x9C) & 0x2001000 || (int16_t)MEM16(o + 0xA0) <= 0) continue;
        if (t == 103 && (!(MEM32(o + 0x9C) & 0x200000) || !MEM8(o + 0xF3))) continue;       /* a priest has the soldiers' mark, and no weapon */
        if (battle_team(MEM8(o + 0xF7)) == battle_team(MEM8(priest + 0xF7))) continue;
        if (abs(MEM8(o + 0xD8) - MEM8(body + 0xD8)) <= GRAVE && abs(MEM8(o + 0xD9) - MEM8(body + 0xD9)) <= GRAVE) return 1;
    }
    return 0;
}
void build_priests(void) {
    uint32_t tick = MEM32(0x4842C4);
    for (uint32_t o = MEM32(0x554F98), next; o; o = next) {
        next = MEM32(o + 4);
        if (MEM8(o + 0xD4) != 103 || MEM8(o + 0xF4) != HOLY || (tick + (o - MEM32(0x553F90)) / 314) % 8) continue;
        uint32_t body = MEM32(o + 0x18), p = MEM8(o + 0xF7);
        if (!body || MEM8(body + 0xD4) != BODY || MEM8(o + 0xF2) || !MEM8(o + 0x11D) || (int16_t)MEM16(o + 0xA0) <= 0 || MEM32(o + 0x9C) & 0x1001000) continue;
        if (p < 8 && MEM8(o + 0x12D) >> p & 1) continue;
        if (bb_unsafe(body, o)) { uint32_t a[3] = { MEM8(o + 0xD8), MEM8(o + 0xD9), 0 }; guest(sub_0043FAE0, o, 3, a); }      /* 0: he keeps his order to bury */
    }
}
/* ---- the demon that stands guard ----
 * Whoever fights calls all of his village within ten squares to help (0x445FF0),
 * and never asked who they are. In mission 11 a demon of Bearton stands in the
 * south until the magic key is taken: a raid that was met near it brought it
 * along. One that is to stay (0x400000) and cannot be hurt (0x800000) waits for
 * the script, which sets it loose, or for whoever comes in its own sight. */
int bb_sleeper(uint32_t o) { return MEM8(o + 0xD4) == 104 && (MEM32(o + 0x9C) & 0xC00000) == 0xC00000; }
/* ---- who is shut in by houses ----
 * Who has built a house stands in its door when it is done. With another built right up to that door
 * there is no free square beside them: they stood there until they starved. They get out
 * at the nearest open square with a way to their flag. Only who stands on a house's own square:
 * within a fence or a wall the ground is free, and they stay there. */
static void let_out(uint32_t o) {
    enum { FAR_OUT = 12 };
    int x = MEM8(o + 0xD8), y = MEM8(o + 0xD9);
    uint32_t p = MEM8(o + 0xF7), best = 0;
    if (p > 3 || !MEM32(BLOCK(p)) || MEM32(o + 0x28) || MEM32(o + 0x2C) || MEM8(o + 0xF2) || MEM8(o + 0xF6) || MEM8(o + 0xFB) || MEM32(o + 0x9C) & 0x3001000) return;
    if (x < 2 || y < 2 || x > 189 || y > 189 || !MEM8(CELL(x, y) + 6)) return;
    for (int i = 0; i < 9; i++) if (i != 4 && !bars(x + i % 3 - 1, y + i / 3 - 1)) return;
    uint32_t flag = MEM32(0x553F90) + 314u * MEM32(BLOCK(p));
    for (int r = 2; r <= FAR_OUT && !best; r++) {
        int least = 1 << 30;
        for (int v = y - r; v <= y + r; v++) for (int u = x - r; u <= x + r; u++) {
            int d = (u - x) * (u - x) + (v - y) * (v - y);
            if ((abs(u - x) != r && abs(v - y) != r) || d >= least || bars(u, v) || !bb_reaches(o, u, v, MEM8(flag + 0xD8), MEM8(flag + 0xD9))) continue;
            least = d; best = (uint32_t)(u << 8 | v);
        }
    }
    if (!best) return;
    uint32_t a[2] = { best >> 8, best & 255 };
    guest(sub_0043F970, o, 2, a);
}
/* ---- the invisible ----
 * Whoever saws or breaks stone at a site keeps its pile at +0x14, and marks that as used up
 * when done. An enemy who picked them out (0x4473A0) wrote himself there, so he was the one
 * marked: with a pile's action nobody has a picture, and the pile stayed taken for good. Now
 * what somebody has in hand is left alone, a body a priest carries too. (0x447491, 0x44749C) */
int bb_in_hand(uint32_t o) { uint32_t q = MEM32(o + 0x14); return q && MEM8(q + 0xD4) != 103 && MEM8(q + 0xD4) != 104; }
static void unseen(void) {                 /* and for games saved with it */
    enum { PILE = 0x3C, PILES = 0x42, EACH = 64 };
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
        uint8_t t = MEM8(o + 0xD4), a = MEM8(o + 0xF2);
        if (a < PILE || a > PILES || gone(o)) continue;
        if (t == 103) { state(o, 0); guest(sub_00437EE0, o, 0, NULL); continue; }
        if (t < 114 || t > 116 || (a != 0x3C && a != 0x3E && a != 0x41) || (MEM32(0x4842C4) + id_of(o)) % EACH) continue;
        uint32_t q = MEM32(0x554F98);
        while (q && !(MEM8(q + 0xD4) == 103 && MEM32(q + 0x14) == o && MEM8(q + 0xF2) >= 9 && MEM8(q + 0xF2) <= 11 && !gone(q))) q = MEM32(q + 4);
        if (!q) state(o, 0);               /* nobody works on it */
    }
}
void build_mothers(void) {                 /* after each step of the world, in the story too */
    uint32_t lost = g_hopeless;
    g_hopeless = 0;
    if (MEM32(G_MODE) != 2) return;
    unseen();
    if (lost && !gone(lost)) take(lost);
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4))
        if ((MEM32(0x4842C4) + id_of(o)) % EACH_WAIT == 0 && MEM8(o + 0xF7) < 4 && worker(o) && !gone(o) && MEM8(0x5E5CC3) != 18) back_to_work(o);
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4))
        if (MEM8(o + 0xD4) == 103 && (MEM32(0x4842C4) + id_of(o)) % 64 == 0 && !gone(o) && (int16_t)MEM16(o + 0xA0) > 0) let_out(o);
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4))
        if (MEM8(o + 0xD4) == 103 && MEM8(o + 0x108) && (MEM32(0x4842C4) + id_of(o)) % 64 == 0 && MEM8(o + 0xF7) < 4 && !gone(o) && (int16_t)MEM16(o + 0xA0) > 0) expecting(o);
}
/* ---- couples ---- */
/* A woman with a hut takes a man (0x4464B0), and several may have the same one: so
 * a village with few men still grows, and that stays. But she took the last on the
 * list, though he lived with another and somebody else was single, and the one he
 * left, or who outlived him, kept his name for ever and never looked again. */
static int sex_of(uint32_t o) { return MEM8(0x5E5EFFu + 292u * MEM8(o + 0xF4)); }
/* May he be a father, as the game has it? A village man, a builder and a tax man may, a fighter may not. */
int build_man(uint32_t o) { return MEM8(o + 0xD4) == 103 && sex_of(o) == 1 && !gone(o) && !(MEM32(o + 0x9C) & 0x200000); }
/* Whom she may take, as the game asks it, and who has nobody. */
static int single(uint32_t o, uint32_t p) {
    return build_man(o) && MEM8(o + 0xF7) == p && !MEM32(o + 0x30);
}
/* Before she thinks of him (0x442CD2): is he still hers? */
void bb_couple(uint32_t she) {
    uint32_t he = MEM32(she + 0x30), p = MEM8(she + 0xF7);
    if (!he || MEM8(she + 0xD4) != 103 || sex_of(she) != 2 || MEM8(she + 0xF2) || MEM8(she + 0xF6)) return;
    int lost = gone(he) || MEM8(he + 0xD4) != 103 || MEM8(he + 0xF7) != p;
    if (!lost) {
        if (MEM32(he + 0x30) == she || MEM8(he + 0xF6)) return;      /* he is, or is busy just now */
        lost = sex_of(he) != 1;
        for (uint32_t o = MEM32(0x554F98); o && !lost; o = MEM32(o + 4)) lost = single(o, p);
        if (!lost) return;      /* nobody else to be had: they share him, as ever */
    }
    MEM32(she + 0x30) = 0;
}
/* When a woman wants a child the game calls her man home from anywhere, and what he was
 * told is forgotten; only while he was chosen it let him be. So those who took mission
 * 18's cow to the healer turned back again and again. Now she does not call him while he
 * leads a cow or a prisoner, is on his way to where he was sent, or stands where he was
 * told to, far from home. In that mission only: elsewhere it is as in 1997.
 * And her wish, 64 and up to 100 more, always outdid hunger and thirst, 96 at most: a starving
 * man was called back on his way to an egg, again and again. Now it waits, everywhere, while
 * either of them is so hungry or thirsty that it begins to hurt. (0x442D4C) */
static int in_need(uint32_t o) { enum { NEED = 0x20 }; return MEM8(o + 0x100) < NEED || MEM8(o + 0x101) < NEED; }
/* Is it night, for one who may look for food, water or a church? By night nobody did: a
 * woman dying of thirst beside a well went home to bed. Now those in need still do. (0x442C8C) */
uint32_t bb_dark(uint32_t o) { return in_need(o) ? 0 : MEM32(0x484288); }
/* His respect for the law, which below 32 sends him to church. That wish is 96 less the law, and so
 * are hunger and thirst: a thief with none left went to church before he ate or drank, and as hunger
 * makes people unhappy, and that makes them worse, he starved between church and prison with food and
 * water in the village. Now church waits while he is in need and something for it is to be had. (0x442CBD) */
uint32_t bb_law(uint32_t o, uint32_t found) { return found && in_need(o) ? 0xFF : MEM8(o + 0x10D); }
void bb_call(void) {
    enum { AFIELD = 16 };
    uint32_t he = ARG(0), home = MEM32(g_ecx + 0x1C);
    int busy = MEM8(he + 0xFB) == 13;
    if (in_need(he) || in_need(g_ecx)) { RET(0, 2); return; }
    if (MEM8(0x5E5CC3) != 18 || battle_on() || quick_on()) { sub_00446300(); return; }
    if (MEM8(he + 0xFC) == STAND && MEM8(he + 0xF7) != 4) {
        if (MEM8(he + 0x11D) && MEM8(he + 0xF1) < MEM8(he + 0xF0)) busy = 1;
        else if (home && (abs(MEM8(he + 0xD8) - MEM8(home + 0xD8)) > AFIELD || abs(MEM8(he + 0xD9) - MEM8(home + 0xD9)) > AFIELD)) busy = 1;
    }
    for (uint32_t o = MEM32(0x554F98); o && !busy; o = MEM32(o + 4)) busy = bb_led(o) && MEM32(o + 0x14) == he;
    if (busy) { RET(0, 2); return; }
    sub_00446300();
}
/* No more children were wanted in a village of 40, its soldiers counted too. Now there
 * is no such end for a person's village, nor in Quick Play and battles for any; homes
 * still have to be there (0x442D32), and a little of the 5000 things there is room for
 * on the land is kept free, for without any the game looks for a place for ever. In
 * the story the enemies keep their 40. (0x442D36) */
uint32_t bb_many(uint32_t block) {
    enum { MOST = 40, THINGS = 4500 };
    uint32_t n = MEM16(block + 0x14C), things = 0;
    if (n < MOST || !(battle_on() || quick_on() || MEM32(block + 0x44) == 1)) return n;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) things++;
    return things < THINGS ? 0 : n;
}
/* Of those she may take (0x446557), one who is single before one who is not. */
uint32_t bb_suitor(uint32_t best, uint32_t o) { return best && !MEM32(best + 0x30) && MEM32(o + 0x30) ? best : o; }
/* A home is a hut, or a cabin: the game asks only for the first. */
uint32_t bb_home(uint32_t o) { return battle_on() && lodge(o, M_CABIN) ? 2 : MEM8(o + 0xD4); }
/* Who lives there already: a hut has one woman, whom a man joins; a cabin two. */
uint32_t bb_room(uint32_t home) { return battle_on() && lodge(home, M_CABIN) ? women_of(home) >= 2 : MEM32(home + 0x20); }
/* At how many people a village wants no more children for want of huts: the game asks
 * that half of them are fewer than its huts and one (0x442D32). Finished huts count,
 * empty or not, and cabins do not; soldiers and children are people too. */
int build_limit(uint32_t p) {
    int huts = MEM16(0x554FBC + 0xD00 * p + 0x82);
    return huts ? 2 * huts + 2 : 0;
}
static uint32_t house_of(uint32_t p, int mark) {
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (lodge(o, mark) && MEM8(o + 0xF7) == p && !gone(o)) return o;
    return 0;
}
/* What a brewer brings to the brewery: twice as much in a village with a pub. */
uint32_t bb_brew(uint32_t brewery) { return cut_on() && house_of(MEM8(brewery + 0xF7), M_PUB) ? 8 : 4; }
/* Every 256 steps, as often as the game reckons how they are. */
static void lodgers(uint32_t o) {
    uint32_t p = MEM8(o + 0xF7), home = MEM32(o + 0x1C);
    if (p > 3 || (int16_t)MEM16(o + 0xA0) <= 0) return;
    if (house_of(p, M_PUB)) { uint32_t a[2] = { 4, MEM8(o + 0x112) < 0xC8 ? 3 : 0 }; guest(sub_004540A0, o, 2, a); }      /* and how happy they can be */
    if (home && lodge(home, M_CABIN)) {
        uint32_t a[2] = { (uint32_t)-3, 0 };
        guest(sub_00454140, o, 2, a);      /* respect for the law: when it is low they steal and worse */
        if (!MEM8(o + 0x11E) && !dice(60)) MEM8(o + 0x11E) = 1;
    }
}
/* The castle: whoever is sent there stays in, and nothing happens to them until
 * it falls or they are called out. The state is one the game leaves alone. */
enum { JOB_SHELTER = 98, BEDS = 20, AT_EASE = 0x73 };
int bb_safe(uint32_t o) { return battle_on() && MEM8(o + 0xD4) == 103 && TRIED(o) == SHELTERED && MEM32(o + 0x28) && lodge(MEM32(o + 0x28), M_CASTLE); }
static int guests(uint32_t castle) {
    int n = 0;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 103 && TRIED(o) == SHELTERED && MEM32(o + 0x28) == castle && !gone(o)) n++;
    return n;
}
static void outside(uint32_t who, uint32_t castle) {       /* and away from the door */
    uint32_t t = TYPE(LODGE), a[2] = { (uint8_t)(MEM8(castle + 0xD8) + MEM8(t + 0x36E) + dice(5) - 2), (uint8_t)(MEM8(castle + 0xD9) + MEM8(t + 0x372) + 2 + dice(3)) };
    TRIED(who) = 0;
    state(who, 0);
    MEM8(who + 0xF6) = 0;
    guest(sub_0043FB50, who, 2, a);
}
uint32_t bb_arrive(uint32_t who, uint32_t at) {
    if (!battle_on() || !lodge(at, M_CASTLE)) return bb_home(at);
    if (cut_on() && MEM8(who + 0xF6) == JOB_SHELTER && MEM32(who + 0x28) == at && MEM8(at + 0xF7) == MEM8(who + 0xF7)) {
        if (guests(at) >= BEDS) { if (MEM8(who + 0xF7) == LOCAL) line("The castle is full: twenty fit in"); outside(who, at); }
        else {
            MEM32(who + 0x6E) = MEM32(who + 0x72) = MEM32(who + 0x7A) = MEM32(who + 0x7E) = 0;
            state(who, AT_EASE);
            TRIED(who) = SHELTERED;
        }
    }
    return 0;
}
static void sheltered(uint32_t o, uint32_t k) {
    uint32_t castle = MEM32(o + 0x28);
    if (!castle || gone(castle) || !lodge(castle, M_CASTLE)) { TRIED(o) = 0; if (MEM8(o + 0xF2) == AT_EASE) state(o, 0); return; }
    if (MEM8(o + 0xF2) != AT_EASE || MEM8(o + 0xF6)) {      /* hunger or boredom would have them walk off */
        MEM8(o + 0xF6) = 0;
        MEM8(o + 0xF1) = MEM8(o + 0xF0);
        MEM32(o + 0x18) = MEM32(o + 0x6E) = MEM32(o + 0x72) = MEM32(o + 0x7A) = MEM32(o + 0x7E) = 0;
        state(o, AT_EASE);
    }
    if (k % 64) return;                    /* it has stores of its own */
    if (MEM8(o + 0x100) < 0x40) MEM8(o + 0x100) = 0x40;
    if (MEM8(o + 0x101) < 0x40) MEM8(o + 0x101) = 0x40;
}
/* Those p has chosen go in; with nobody chosen all who are inside come out. */
static void shelter_do(uint32_t p, uint32_t castle) {
    uint32_t b = BLOCK(p), a[2] = { JOB_SHELTER, 0 }, go[2] = { castle, 1 };
    if (!cut_on() || gone(castle) || MEM8(castle + 0xF7) != p || !lodge(castle, M_CASTLE)) return;
    int n = MEM8(b + 0x451) > 32 ? 32 : MEM8(b + 0x451), sent = 0;
    for (int i = 0; i < n; i++) {
        uint32_t id = MEM32(b + 0x452 + 4 * (uint32_t)i), who = id < 5000 ? obj(id) : 0;
        if (!who || MEM8(who + 0xD4) != 103 || MEM8(who + 0xF7) != p || gone(who) || (int16_t)MEM16(who + 0xA0) <= 0 || TRIED(who) == SHELTERED || MEM8(who + 0xF2) == AT_EASE) continue;
        PREY(who) = 0; TRIED(who) = 0;
        guest(sub_0043F740, who, 2, a);    /* leaves what it did */
        MEM8(who + 0xF6) = JOB_SHELTER;
        guest(sub_0043FD10, who, 2, go);
        sent++;
    }
    if (sent) return;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 103 && TRIED(o) == SHELTERED && MEM32(o + 0x28) == castle && !gone(o)) outside(o, castle), sent++;
    if (p == LOCAL) { char s[60]; sprintf(s, sent ? "%d come%s out of the castle" : "Nobody is in the castle: choose villagers, then click it", sent, sent == 1 ? "s" : ""); line(s); }
}
int build_guests(uint32_t o) { return cut_on() && lodge(o, M_CASTLE) ? guests(o) : -1; }
/* The names under the pointer: the type's, which is another's for these. */
static uint32_t g_named;
uint32_t bb_named(uint32_t o) { return g_named = o; }
uint32_t bb_name(uint32_t name) { int i = battle_on() && g_named ? guise_of(g_named) : -1; return i < 0 ? name : TYPE(k_guise[i].bar); }
/* The game draws the cabin's type plainly and its site not at all. Also: which
 * of its pictures a worm shows. 1: that was all. */
int bb_lodge_draw(uint32_t o) {
    uint32_t t = MEM8(o + 0xD4), a[4] = { MEM32(o + 0x120), MEM32(o + 0x124), 0, 1 };
    if (!battle_on()) return 0;
    if (t == WORM && MEM32(0x5C9508)) { static const uint8_t look_[4] = { 1, 2, 4, 3 }; MEM32(MEM32(0x5C9508) + 0x50) = look_[MEM8(o + 0xE5) >> 6]; return 0; }
    if (t == BREEDER && MEM8(o + 0xF2) == 0x19 && MEM32(0x553E84)) {      /* it climbs out: three pictures, then six for each way */
        uint32_t i = MEM8(o + 0xF9) / 3;
        a[2] = i < 3 ? i : i > 8 ? 27 : i + 6u * (MEM8(o + 0xE5) >> 6);
        guest(sub_0042FD90, MEM32(0x553E84), 4, a);
        return 1;
    }
    if (t != LODGE && t != CABIN) return 0;
    int m = MARK(o), pub = m == M_PUB, castle = m == M_CASTLE, hurt_ = !castle && MEM16(o + 0xA0) * 2 < MEM16(o + 0xA2);
    uint32_t pic = pub ? pub_pic() : MEM32(castle ? 0x604674 : 0x6A9944);
    if (!pic) return 0;
    if (t == CABIN) {
        if (MEM8(o + 0xF2) != 0x43) return 0;
        a[2] = castle ? 1 : 2;
        guest(sub_0042FD90, pic, 4, a);
        return 1;
    }
    a[2] = (uint32_t)hurt_;
    guest(sub_0042FD90, pic, 4, a);
    if (castle) return 1;
    if (MEM32(0x484288)) { int i = pub ? PUB_NIGHT : CABIN_NIGHT; a[2] = 0; if (pic_is(i)) guest(sub_0042FD90, g_pic[i], 4, a); }
    else if (MEM32(o + 0x9C) & 0x20000) {
        a[2] = (uint32_t)(pub ? 2 * hurt_ : hurt_);
        pic = pub ? pic_is(PUB_DOOR) ? g_pic[PUB_DOOR] : 0 : MEM32(0x5F90FC);
        if (pic) guest(sub_0042FD90, pic, 4, a);
    }
    if (m == M_CABIN && MEM8(o + 0xF9) && MEM32(0x5C778C)) {      /* the cradle beside it */
        a[0] -= 0x91; a[2] = MEM8(o + 0xF9) - 1u;
        guest(sub_0042FD90, MEM32(0x5C778C), 4, a);
    }
    return 1;
}
/* ---- the egg and its worms ----
 * All there, and nothing laid the egg: it cracks, and out of the broken shell a
 * worm climbs, four ways, and digs itself in. The worm goes a square at a time,
 * dirt heaped up behind it, and turns where something stands. In the makers'
 * version a zombie came out in the end, and the worm killed whoever it touched,
 * its own side too. Here it looks for the enemy, and bites three times. */
enum { CRACK = 34, W_REST = 0x1A, W_CLIMB = 0x19, W_EVERY = 400, W_MOST = 3, W_LIFE = 110, W_FAR = 60, W_BITES = 3, W_STEPS = 27 };
static const int8_t k_wx[4] = { 0, -1, 0, 1 }, k_wy[4] = { 1, 0, -1, 0 };
static int solid(uint32_t o, int way) { int x = MEM8(o + 0xD8) + k_wx[way], y = MEM8(o + 0xD9) + k_wy[way]; return x < 3 || y < 3 || x > 188 || y > 188 || MEM8(CELL(x, y) + 6); }
static void breeder(uint32_t o, uint32_t k) {
    uint32_t q;
    int n = 0;
    MEM8(o + 0xF5) = 2;                    /* the game's own turn does not come */
    if (MARK(o) != MARKED) { MARK(o) = MARKED; SPRAY(o) = 0; MEM16(o + 0xA0) = MEM16(o + 0xA2) = MEM16(o + 0xA4) = 200; }
    if (SPRAY(o) < CRACK) {                /* the egg */
        MEM8(o + 0xF2) = 0;
        MEM8(o + 0xF9) = (uint8_t)(SPRAY(o) < 4 ? 0 : SPRAY(o) - 4);
        if (k % 8 == 0) { SPRAY(o)++; guest(sub_00437EE0, o, 0, NULL); }
        return;
    }
    if (SPRAY(o) == CRACK) {
        MEM8(o + 0xF2) = W_REST;
        if (k % W_EVERY || !(q = nearest(o, W_FAR, 0))) return;
        for (uint32_t w = MEM32(0x554F98); w; w = MEM32(w + 4)) if (MEM8(w + 0xD4) == WORM && MEM8(w + 0xF7) == MEM8(o + 0xF7) && !gone(w)) n++;
        if (n >= W_MOST) return;
        int way = toward(o, q, 4);
        for (n = 0; n < 4 && (way < 0 || solid(o, way)); n++) way = (way + 1) & 3;
        if (n == 4) return;
        MEM8(o + 0xE5) = (uint8_t)(way * 0x40);
        MEM8(o + 0xF9) = 0;
        SPRAY(o)++;
    }
    MEM8(o + 0xF2) = W_CLIMB;
    guest(sub_00437EE0, o, 0, NULL);
    if (k % 2 || ++MEM8(o + 0xF9) < W_STEPS) return;
    int way = MEM8(o + 0xE5) >> 6;
    uint32_t a[5] = { MEM8(o + 0xF7), WORM, MEM32(o + 0x62) + (uint32_t)(k_wx[way] * 0x10000), MEM32(o + 0x66) + (uint32_t)(k_wy[way] * 0x10000), MEM32(o + 0x6A) };
    uint32_t w = ask(sub_00433BA0, 0x553F90, 5, a);
    if (w) MEM8(w + 0xE5) = MEM8(o + 0xE5), MEM8(w + 0xE9) = W_LIFE;
    SPRAY(o) = CRACK;
    MEM8(o + 0xF2) = W_REST;
}
static void worm(uint32_t o, uint32_t k) {
    (void)k;
    if (MEM8(o + 0xF5)) return;            /* it goes on when this is 0 */
    uint32_t q = nearest(o, W_FAR + 20, 0);
    if (q && away(o, q) <= 1) {
        hurt(q, 60 + dice(40));
        if (g_net_log && g_test_build) fprintf(stderr, "[test] worm %u at %u,%u bites %u of %u, kind %u: %d left\n", id_of(o), MEM8(o + 0xD8), MEM8(o + 0xD9), id_of(q), MEM8(q + 0xF7), MEM8(q + 0xF4), (int16_t)MEM16(q + 0xA0));
        if (++SPRAY(o) >= W_BITES) { take(o); return; }
    }
    int way = q && dice(4) ? toward(o, q, 4) : -1;
    if (way >= 0 && !solid(o, way)) MEM8(o + 0xE5) = (uint8_t)(way * 0x40);
    if (solid(o, 0) && solid(o, 1) && solid(o, 2) && solid(o, 3)) take(o);      /* the game would look for a way for ever */
}
int bb_worm(void) { return battle_on(); }  /* its touch is not death */
/* m as the game's orders are: +4 the player, from +5 on what it is about. */
int build_order_ok(const uint8_t* m) {
    uint32_t id;
    switch (m[0]) {
    case ORDER_BUILD: return m[5] < 232 && COST(m[5]) && m[6] < 192 && m[7] < 192;
    case ORDER_CLEAR: case ORDER_PATH: return m[5] < 192 && m[6] < 192;
    case ORDER_REMOVE: memcpy(&id, m + 6, 4); return id < 5000 || id == 0xFFFFFFFFu;
    case ORDER_TRAIN: case ORDER_SHELTER: memcpy(&id, m + 6, 4); return id < 5000;
    case ORDER_KILL: return (m[6] | m[7] << 8) < 5000 && (m[8] | m[9] << 8) < 5000;
    }
    return 0;
}
void build_order(const uint8_t* m) {
    uint32_t id;
    if (!build_order_ok(m) || m[4] > 3) return;
    if (m[0] == ORDER_BUILD) build_do(m[4], m[5], m[6], m[7], m[8]);
    else if (m[0] == ORDER_CLEAR) clear_do(m[4], m[5], m[6], m[7]);
    else if (m[0] == ORDER_PATH) squad_path(m[4], m[5], m[6]);
    else if (m[0] == ORDER_KILL) kill_do(m[4], obj(m[6] | (uint32_t)m[7] << 8), obj(m[8] | (uint32_t)m[9] << 8));
    else if (m[0] == ORDER_TRAIN) { memcpy(&id, m + 6, 4); train_do(m[4], obj(id)); }
    else if (m[0] == ORDER_SHELTER) { memcpy(&id, m + 6, 4); shelter_do(m[4], obj(id)); }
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
    if (t == QUAKE && cut_on() && !thumper_of(p)) { g_eax = 0; WHY = 9; strcpy((char*)PTR(LINE), "Only a thumper sets off an earthquake: build one first"); return; }
    if (strike(t) && other_rule(t, (int)x, (int)y) == 1 && !(MEM32(CELL(x, y) + 8) & 0x1800)) { g_eax = 0; WHY = 9; strcpy((char*)PTR(LINE), "Nobody has seen that land yet"); return; }
    if (g_eax || GOLD(p) < ASKS(p, t)) return;
    if (other_rule(t, (int)x, (int)y) == 0) { WHY = 9; strcpy((char*)PTR(LINE), t == BRIDGE ? "A bridge goes over water, from the shore on" : "Too near the edge of the land"); return; }
    uint32_t why = WHY;
    int n = look_at(p, t, (int)x, (int)y);
    if (n < 0) { WHY = why; return; }
    if (GOLD(p) < ASKS(p, t) + n * FEE(p)) { WHY = 9; sprintf((char*)PTR(LINE), "Clearing this costs %d more", n * FEE(p)); return; }
    g_clear = n;
    g_eax = 1;
}
/* And now it is built (0x405C02). */
void bb_build(void) {
    if (MEM8(0x4843E8)) { sub_0042E4E0(); return; }
    post(ORDER_BUILD, (uint8_t)ARG(1), (uint8_t)ARG(2), (uint8_t)ARG(3), (uint8_t)ARG(4));
    if (g_clear) { char s[60]; sprintf(s, "Cleared for %d gold", g_clear * FEE(LOCAL)); line(s); }
    g_clear = 0;
    RET(0, 0);
}
/* It stays on the pointer (0x405C2D), as fences do: houses too, for one needs many
 * of them, while there is money for another. The right button puts it away. */
uint32_t bb_another(uint32_t keep) {
    uint8_t t = PLACING;
    if (keep || (t != 113 && t != CABIN) || MEM8(0x4843E8)) return keep;      /* 113: a hut, to be built */
    return GOLD(LOCAL) >= ASKS(LOCAL, t) * (net_live ? 2 : 1);      /* playing together, this one is not paid for yet */
}
static int hold_at(int x, int y) {         /* 0: out of money */
    uint32_t p = LOCAL;
    int n = look_at(p, g_hold, x, y);
    if (n < 0) return 1;
    if (GOLD(p) < ASKS(p, g_hold) + n * FEE(p)) { sound(0x4842E0); line(MEM32(0x603934) ? (const char*)PTR(MEM32(0x603934)) : ""); return 0; }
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
/* p's apple tree with the pointer on its picture, or 0: as the game finds what is under the pointer, which it does not while something is to be placed. */
static uint32_t apple_under(uint32_t p, int mx, int my) {
    uint32_t best = 0;
    int far_ = 1 << 30;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
        if ((MEM8(o + 0xD4) != APPLE && MEM8(o + 0xD4) != APPLE_GROWN) || MEM8(o + 0xF7) != p || !MEM8(o + 0x128) || gone(o)) continue;
        int l = (int16_t)MEM16(o + 0xBE), t = (int16_t)MEM16(o + 0xC0), r = (int16_t)MEM16(o + 0xC2), b = (int16_t)MEM16(o + 0xC4), d = abs((l + r) / 2 - mx) + abs((t + b) / 2 - my);
        if (mx >= l && mx <= r && my >= t && my <= b && d < far_) far_ = d, best = o;
    }
    return best;
}
int build_right(int mx, int my) {
    int x = (int)MEM32(0x4846D0), y = (int)MEM32(0x4846D4);
    uint32_t p = LOCAL;
    g_kept = 0;
    if (PLACING == APPLE && !small_at(p, x, y)) {              /* a grown one is tall: its crown stands before the squares behind it */
        uint32_t o = apple_under(p, (int)bb_big((uint32_t)mx), (int)bb_big((uint32_t)my));
        if (o) x = MEM8(o + 0xD8), y = MEM8(o + 0xD9);
    }
    if (!PLACING || MEM8(0x4843E8) || MEM32(0x48443C) || dd_over(mx, my) || (!(PLACING == HEN && hen_at(p, x, y)) && !small_at(p, x, y) && !path_at(p, x, y))) return 0;
    g_kept = PLACING;
    if (GOLD(p) < FEE(p)) { sound(0x4842E0); line(MEM32(0x603934) ? (const char*)PTR(MEM32(0x603934)) : ""); return 1; }
    post(ORDER_CLEAR, (uint8_t)x, (uint8_t)y, PLACING == HEN, 0);
    sound(0x4842F8);
    outline();
    return 1;
}
uint32_t bb_kept(void) { uint8_t k = g_kept; g_kept = 0; return k; }

static uint32_t g_picked = 5000;
int build_ballista(void) {
    int x = (int)MEM32(0x4846D0), y = (int)MEM32(0x4846D4);
    if (!battle_on() || MEM32(G_MODE) != 2 || PLACING || MEM8(0x4843E8) || MEM32(0x48443C)) return 0;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
        int dx = MEM8(o + 0xD8) - x;
        if (MEM8(o + 0xD4) == GUILD && MARK(o) == MARKED && MEM8(o + 0xF7) == LOCAL && !gone(o) && !MEM8(BLOCK(LOCAL) + 0x451) && covers(GUILD, MEM8(o + 0xD8), MEM8(o + 0xD9), x, y)) {
            uint32_t id = id_of(o);
            uint8_t m[16] = { ORDER_TRAIN, 0, 12, 0, LOCAL };
            memcpy(m + 6, &id, 4);
            if (net_live) net_post(m); else build_order(m);
            return 1;
        }
        if (cut_on() && lodge(o, M_CASTLE) && MEM8(o + 0xF7) == LOCAL && !gone(o) && (o == MEM32(0x48448C) || covers(LODGE, MEM8(o + 0xD8), MEM8(o + 0xD9), x, y))) {
            uint32_t id = id_of(o);
            uint8_t m[16] = { ORDER_SHELTER, 0, 12, 0, LOCAL };
            memcpy(m + 6, &id, 4);
            if (net_live) net_post(m); else build_order(m);
            if (MEM8(BLOCK(LOCAL) + 0x451)) line("To the castle: they are safe there until it falls. Click it with nobody chosen to call them out");
            return 1;
        }
        if (MEM8(o + 0xD4) != BALLISTA || MEM8(o + 0xF7) != LOCAL || gone(o) || dx != MEM8(o + 0xD9) - y || dx < 0 || dx > 1) continue;
        g_picked = id_of(o);
        line("Ballista: it turns and shoots by itself. Delete removes it");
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
        if (t >= 3000) ;       /* test_step */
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
    if (MEM32(G_MODE) != 2) dd_keep(-1, 0, 0, 0, NULL);
    if (MEM32(G_MODE) == 2) { build_fire(); build_list(BLOCK(LOCAL)); }      /* a state from before has the list without it */
    hold_tick(mx, my);
}
