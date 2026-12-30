/*
 * Battles: villages far apart on a large field, for players against each other,
 * in teams, or together against villages the computer runs.
 *
 * The field is made as Quick Play's is (quick.c). One quarter of it is drawn and
 * mirrored, so no corner is better than another, and it is made again if one
 * could not walk from village to village. What a battle needs to know lies in the
 * creatures' groups, which the game has room for and never uses: so it is in
 * every state, and the same for every copy.
 *
 * The edges of water, woods and rocks (which of 16 pictures goes where), the
 * reinforcements and assaults of the computer's villages, and turning an attack
 * on a friend into a walk are after Quiggle44's
 * github.com/Quiggle44/beasts-and-bumpkins-multiplayer (MIT, see THIRD_PARTY.md).
 */
#include "bb.h"
#include "net.h"
#include "battle.h"
#include "recomp_funcs.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define BLOCK(p) (0x554FBCu + 0xD00u * (p))
#define MARK   (BLOCK(4) + 0x3C)
#define BATL   0x33544142u                /* "BAT3" */
#define BAT2   0x32544142u                /* without the wild beasts; the first ones had yet another BattleSet */
#define SEED   0x48CBA4u
#define LOCAL  0x4843F0u
#define UIBLOCK 0x4844A8u
#define HOME   0x4844A4u
#define NETOBJ 0x513458u
#define CELLS  0x559B60u
#define N 192
#define Q 96
#define MINUTE 2143u                      /* steps, at the game's own speed */
#define PEOPLE_GOAL 60
#define GOLD_GOAL 10000

typedef struct {
    BattleSet set;
    uint32_t ticks;
    uint8_t  fallen, over, told, pad;     /* over: the team that won + 1, or 255 for nobody */
    uint8_t  half[4];
    char     name[4][24];
    struct { uint32_t spawn, attack, again, assault; } ai[4];
    uint8_t  order[32];                   /* a message of the computer's */
} World;
#define W ((World*)PTR(BLOCK(4) + 0x4DC))
typedef char world_fits[sizeof(World) <= 0x500 ? 1 : -1];

const int k_battle_gold[4] = { 2000, 5000, 10000, 20000 };
int g_net_fall;
extern int g_net_log;
const char *g_battle_test, *g_battle_map;
int g_battle_lands;

int battle_on(void) { return MEM32(MARK) == BATL; }
void battle_older(void) {                  /* the set is four bytes longer now */
    if (MEM32(MARK) != BAT2) return;
    memmove((uint8_t*)W + sizeof(BattleSet), (uint8_t*)W + offsetof(BattleSet, beasts), sizeof(World) - sizeof(BattleSet));
    W->set.beasts = 0; memset(W->set.spare, 0, sizeof W->set.spare);
    MEM32(MARK) = BATL;
}
BattleSet* battle_set(void) { return &W->set; }
int battle_over(void) { return battle_on() && W->over; }
static uint32_t me(void) { return net_live ? net_me : MEM8(HOME); }
static uint32_t people(int p) { return MEM16(BLOCK(p) + 0x7E + 103 * 2); }
int battle_lives(int p) { return p >= 0 && p < 4 && W->set.who[p] != B_CLOSED && !(W->fallen >> p & 1) && people(p); }
uint32_t battle_team(uint32_t p) {        /* a friend is of the first village of the team */
    if (p > 3 || !battle_on()) return p;   /* in the story there are no teams, and what would say so is empty: all the same one */
    for (uint32_t q = 0; q < p; q++) if (W->set.team[q] == W->set.team[p] && W->set.who[q] != B_CLOSED) return q;
    return p;
}
int battle_ok(const BattleSet* s) {
    if (s->way >= B_WAYS || s->level >= B_LEVELS || s->land >= B_LANDS || s->goal >= B_GOALS || s->gold > 3 || s->build >= B_BUILDS || s->sick > 2 || s->fog > 1) return 0;
    if (s->wood > 3 || s->water > 3 || s->rock > 3 || s->wild > 1 || s->near_ > 1 || s->folk > 2 || s->cut > 2 || s->age > 3 || s->beasts > 3) return 0;
    for (int p = 0; p < 4; p++) if (s->who[p] > B_PERSON || s->team[p] > 3) return 0;
    for (int i = 0; i < MAPNAME; i++) { char c = s->map[i]; if (!c) break; if (i == MAPNAME - 1 || (c != ' ' && (c < 'A' || c > 'Z'))) return 0; }
    return 1;
}
void battle_teams(BattleSet* s) {
    for (int p = 0; p < 4; p++) {
        if (s->way == B_FREE) s->team[p] = (uint8_t)p;
        else if (s->way == B_TOGETHER) s->team[p] = s->who[p] == B_COMPUTER;
        else if (s->team[p] > 1) s->team[p] = (uint8_t)(p & 1);
    }
}
static uint8_t* obj(uint32_t i) { return (uint8_t*)PTR(MEM32(0x553F90)) + 314 * i; }
static uint32_t obj_at(uint32_t i) { return MEM32(0x553F90) + 314 * i; }

/* ------------------------------------------------------------- the land */

static uint32_t g_rnd;
static int rnd(int n) { g_rnd = g_rnd * 1103515245u + 12345u; return (int)((g_rnd >> 16) % (uint32_t)n); }
static double frac(void) { return rnd(10000) / 10000.0; }

enum { LAND, WATER, FOREST, ROCK, MEADOW, DIRT, KINDS };
static const uint8_t k_rim[KINDS] = { 0, 11, 202, 98, 81, 115 };
static uint8_t g_q[Q * Q], g_keep[Q * Q], g_m[N * N];
static int CX = 44;                        /* a village in its quarter */
void battle_amounts(BattleSet* s) {
    static const uint8_t k[B_LANDS][3] = { { 1, 0, 0 }, { 3, 1, 0 }, { 1, 1, 0 }, { 1, 0, 3 }, { 1, 3, 0 } };
    s->wood = k[s->land][0]; s->water = k[s->land][1]; s->rock = k[s->land][2];
}
void battle_name(char* s) {
    int n = 0;
    for (const char* c = s; *c && n < MAPNAME - 1; c++) {
        char u = *c >= 'a' && *c <= 'z' ? (char)(*c - 32) : *c;
        if ((u >= 'A' && u <= 'Z') || (u == ' ' && n && s[n - 1] != ' ')) s[n++] = u;
    }
    while (n && s[n - 1] == ' ') n--;
    s[n] = 0;
}
void battle_new_name(char* s) {
    static const char* of[] = { "", "", "", "GREAT ", "LITTLE ", "UPPER ", "LOWER ", "OLD ", "NETHER ", "DAMP " };
    static const char* a[] = { "BOG", "MUD", "PIG", "GOOSE", "TURNIP", "DUNG", "FROG", "HOG", "BARLEY", "TOAD", "ALE", "WART", "NETTLE", "GRUB", "CROW", "OX", "MILDEW", "CABBAGE", "PUDDLE", "SOW", "THISTLE", "HEN", "BADGER", "SLUG", "GOAT", "MOSS", "ONION", "WHEAT", "RAM", "NEWT", "MOLE", "BUMP" };
    static const char* b[] = { "BOTTOM", "WICK", "TON", "FORD", "BURY", "HAM", "LEY", "WORTH", "FIELD", "MARSH", "WELL", "DALE", "COTE", "HURST", "STEAD", "MERE", "POOL", "GATE", "COMBE", "THORPE", "BY", "DEN", "HOLE", "END" };
    static uint32_t x;
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    char n[48];
    do {
        x = (x ^ t.LowPart) * 1664525u + 1013904223u;
        t.LowPart = 0;
        sprintf(n, "%s%s%s", of[(x >> 8) % 10], a[(x >> 14) % 32], b[(x >> 20) % 24]);
    } while (strlen(n) >= MAPNAME);
    strcpy(s, n);
}
static uint32_t seed_of(const BattleSet* s) {
    uint32_t h = 2166136261u;
    if (!s->map[0]) return s->seed;
    for (const char* c = s->map; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
    return h;
}

static void disk(double x0, double y0, double r, int v, double wob, int spare) {
    for (int y = (int)(y0 - r - 3); y <= y0 + r + 3; y++) for (int x = (int)(x0 - r - 3); x <= x0 + r + 3; x++) {
        if (x < 0 || y < 0 || x >= Q || y >= Q || (spare && g_keep[y * Q + x])) continue;
        double a = atan2(y - y0, x - x0), rr = r + wob * sin(3 * a + x0) + wob * 0.6 * sin(5 * a + y0);
        if (hypot(x - x0, y - y0) <= rr) g_q[y * Q + x] = (uint8_t)v;
    }
}
static void way_to(double x1, double y1, double w) {        /* always open: from the village, not quite straight */
    double x = CX, y = CX, n = hypot(x1 - x, y1 - y), bend = (frac() - 0.5) * 16;
    for (int i = 0; i <= 200; i++) {
        double t = i / 200.0, b = bend * sin(t * 3.14159);
        double px = x + (x1 - x) * t - (y1 - y) / n * b, py = y + (y1 - y) * t + (x1 - x) / n * b;
        for (int v = (int)(py - w); v <= py + w; v++) for (int u = (int)(px - w); u <= px + w; u++)
            if (u >= 0 && v >= 0 && u < Q && v < Q && hypot(u - px, v - py) <= w) { g_q[v * Q + u] = LAND; g_keep[v * Q + u] = 1; }
    }
}
static int g_wild;
static void spots(int n, int v, double r0, double r1) {
    while (n--) {
        double r = r0 + frac() * (r1 - r0), room = g_wild ? 90 - r : 90;      /* quarters that differ share no lake */
        double x = 3 + frac() * room, y = 3 + frac() * room;
        disk(x, y, r, v, 1.2, 1);
    }
}
static int at(int x, int y) { return x >= 0 && y >= 0 && x < N && y < N ? g_m[y * N + x] : 0; }
/* Which of a kind's 16 pictures a square beside it gets: -1 none, -2 there is none for this. */
static int rim(int x, int y, int f) {
    int n = at(x, y - 1) == f, e = at(x + 1, y) == f, s = at(x, y + 1) == f, w = at(x - 1, y) == f;
    int ne = at(x + 1, y - 1) == f, se = at(x + 1, y + 1) == f, sw = at(x - 1, y + 1) == f, nw = at(x - 1, y - 1) == f;
    if (n + e + s + w == 0) return ne + se + sw + nw == 0 ? -1 : ne + se + sw + nw > 1 ? -2 : se ? 0 : sw ? 2 : nw ? 4 : 6;
    if (n + e + s + w > 2 || (n && s) || (e && w)) return -2;
    if ((ne && !n && !e) || (se && !s && !e) || (sw && !s && !w) || (nw && !n && !w)) return -2;
    if (n + e + s + w == 1) return s ? 1 : w ? 3 : n ? 5 : 7;
    return e && s ? 8 : s && w ? 9 : n && w ? 10 : 11;
}
static int settle(void) {                  /* until every edge has a picture */
    static uint8_t was[N * N];
    for (int it = 0; it < 24; it++) {      /* two kinds never touch */
        int any = 0;
        memcpy(was, g_m, sizeof was);
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            int f = was[y * N + x];
            for (int v = -2; v <= 2 && f; v++) for (int u = -2; u <= 2; u++) {
                int X = x + u, Y = y + v;
                if (X < 0 || Y < 0 || X >= N || Y >= N) continue;
                int g = was[Y * N + X];
                if (g && g < f) { g_m[y * N + x] = 0; any = 1; f = 0; break; }
            }
        }
        if (!any) break;
    }
    for (int it = 0; it < 80; it++) {
        int bad = 0;
        memcpy(was, g_m, sizeof was);
        static uint8_t put[N * N];
        memset(put, 0, sizeof put);
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            if (g_m[y * N + x]) continue;
            for (int f = 1; f < KINDS; f++) if (rim(x, y, f) == -2) { put[y * N + x] = (uint8_t)f; bad = 1; break; }
        }
        for (int i = 0; i < N * N; i++) if (put[i]) g_m[i] = put[i];
        if (!bad) return 1;
    }
    return 0;
}
static uint8_t tile(int x, int y) {
    static const uint8_t in[KINDS][6] = { { 0, 1, 2, 0, 1, 2 }, { 6, 7, 6, 7, 6, 7 }, { 200, 201, 200, 201, 200, 201 }, { 227, 228, 229, 230, 231, 228 }, { 53, 54, 55, 56, 57, 58 }, { 131, 131, 131, 131, 131, 131 } };
    int f = g_m[y * N + x];
    if (!f) for (int g = 1; g < KINDS; g++) { int r = rim(x, y, g); if (r >= 0) return (uint8_t)(k_rim[g] + r); }
    return in[f][rnd(6)];
}
static int walk(uint8_t t) { return ((const uint8_t*)PTR(0x6A9092u))[t * 8] & 4; }
static int clear_at(int i) {               /* one can walk there, whatever picture it gets */
    int x = i % N, y = i / N, f = g_m[i];
    if (f == WATER || f == FOREST || f == ROCK) return 0;
    if (!f) for (int k = WATER; k <= ROCK; k++) if (rim(x, y, k) != -1) return 0;
    return 1;
}
static int walk_drawn(int i) { return walk(((const uint8_t*)PTR(CELLS))[i * 12]); }
static int joined(const uint8_t (*spot)[2], int n, int (*free_)(int)) {      /* one can walk from the first to all the others */
    static uint8_t seen[N * N];
    static uint16_t q[N * N];
    int head = 0, tail = 0;
    memset(seen, 0, sizeof seen);
    q[tail++] = (uint16_t)(spot[0][1] * N + spot[0][0]); seen[q[0]] = 1;
    while (head < tail) {
        int i = q[head++], x = i % N, y = i / N;
        if (x < 4 || y < 4 || x > N - 5 || y > N - 5) continue;
        static const int d[4] = { -1, 1, -N, N };
        for (int k = 0; k < 4; k++) if (!seen[i + d[k]] && free_(i + d[k])) { seen[i + d[k]] = 1; q[tail++] = (uint16_t)(i + d[k]); }
    }
    for (int k = 1; k < n; k++) if (!seen[spot[k][1] * N + spot[k][0]]) return 0;
    return 1;
}
static void draw(const BattleSet* s, int bare) {
    static const uint8_t woods[4] = { 0, 5, 11, 21 }, waters[4] = { 0, 2, 5, 9 }, rocks[4] = { 0, 3, 6, 10 };
    int land = bare ? B_PLAIN : s->land, ek = 20 + rnd(56);
    for (int part = 0; part < (g_wild ? 4 : 1); part++) {
        memset(g_q, LAND, sizeof g_q); memset(g_keep, 0, sizeof g_keep);
        if (land == B_RIVERS || land == B_ROCKS)           /* along the middle, between the quarters */
            for (int y = 0; y < Q; y++) for (int x = 0; x < Q; x++) {
                double w = (land == B_RIVERS ? 4 : 5) + 1.6 * sin((x + y) / 9.0);
                if (Q - 1 - x < w || Q - 1 - y < w) g_q[y * Q + x] = land == B_RIVERS ? WATER : ROCK;
            }
        double w = land == B_ROCKS ? 5 : 6;
        way_to(Q + 4, ek, w); way_to(ek, Q + 4, w); way_to(Q - 8, Q - 8, w);
        disk(Q, Q, 13, LAND, 1, 0);
        for (int y = 0; y < Q; y++) for (int x = 0; x < Q; x++) if (hypot(x - CX, y - CX) < 22 || hypot(x - Q, y - Q) < 11) { g_keep[y * Q + x] = 1; g_q[y * Q + x] = LAND; }
        if (!bare) { spots(woods[s->wood], FOREST, 3, 8); spots(rocks[s->rock], ROCK, 3, 7); spots(waters[s->water], WATER, 4, 9); }
        for (int n = 5; n--;) {                            /* flowers and bare earth, on the grass only */
            double x0 = 4 + frac() * (g_wild ? 74 : 88), y0 = 4 + frac() * (g_wild ? 74 : 88), r = 3 + frac() * 5;
            int v = rnd(3) ? MEADOW : DIRT;
            for (int y = 0; y < Q; y++) for (int x = 0; x < Q; x++) if (g_q[y * Q + x] == LAND && hypot(x - x0, y - y0) < r + sin(3 * atan2(y - y0, x - x0) + x0) && hypot(x - CX, y - CX) > 16) g_q[y * Q + x] = (uint8_t)v;
        }
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            if (g_wild && (x >= Q) + 2 * (y >= Q) != part) continue;
            int qx = x < Q ? x : N - 1 - x, qy = y < Q ? y : N - 1 - y;
            g_m[y * N + x] = g_q[qy * Q + qx];
        }
    }
}
/* Who is where, and the land between them, in g_m: the same for the picture in
 * the menu as for the battle, so nothing here may look at the game's world. */
static int plan(BattleSet* s, uint8_t spot[4][2], int of[4]) {
    int n = 0, k = 0, a = 0, b = 0, first = -1;
    battle_teams(s);
    CX = s->near_ ? 62 : 44; g_wild = s->wild;
    const uint8_t lo = (uint8_t)CX, hi = (uint8_t)(N - 1 - CX), corner[4][2] = { { lo, lo }, { hi, hi }, { lo, hi }, { hi, lo } };
    for (int p = 0; p < 4; p++) { of[p] = -1; if (s->who[p] == B_OPEN) s->who[p] = B_CLOSED; if (s->who[p] != B_CLOSED) n++; }
    g_rnd = seed_of(s); rnd(9);
    int turn = rnd(4);
    for (int p = 0; p < 4; p++) {          /* friends side by side, foes across: corner k ^ 1 is the opposite one */
        static const uint8_t one[4] = { 0, 2, 3, 1 }, two[4] = { 1, 3, 2, 0 };
        if (s->who[p] == B_CLOSED) continue;
        if (first < 0) first = s->team[p];
        int place = (s->way == B_FREE ? k : s->team[p] == first ? one[a++] : two[b++]) ^ turn;
        spot[k][0] = corner[place][0]; spot[k][1] = corner[place][1]; of[p] = k++;
    }
    for (int tries = 0; tries < 24 && n; tries++) {
        draw(s, tries == 23);
        if (settle() && joined((const uint8_t (*)[2])spot, n, clear_at)) return tries + 1;
    }
    return 0;
}
const uint32_t k_village[4] = { 0xFFC828C8, 0xFFE84C10, 0xFF10D8D8, 0xFF1BD31F };      /* as on the small map */
void battle_picture(const BattleSet* from, uint32_t* out) {
    static const uint32_t color[KINDS] = { 0x2C7A24, 0x2E5CB0, 0x0E4418, 0x85807A, 0x6E9A34, 0x86683C };
    BattleSet s = *from;
    uint8_t spot[4][2];
    int of[4];
    plan(&s, spot, of);
    for (int v = 0; v < PICTURE_H; v++) for (int u = 0; u < PICTURE_W; u++) {      /* as the game sees it, a corner on top */
        int x = 2 * v + (u - PICTURE_W / 2), y = 2 * v - (u - PICTURE_W / 2);
        uint32_t c = 0;
        if (x >= 0 && y >= 0 && x < N && y < N) {
            c = 0xFF000000 | (x < 3 || y < 3 || x > N - 4 || y > N - 4 ? 0x1C140C : color[g_m[y * N + x]]);
            for (int p = 0; p < 4; p++) if (of[p] >= 0) {
                int d = (int)hypot(x - spot[of[p]][0], y - spot[of[p]][1]);
                if (d < 9) c = d > 6 ? 0xFF000000 : k_village[p];
            }
        }
        out[v * PICTURE_W + u] = c;
    }
}
static uint8_t g_full[N * N];
static void trees(void) {                  /* in all four quarters alike */
    memset(g_full, 0, sizeof g_full);
    for (uint32_t i = 0; i < 5000; i++) { const uint8_t* o = obj(i); if (*(const uint32_t*)o && o[0xD8] < N && o[0xD9] < N) g_full[o[0xD9] * N + o[0xD8]] = 1; }
    static const uint8_t many[4] = { 5, 12, 16, 26 };
    for (int k = 0; k < many[W->set.wood]; k++) {
        int cx = 10 + rnd(Q - 14), cy = 10 + rnd(Q - 14);
        if (hypot(cx - CX, cy - CX) < 15) continue;
        for (int j = 3 + rnd(5); j; j--) {
            int x = cx + rnd(9) - 4, y = cy + rnd(9) - 4, ok = 1, type = rnd(3) ? 0 : 6;
            if (x < 5 || y < 5 || x > Q - 3 || y > Q - 3) continue;
            for (int v = -1; v <= 1; v++) for (int u = -1; u <= 1; u++) if (g_full[(y + v) * N + x + u] || g_m[(y + v) * N + x + u]) ok = 0;
            if (!ok) continue;
            g_full[y * N + x] = 1;
            for (int m = 0; m < 4; m++) { uint32_t a[5] = { 0, (uint32_t)type, (uint32_t)(m & 1 ? N - 1 - x : x), (uint32_t)(m & 2 ? N - 1 - y : y), 0 }; guest(sub_0042E4E0, 0, 5, a); }
        }
    }
}

/* ------------------------------------------------------------- what is seen */

#define SEEN 0x4800u                       /* of a square: 0x800 seen, 0x4000 dark */
static uint16_t g_seen[N * N];
static uint32_t g_seen_of, g_seen_me = 9;
static void map_picture(void) { for (uint32_t y = 0; y < N; y++) for (uint32_t x = 0; x < N; x++) { uint32_t a[2] = { x, y }; guest(sub_00421590, 0x5E470C, 2, a); } }
static int thing(uint8_t t) {              /* people, animals and buildings: not trees and what lies about, which are the first village's too */
    static const uint8_t k[] = { 103, 104, 96, 110, 111, 98, 1, 2, 29, 47, 51, 53, 54, 66, 69, 73, 75, 76, 81, 86, 113, 114, 115, 117, 118, 119, 123, 124, 126, 127, 129, 135, 136, 137, 145, 146, 150, 151, 152, 153, 154, 155, 157, 158, 169, 170, 207, 208, 219, 221, 225, 226 };
    return memchr(k, t, sizeof k) != NULL;
}
static void look(void) {                   /* from where one's friends are now */
    uint32_t far_ = 8;
    for (uint32_t i = 0; i < 5000; i++) { const uint8_t* o = obj(i); if (*(const uint32_t*)o && o[0xF7] < 4 && thing(o[0xD4]) && battle_team(o[0xF7]) == battle_team(me())) guest(sub_00447A80, obj_at(i), 1, &far_); }
}
void battle_seen_keep(void) {
    if (!battle_on()) { g_seen_me = 9; return; }
    for (int i = 0; i < N * N; i++) g_seen[i] = (uint16_t)(MEM32(CELLS + 12 * i + 8) & SEEN);
    g_seen_of = W->set.seed; g_seen_me = me();
}
void battle_seen_back(void) {
    if (!battle_on() || !W->set.fog) return;
    int same = g_seen_me == me() && g_seen_of == W->set.seed;
    for (int i = 0; i < N * N; i++) { uint32_t c = CELLS + 12 * i + 8; MEM32(c) = (MEM32(c) & ~SEEN) | (same ? g_seen[i] : 0x4000); }
    map_picture();
    look();
}
uint32_t bb_fog(uint32_t o) {              /* "is it the local player's?", of what sees; another number says no */
    uint32_t p = MEM8(o + 0xF7);
    if (!battle_on()) return MEM8(LOCAL);
    return p < 4 && battle_team(p) == battle_team(me()) ? p : p ^ 0x80;
}

/* ------------------------------------------------------------- the beginning */

static void recruit(int p, int trade);

const char* battle_fault(const BattleSet* from) {
    BattleSet s = *from;
    int n = 0, teams = 0;
    battle_teams(&s);
    for (int p = 0; p < 4; p++) if (s.who[p] == B_COMPUTER || s.who[p] == B_PERSON) { n++; teams |= 1 << s.team[p]; }
    return n < 2 ? "Nobody to fight: add a computer village" : !(teams & (teams - 1)) ? "All are on the same side" : NULL;
}
static void lands_test(int many) {
    uint8_t spot[4][2], *c = (uint8_t*)PTR(CELLS);
    int of[4], again = 0, bare = 0, apart = 0;
    DWORD t0 = GetTickCount();
    for (int i = 0; i < many; i++) {
        BattleSet s = { 0 };
        s.land = (uint8_t)(i % B_LANDS); s.wood = (uint8_t)(i / 5 % 4); s.water = (uint8_t)(i / 20 % 4); s.rock = (uint8_t)(i / 80 % 4);
        s.wild = (uint8_t)(i / 3 & 1); s.near_ = (uint8_t)(i / 7 & 1); s.who[0] = B_PERSON;
        for (int p = 1; p < 4; p++) s.who[p] = B_COMPUTER;
        battle_new_name(s.map);
        int n = plan(&s, spot, of);
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) c[(y * N + x) * 12] = tile(x, y);
        again += n > 1; bare += n == 24 || !n;
        if (!joined((const uint8_t (*)[2])spot, 4, walk_drawn)) { apart++; fprintf(stderr, "[lands] apart: %d %d %d %d %d %d \"%s\"\n", s.land, s.wood, s.water, s.rock, s.wild, s.near_, s.map); }
    }
    fprintf(stderr, "[lands] %d drawn, %d more than once, %d bare at last, %d apart, %u ms each\n", many, again, bare, apart, (unsigned)(GetTickCount() - t0) / (unsigned)many);
}
void battle_begin(const BattleSet* from, char name[4][24]) {
    BattleSet s = *from;
    uint8_t spot[4][2], *c = (uint8_t*)PTR(CELLS);
    char names[4][24];
    int of[4], n = 0;
    memcpy(names, name, sizeof names);
    field_load();
    for (uint32_t i = 0; i < 5000; i++) if (*(uint32_t*)obj(i)) { uint32_t o = obj_at(i); MEM8(LOCAL) = 3; guest(sub_004342C0, 0x553F90, 1, &o); }
    MEM8(LOCAL) = 0;
    guest(sub_004347E0, 0x553F90, 0, NULL);
    if (g_battle_lands) { lands_test(g_battle_lands); g_battle_lands = 0; }
    int tries = plan(&s, spot, of);
    for (int p = 0; p < 4; p++) n += of[p] >= 0;
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) c[(y * N + x) * 12] = tile(x, y);
    fprintf(stderr, "[battle] land %d \"%s\", drawn %d times%s\n", s.land, s.map, tries, joined((const uint8_t (*)[2])spot, n, walk_drawn) ? "" : ", NOT JOINED");
    memset(W, 0, sizeof *W);
    W->set = s;
    memcpy(W->name, names, sizeof W->name);
    MEM32(MARK) = BATL;
    for (int p = 0; p < 4; p++) {
        W->name[p][23] = 0;
        MEM32(BLOCK(p) + 0x44) = s.who[p] == B_PERSON; MEM8(BLOCK(p) + 0x450) = 0; MEM32(BLOCK(p) + 0xC58) = 0;
        if (s.who[p] == B_CLOSED) { W->fallen |= 1 << p; continue; }
        char sign[40];
        if (s.who[p] == B_COMPUTER) sprintf(W->name[p], "Computer %d", p + 1);
        if (!net_on && s.who[p] == B_PERSON) strcpy(sign, "Home"); else _snprintf(sign, sizeof sign, "%.13s's village", W->name[p]);
        const uint8_t* at_ = spot[of[p]];
        village_at(p, at_[0], at_[1], 6, sign);
        MEM32(BLOCK(p) + 0x4A) = (uint32_t)k_battle_gold[s.gold];
        fprintf(stderr, "[battle] %s, team %d, at %d,%d\n", sign, s.team[p] + 1, at_[0], at_[1]);
    }
    trees();
    for (int p = 0; p < 4; p++) if (of[p] >= 0) for (int k = 0; k < s.folk * 9; k++) recruit(p, -1);
    if (s.map[0]) { char t[60]; sprintf(t, "This land is called %s", s.map); net_line(t); }
    if (!s.fog) guest(sub_00421690, 0x5E470C, 0, NULL);
    else { map_picture(); look(); }
    field_shown();
    FILE* f = g_battle_map ? fopen(g_battle_map, "wb") : NULL;
    if (f) { fwrite(PTR(CELLS), 12, N * N, f); fwrite(PTR(0x6A9092u), 8, 256, f); fwrite(obj(0), 314, 5000, f); fclose(f); }
}
void battle_again(void) {                  /* "restart", for who plays on alone */
    BattleSet s = W->set;
    char names[4][24];
    memcpy(names, W->name, sizeof names);
    for (int p = 0; p < 4; p++) if (s.who[p] != B_CLOSED) s.who[p] = (uint32_t)p == me() ? B_PERSON : B_COMPUTER;
    if (me()) { uint8_t t = s.team[0], w = s.who[0]; int m = (int)me(); char x[24]; s.team[0] = s.team[m]; s.team[m] = t; s.who[0] = B_PERSON; s.who[m] = w; memcpy(x, names[0], 24); memcpy(names[0], names[m], 24); memcpy(names[m], x, 24); MEM8(HOME) = 0; }
    s.seed++;
    battle_begin(&s, names);
}

/* ------------------------------------------------------------- the computer's villages */

/* The game's own computer player builds, trains and raids. It only ever thinks
 * of the local player and the first village as its enemy, so here it is given
 * one; and from time to time it gets soldiers and sends them all. */
#define BEATEN 4                          /* so few people left: nobody comes to help any more */
static const struct { uint32_t spawn, every, attack, next; int group, need, cap, folk; } k_level[B_LEVELS] = {
    { 6, 6, 14, 10, 1, 4, 8, 8 }, { 4, 4, 10, 7, 2, 5, 18, 12 }, { 2, 2, 6, 4, 4, 5, 30, 16 } };      /* minutes, soldiers, villagers */
static const uint8_t k_soldiers[8] = { 7, 19, 6, 7, 19, 8, 17, 16 };
static int soldier(uint8_t t) { return t == 6 || t == 7 || t == 8 || t == 16 || t == 17 || t == 19; }
static int world_rand(void) { uint32_t s = MEM32(SEED) * 214013u + 2531011u; MEM32(SEED) = s; return (int)(s >> 16 & 0x7FFF); }

static int foe(int p) {                    /* the nearest village that is no friend */
    const uint8_t *f = flag_of(p), *g;
    int best = -1, d0 = 1 << 30;
    for (int k = 1; k < 4; k++) {
        int q = (p + k) & 3;
        if (!battle_lives(q) || W->set.team[q] == W->set.team[p]) continue;
        int d = f && (g = flag_of(q)) ? abs(f[0xD8] - g[0xD8]) + abs(f[0xD9] - g[0xD9]) : 1000;
        if (d < d0) { d0 = d; best = q; }
    }
    return best;
}
void bb_computer(void) {
    uint32_t b = g_ecx, was = MEM32(UIBLOCK);
    int p = MEM8(b + 0x48), t;
    if (!battle_on() || p > 3) { sub_00427BF0(); return; }
    if (!battle_lives(p) || (W->set.level == B_EASY && W->ticks & 2) || (t = foe(p)) < 0) { RET(0, 0); return; }
    MEM32(UIBLOCK) = BLOCK(t);             /* whose strength it looks at */
    sub_00427BF0();
    MEM32(UIBLOCK) = was;
}
void bb_target(void) {                     /* where the next raid goes */
    uint32_t b = g_ecx;
    int p = MEM8(b + 0x48), t;
    const uint8_t* f;
    if (!battle_on()) { sub_004282B0(); return; }
    MEM32(b + 0xC08) = 0; MEM32(b + 0xC04) = 0;
    if (W->ticks >= k_level[W->set.level].attack * MINUTE && (t = foe(p)) >= 0 && (f = flag_of(t))) {      /* time to build a village first */
        MEM32(b + 0xC04) = (uint32_t)(world_rand() % 5); MEM32(b + 0xC18) = (uint32_t)t;
        MEM32(b + 0xC1C) = f[0xD8]; MEM32(b + 0xC20) = f[0xD9];
        do {                               /* where they gather first */
            MEM32(b + 0xC10) = f[0xD8] + (uint32_t)(world_rand() % 7 * 10) - 30; MEM32(b + 0xC14) = f[0xD9] + (uint32_t)(world_rand() % 7 * 10) - 30;
        } while (MEM32(b + 0xC10) == f[0xD8] && MEM32(b + 0xC14) == f[0xD9]);
    }
    RET(0, 0);
}
static int army(int p, uint32_t* id, int* cx, int* cy) {
    int n = 0, x = 0, y = 0;
    for (uint32_t i = 0; i < 5000; i++) {
        const uint8_t* o = obj(i);
        if (!*(const uint32_t*)o || o[0xD4] != 103 || o[0xF7] != p || !soldier(o[0xF4])) continue;
        if (id && n < 32) id[n] = i;
        x += o[0xD8]; y += o[0xD9]; n++;
    }
    if (n) { *cx = x / n; *cy = y / n; }
    return n;
}
static void recruit(int p, int trade) {     /* -1: a villager without one */
    const uint8_t *f = flag_of(p), *c = (const uint8_t*)PTR(CELLS);
    if (!f) return;
    for (int r = 2; r < 9; r++) for (int v = -r; v <= r; v++) for (int u = -r; u <= r; u++) {
        if (abs(u) != r && abs(v) != r) continue;
        int x = f[0xD8] + u, y = f[0xD9] + v, full = 0;
        if (x < 4 || y < 4 || x > N - 5 || y > N - 5 || !walk(c[(y * N + x) * 12]) || c[(y * N + x) * 12 + 6]) continue;
        for (uint32_t i = 0; i < 5000 && !full; i++) { const uint8_t* o = obj(i); full = *(const uint32_t*)o && o[0xD8] == x && o[0xD9] == y; }
        if (full) continue;
        uint32_t a[5] = { (uint32_t)p, 103, (uint32_t)x, (uint32_t)y, 0 }, t = (uint32_t)trade;
        guest(sub_0042E4E0, 0, 5, a);
        if (trade < 0) return;
        for (uint32_t i = 0; i < 5000; i++) {
            const uint8_t* o = obj(i);
            if (*(const uint32_t*)o && o[0xD4] == 103 && o[0xF7] == p && o[0xD8] == x && o[0xD9] == y && !soldier(o[0xF4])) { guest(sub_00437F30, obj_at(i), 1, &t); return; }
        }
        return;
    }
}
static void assault(int p) {
    uint32_t id[32], best = ~0u, sel = BLOCK(p) + 0x451;
    int cx = 0, cy = 0, n = army(p, id, &cx, &cy), d0 = 1 << 30;
    uint8_t bit = (uint8_t)(1 << p), was = MEM8(LOCAL), keep[129];
    if (n > 32) n = 32;
    for (uint32_t i = 0; i < 5000 && n; i++) {
        const uint8_t* o = obj(i);
        if (!*(const uint32_t*)o || o[0xD4] != 103 || !battle_lives(o[0xF7]) || W->set.team[o[0xF7]] == W->set.team[p]) continue;
        int dx = o[0xD8] - cx, dy = o[0xD9] - cy, d = dx * dx + dy * dy;
        if (d < d0) { d0 = d; best = i; }
    }
    if (best == ~0u) { W->ai[p].assault = 0; return; }
    memcpy(keep, PTR(sel), sizeof keep);
    for (int i = 0; i < 5000; i++) obj(i)[0x12D] &= (uint8_t)~bit;
    memset(PTR(sel), 0, 129);
    MEM8(sel) = (uint8_t)n;
    for (int i = 0; i < n; i++) { memcpy(PTR(sel + 1 + 4 * i), &id[i], 4); obj(id[i])[0x12D] |= bit; }
    memset(W->order, 0, sizeof W->order);
    W->order[0] = 3; W->order[2] = 10; W->order[4] = (uint8_t)p; memcpy(W->order + 6, &best, 4);
    uint32_t a = BLOCK(4) + 0x4DC + (uint32_t)offsetof(World, order);
    MEM8(LOCAL) = (uint8_t)p;
    guest(sub_004013D0, NETOBJ, 1, &a);
    MEM8(LOCAL) = was;
    for (int i = 0; i < 5000; i++) obj(i)[0x12D] &= (uint8_t)~bit;
    memcpy(PTR(sel), keep, sizeof keep);
    for (int i = 0; i < keep[0] && i < 32; i++) { uint32_t k; memcpy(&k, keep + 1 + 4 * i, 4); if (k < 5000) obj(k)[0x12D] |= bit; }
    if (!W->ai[p].assault) fprintf(stderr, "[battle] step %u: village %d attacks with %d\n", W->ticks, p, n);
    W->ai[p].assault = 1;
}
static void computer(int p) {
    const int L = W->set.level;
    uint32_t t = W->ticks;
    int x, y;
    if (!W->ai[p].attack) {
        W->ai[p].spawn = t + k_level[L].spawn * MINUTE;
        W->ai[p].attack = t + k_level[L].attack * MINUTE + (uint32_t)p * 300;
    }
    if ((int32_t)MEM32(BLOCK(p) + 0x4A) < (L ? 1000 : 100)) MEM32(BLOCK(p) + 0x4A) = L == B_HARD ? 6000 : L ? 3000 : 1000;      /* soldiers without pay go */
    if (t % MINUTE == (uint32_t)p * 100 && people(p) >= BEATEN)      /* its villages dwindle otherwise */
        for (int n = (int)people(p) - army(p, NULL, &x, &y), k = 0; k < 2 && n + k < k_level[L].folk; k++) recruit(p, -1);
    if (t >= W->ai[p].spawn && people(p) >= BEATEN) {
        int n = army(p, NULL, &x, &y);
        W->ai[p].spawn = t + k_level[L].every * MINUTE;
        for (int k = 0; k < k_level[L].group && n + k < k_level[L].cap; k++) {
            uint8_t trade = k_soldiers[(t / 7 + (uint32_t)(k + p)) % (L == B_HARD ? 8 : L == B_NORMAL ? 5 : 3)];
            recruit(p, trade == 17 && W->set.cut < 2 ? 7 : trade);      /* bombers belong to the disasters */
        }
    }
    if (t >= W->ai[p].attack) {
        W->ai[p].attack = t + MINUTE;
        if (army(p, NULL, &x, &y) >= k_level[L].need) { assault(p); W->ai[p].attack = t + k_level[L].next * MINUTE; W->ai[p].again = t + MINUTE / 2; }
    }
    if (W->ai[p].assault && t >= W->ai[p].again) {
        W->ai[p].again = t + MINUTE / 2;
        if (army(p, NULL, &x, &y) < 2) W->ai[p].assault = 0; else assault(p);
    }
}

/* ------------------------------------------------------------- wild beasts */

/* The missions' own beasts (owner 4), a few at a time from far out in the wild.
 * They go for one village, and then for whoever is nearest. Zombies come only at
 * night, as out of the missions' tombs. The vampire is not here: the makers gave
 * it no speed and no attack. */
#define WILD 4
static void tell(const char* fmt, const char* a, int b);
enum { ZOMBIE = 18, WOLF = 23, WASP, BAT, DEMON, GIANT, FIREWASP, SHADOWWOLF, OGRE };
static const struct { uint32_t first, every; int least, most, each; uint8_t day[8], night[8]; } k_beasts[4] = {      /* half minutes; at once; so many a village; the strong ones last */
    { 0 },
    { 10, 5, 1, 2, 2, { WOLF, WASP, BAT, WOLF, WASP, WOLF, BAT, WOLF }, { ZOMBIE, BAT, WOLF, ZOMBIE, WOLF, ZOMBIE, BAT, ZOMBIE } },
    { 8, 4, 1, 3, 4, { WOLF, WASP, BAT, WOLF, SHADOWWOLF, FIREWASP, SHADOWWOLF, OGRE }, { ZOMBIE, BAT, WOLF, ZOMBIE, ZOMBIE, SHADOWWOLF, ZOMBIE, OGRE } },
    { 6, 3, 2, 4, 7, { WOLF, WASP, SHADOWWOLF, FIREWASP, OGRE, SHADOWWOLF, GIANT, DEMON }, { ZOMBIE, ZOMBIE, BAT, SHADOWWOLF, ZOMBIE, OGRE, GIANT, DEMON } } };
static uint32_t made(const uint32_t* a) {  /* as guest(), and what it answers */
    uint32_t r[8] = { g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi }, o;
    for (int n = 4; n >= 0; n--) { g_esp -= 4; MEM32(g_esp) = a[n]; }
    g_esp -= 4; MEM32(g_esp) = 0;
    g_ecx = 0x553F90;
    sub_00433BA0();
    o = g_eax;
    g_eax = r[0]; g_ecx = r[1]; g_edx = r[2]; g_ebx = r[3]; g_esp = r[4]; g_ebp = r[5]; g_esi = r[6]; g_edi = r[7];
    return o;
}
static int beast(const uint8_t* o) { return *(const uint32_t*)o && o[0xF7] == WILD && o[0xD4] == 104 && !(o[0x9D] & 0x10); }
static void hunts(uint32_t i) {            /* it goes for the nearest villager */
    const uint8_t* o = obj(i);
    uint32_t best = ~0u;
    int d0 = 1 << 30;
    for (uint32_t k = 0; k < 5000; k++) {
        const uint8_t* q = obj(k);
        if (!*(const uint32_t*)q || q[0xD4] != 103 || q[0xF7] > 3 || q[0x9D] & 0x10) continue;
        int dx = q[0xD8] - o[0xD8], dy = q[0xD9] - o[0xD9], d = dx * dx + dy * dy;
        if (d < d0) { d0 = d; best = k; }
    }
    if (best == ~0u) return;
    uint32_t a[3] = { obj_at(best), 1, 1 };
    guest(sub_0043F440, obj_at(i), 3, a);
}
/* Somewhere wild from where one can walk to this village: far from every flag and from everybody. */
static int wilds(int p) {
    static uint8_t seen[N * N], near_[N * N];
    static uint16_t q[N * N], fit[N * N];
    const uint8_t* c = (const uint8_t*)PTR(CELLS);
    int head = 0, tail = 0, n = 0;
    memset(seen, 0, sizeof seen); memset(near_, 0, sizeof near_);
    for (uint32_t i = 0; i < 5000; i++) {
        const uint8_t* o = obj(i);
        if (!*(const uint32_t*)o || o[0xD8] >= N || o[0xD9] >= N || o[0xF7] > 3) continue;
        int who = o[0xD4] == 103, r = o[0xD4] == 143 ? 26 : who ? 13 : 0;
        if (who && o[0xF7] == p && !tail) { q[tail++] = (uint16_t)(o[0xD9] * N + o[0xD8]); seen[q[0]] = 1; }
        for (int y = o[0xD9] - r; r && y <= o[0xD9] + r; y++) for (int x = o[0xD8] - r; x <= o[0xD8] + r; x++) if (x >= 0 && y >= 0 && x < N && y < N) near_[y * N + x] = 1;
    }
    while (head < tail) {
        int i = q[head++], x = i % N, y = i / N;
        if (x < 6 || y < 6 || x > N - 7 || y > N - 7) continue;
        if (!near_[i] && !c[i * 12 + 6]) fit[n++] = (uint16_t)i;
        static const int d[4] = { -1, 1, -N, N };
        for (int k = 0; k < 4; k++) if (!seen[i + d[k]] && walk(c[(i + d[k]) * 12])) { seen[i + d[k]] = 1; q[tail++] = (uint16_t)(i + d[k]); }
    }
    return n ? fit[(world_rand() << 15 | world_rand()) % n] : -1;
}
static void beasts(void) {
    int L = W->set.beasts, n = 0, lives = 0, p;
    uint32_t t = W->ticks, half = MINUTE / 2;
    if (!L) return;
    if (t % 50 == 0) for (uint32_t i = 0; i < 5000; i++) if (beast(obj(i))) {
        obj(i)[0x100] = obj(i)[0x101] = 0x80;      /* they would starve on the way */
        if (!MEM32(obj_at(i) + 0xC)) hunts(i);
        if (g_net_log && t % 400 == 0) { const uint8_t* q = MEM32(obj_at(i) + 0xC) ? (const uint8_t*)PTR(MEM32(obj_at(i) + 0xC)) : obj(i); fprintf(stderr, "[beasts] step %u: %u kind %u at %u,%u health %d of %d, after %u of village %u at %u,%u\n", t, i, obj(i)[0xF4], obj(i)[0xD8], obj(i)[0xD9], (int16_t)MEM16(obj_at(i) + 0xA0), (int16_t)MEM16(obj_at(i) + 0xA2), q[0xF4], q[0xF7], q[0xD8], q[0xD9]); }
    }
    if (t < k_beasts[L].first * half || (t - k_beasts[L].first * half) % (k_beasts[L].every * half)) return;
    for (uint32_t i = 0; i < 5000; i++) n += beast(obj(i));
    for (p = 0; p < 4; p++) lives += battle_lives(p);
    if (!lives) return;
    for (p = world_rand() & 3; !battle_lives(p); p = (p + 1) & 3) {}
    int at_ = wilds(p), room = k_beasts[L].each * lives - n, count = k_beasts[L].least + world_rand() % (k_beasts[L].most - k_beasts[L].least + 1);
    uint32_t kinds = 3 + (t / half - k_beasts[L].first) / k_beasts[L].every;
    if (at_ < 0 || room <= 0) return;
    if (count > room) count = room;
    const uint8_t* of = MEM32(0x484288) ? k_beasts[L].night : k_beasts[L].day;
    for (int k = 0; k < count; k++) {
        uint32_t kind = of[(uint32_t)world_rand() % (kinds < 8 ? kinds : 8)], x = (uint32_t)(at_ % N), y = (uint32_t)(at_ / N);
        if (k) { uint32_t u = x + (uint32_t)(world_rand() % 3) - 1, v = y + (uint32_t)(world_rand() % 3) - 1; if (walk(((const uint8_t*)PTR(CELLS))[(v * N + u) * 12])) x = u, y = v; }
        uint32_t a[5] = { WILD, 104, x << 16 | 0x8000, y << 16 | 0x8000, (uint32_t)MEM8(CELLS + 12 * (y * N + x) + 5) << 16 };
        uint32_t o = made(a);
        if (!o) return;
        guest(sub_00437F30, o, 1, &kind);
        hunts((o - MEM32(0x553F90)) / 314);
        if (g_net_log) fprintf(stderr, "[beasts] step %u: kind %u at %u,%u for village %d, %d there\n", t, kind, x, y, p, n + k + 1);
    }
    if (t == k_beasts[L].first * half) tell("Wild beasts have been seen%s", "", 0);
}

/* An attack on a friend's people or buildings becomes a walk to them. */
void battle_friendly(uint32_t m, uint32_t p, uint32_t (*team)(uint32_t)) {
    uint32_t id = MEM32(m + 6);
    if (MEM16(m) != 3 || id >= 5000) return;
    const uint8_t* o = obj(id);
    if (!*(const uint32_t*)o || o[0xF7] == p || o[0xF7] > 3 || team(o[0xF7]) != team(p) || !thing(o[0xD4])) return;
    MEM8(m) = 2; MEM8(m + 5) = o[0xD8]; MEM8(m + 6) = o[0xD9];
}

/* ------------------------------------------------------------- who has won */

static void tell(const char* fmt, const char* a, int b) {
    char s[90];
    _snprintf(s, sizeof s - 1, fmt, a, b); s[89] = 0;
    fprintf(stderr, "[battle] step %u: %s\n", W->ticks, s);
    net_line(s);
}
static int reached(int p) {                /* of the way to the goal, in hundredths */
    if (W->set.goal == B_PEOPLE) return (int)people(p) * 100 / PEOPLE_GOAL;
    if (W->set.goal == B_GOLD) { int g = (int)MEM32(BLOCK(p) + 0x4A) - k_battle_gold[W->set.gold]; return g < 0 ? 0 : g / (GOLD_GOAL / 100); }
    return 0;
}
static void ends(int team) { W->over = (uint8_t)(team + 1); fprintf(stderr, "[battle] step %u: over, team %d has won\n", W->ticks, team + 1); if (net_live) net_ending(); }
void battle_step(void) {
    int teams = 0, persons = 0;
    if (!battle_on()) return;
    static const uint8_t sick[3] = { 0, 4, 15 };
    MEM8(0x5E5CC1) = sick[W->set.sick]; MEM8(0x5E5CC0) = W->set.build == B_SIMPLE ? 2 : 5;
    for (uint32_t p = 0; p < 4; p++) for (uint32_t i = 0; i < 7; i++) MEM8(BLOCK(p) + 0x9E0 + i) = 1;      /* the wizards' spells: in the story a mission or a scroll gives them, and here there is neither */
    W->ticks++;
    build_step(W->ticks);
    if (g_net_fall > 0 && W->ticks == (uint32_t)g_net_fall) quick_kill(1);
    if (g_net_fall == -1) { if (W->ticks == 300) W->ticks = 30 * MINUTE - 900; }      /* tests: the last seconds */
    else if (g_net_fall < 0 && W->ticks % 300 == 0) MEM32(BLOCK(1) + 0x4A) += (uint32_t)-g_net_fall;      /* tests: the second village grows rich */
    if (g_net_log && W->ticks % MINUTE == 0) for (int p = 0; p < 4; p++) if (battle_lives(p)) {
        int x, y;
        fprintf(stderr, "[battle] minute %u, village %d: person %u, %u people, %d soldiers, %d gold\n", W->ticks / MINUTE, p, MEM32(BLOCK(p) + 0x44), people(p), army(p, NULL, &x, &y), (int)MEM32(BLOCK(p) + 0x4A));
    }
    if (W->over || W->ticks < 20) return;
    beasts();
    for (int p = 0; p < 4; p++) {
        if (W->fallen >> p & 1) continue;
        if (!people(p)) { W->fallen |= 1 << p; tell("%s's village has fallen", W->name[p], 0); continue; }
        teams |= 1 << W->set.team[p];
        if (W->set.who[p] == B_PERSON) persons = 1;
        if (!MEM32(BLOCK(p) + 0x44)) computer(p);
    }
    if (!teams || !persons) { ends(254); return; }
    if (!(teams & (teams - 1))) { int t = 0; while (!(teams >> t & 1)) t++; ends(t); return; }
    if (W->set.goal == B_PEOPLE || W->set.goal == B_GOLD) {
        int best = -1;
        for (int p = 0; p < 4; p++) {
            if (W->fallen >> p & 1 || (W->set.goal == B_GOLD && W->set.who[p] == B_COMPUTER)) continue;      /* its gold is given to it */
            int r = reached(p);
            if (r >= 100 && (best < 0 || r > reached(best))) best = p;
            if (r >= 50 && W->half[p] < 1) { W->half[p] = 1; tell("%s is halfway to the goal", W->name[p], 0); }
            if (r >= 90 && W->half[p] < 2) { W->half[p] = 2; tell("%s has almost reached the goal!", W->name[p], 0); }
        }
        if (best >= 0) { tell("%s has reached the goal", W->name[best], 0); ends(W->set.team[best]); }
    } else if (W->set.goal == B_TIME) {
        static const uint8_t say[] = { 15, 5, 1 };
        uint32_t end = 30 * MINUTE;
        for (int i = 0; i < 3; i++) if (W->ticks == end - say[i] * MINUTE) tell(say[i] > 1 ? "%s%d minutes left" : "%s%d minute left", "", say[i]);
        if (W->ticks < end) return;
        int score[4] = { 0 }, best = -1;   /* a villager counts for a hundred gold */
        for (int p = 0; p < 4; p++) if (!(W->fallen >> p & 1)) score[W->set.team[p]] += (int)people(p) * 100 + (W->set.who[p] == B_COMPUTER ? 0 : (int)MEM32(BLOCK(p) + 0x4A) / 10);
        for (int t = 0; t < 4; t++) if (teams >> t & 1 && (best < 0 || score[t] > score[best])) best = t;
        ends(best);
    }
}
void battle_show(void) {
    static uint32_t shown;
    if (!battle_on() || !W->over) { shown = 0; return; }
    if (shown) return;
    shown = 1;
    uint32_t a = W->over == W->set.team[me()] + 1 ? 1 : 2, b = BLOCK(me());
    char s[120] = "You have won the battle!";
    if (a == 2) {
        int n = 0;
        s[0] = 0;
        for (int p = 0; p < 4; p++) if (W->set.who[p] != B_CLOSED && W->over == W->set.team[p] + 1) n += sprintf(s + n, "%s%.20s", n ? ", " : "You have lost. Won by: ", W->name[p]);
        if (!n) strcpy(s, "You have lost: the computers have won");
    }
    net_line(s); netui_note(s);
    if (a == 1) ach_quick();
    MEM8(b + 0x450) = 0;
    guest(sub_00428CE0, b, 1, &a);
}
