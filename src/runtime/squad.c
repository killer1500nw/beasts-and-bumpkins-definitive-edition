/*
 * Beasts & Bumpkins - soldiers who fight as a group.
 *
 * In 1997 a soldier who was chosen never looked for an enemy, one who was hit on
 * his way somewhere did not hit back, and no more than four were called to
 * help against the same enemy. Here all who are near join in, one enemy after
 * the other, and go on to where they were sent when it is over.
 *
 * For what a person commands, and for the computer's villages too in Quick
 * Play and battles; in the story the enemies keep the rules of 1997, but for one
 * thing: on a raid they no longer walk past armed men (see raiders). All of
 * it happens in the step of the world and is kept in the world: it comes out the
 * same on every computer, and save states have it.
 */
#include "bb.h"
#include "net.h"
#include "battle.h"
#include "walk.h"
#include "recomp_funcs.h"
#include <stdlib.h>

extern int g_net_log;

#define BLOCK(p)  (0x554FBCu + 0xD00u * (p))
#define OBJECTS   MEM32(0x553F90)
#define SPOT(o)   MEM16((o) + 0x134)      /* build.c's PREY and TRIED, which only villagers use: here a square, */
#define MODE(o)   MEM8((o) + 0x136)       /* and what it is */
#define REST(o)   MEM8((o) + 0x137)       /* no way to the enemy: for so long he leaves those far off alone */
enum { GUARD = 0xA1, BACK, GO, TOLD };    /* his post; where he was going; not to stop on the way; the enemy was picked for him */
enum { TRY = 0x40, TRIES = 0x43 };         /* in REST: how often he looked for another way to his enemy */
enum { STAND = 22, EACH = 8, NEARBY = 12, PASSING = 6, POST = 3, ROUND = 8, TIRED = 24, FIGHTER = 0x200000, UNSEEN = 0x2801000 };
#define X(o) MEM8((o) + 0xD8)
#define Y(o) MEM8((o) + 0xD9)
#define FOE_OF(o) MEM32((o) + 0xC)
#define HEALTH(o) ((int16_t)MEM16((o) + 0xA0))

static int g_off, g_hand, g_test, g_told, g_x, g_y;      /* the tests */
static void test_look(void);
void bb_manner(void);
static int far_(int x, int y, uint32_t o) { int dx = abs(x - X(o)), dy = abs(y - Y(o)); return dx > dy ? dx : dy; }
static uint32_t id_of(uint32_t o) { return (o - OBJECTS) / 314; }
static int ours(uint32_t p) { return p < 4 && !g_off && (battle_on() || quick_on() || MEM32(BLOCK(p) + 0x44) == 1); }
static uint32_t team(uint32_t o) { return battle_team(MEM8(o + 0xF7)); }
static int alive(uint32_t o) { return MEM32(o) && (MEM8(o + 0xD4) == 103 || MEM8(o + 0xD4) == 104) && HEALTH(o) > 0 && !(MEM32(o + 0x9C) & UNSEEN) && !bb_safe(o); }
static int soldier(uint32_t o) {          /* those with rules of their own (build.c) keep them */
    return MEM8(o + 0xD4) == 103 && MEM32(o + 0x9C) & FIGHTER && ours(MEM8(o + 0xF7)) && MEM8(o + 0xF4) != 17 && MEM8(o + 0xF3) && !build_soldier(o);
}
static int still(uint32_t o) { return (MEM8(o + 0xF1) >= MEM8(o + 0xF0) || !MEM8(o + 0x11D)) && !MEM32(o + 0x6E) && !MEM32(o + 0x72); }
/* Badly hurt and running for his life (0x444420). A sword never gets there in time, and
 * whoever runs after him leaves the others to be beaten: he is let go. An arrow flies faster. */
static int flees(uint32_t e) { return MEM8(e + 0xD4) == 103 && MEM32(e + 0x9C) & FIGHTER && HEALTH(e) < 20 && !FOE_OF(e) && MEM8(e + 0x11D); }
static int reach(uint32_t o) { return MEM8(o + 0x12A); }
static void charge(uint32_t o, uint32_t enemy) { uint32_t a[3] = { enemy, 1, 0 }; guest(sub_0043F440, o, 3, a); }
static void walk(uint32_t o, uint32_t spot) { uint32_t a[3] = { spot & 0xFF, spot >> 8 & 0xFF, 1 }; guest(sub_0043FAE0, o, 3, a); }

/* Where he goes when the fight is over: on to where he was sent, or back to where he stood. */
static void recall(uint32_t o) {
    if (MODE(o)) return;
    MODE(o) = BACK;
    SPOT(o) = still(o) ? (uint16_t)(X(o) | Y(o) << 8) : (uint16_t)(MEM8(o + 0xDD) | MEM8(o + 0xDE) << 8);
}

/* ---- a path clicked out ----
 * With Shift, each click on the land is one more point, and the chosen go from
 * one to the next, in the straight line where there is one (path.c). On the way they do not
 * stop to fight: a step aside may be onto a trap. At the end of it whoever finds
 * the place taken stays behind on the path, one after the other, for the same reason.
 * Any other order ends it. It lies in the world's memory after the host's own part, where
 * states from before have zeros. */
typedef struct { uint32_t mark, tick; Walk w[WALKS]; } Walks;
#define PATHS ((Walks*)PTR(BB_ARENA + 0x4000))
typedef char paths_have_room[sizeof(bb_state) <= 0x4000 && 0x4000 + sizeof(Walks) <= 0x10000 ? 1 : -1];
#define CLAIM(x, y) MEM8(0x559B64u + 12u * ((y) * 192u + (x)))      /* the villages whose people are on their way to this square */
#define HERE(x, y)  MEM32(0x559B68u + 12u * ((y) * 192u + (x)))     /* 1: somebody stands there */
static void walks_ready(uint32_t tick) {                 /* a count that jumps is another world */
    if (PATHS->mark != 0x4B4C4157 || PATHS->tick != tick) memset(PATHS, 0, sizeof(Walks)), PATHS->mark = 0x4B4C4157;
    PATHS->tick = tick;
}
static Walk* walk_of(uint32_t o) {
    uint16_t id = (uint16_t)(id_of(o) + 1);
    if (PATHS->mark != 0x4B4C4157) return NULL;
    for (int i = 0; i < WALKS; i++) if (PATHS->w[i].id == id && PATHS->w[i].of == MEM8(o + 0xF7)) return &PATHS->w[i];
    return NULL;
}
const Walk* squad_walk(uint32_t o) { return walk_of(o); }
static void walk_drop(uint32_t o) { Walk* w = walk_of(o); if (w) memset(w, 0, sizeof *w); }
static int walker(uint32_t o) { return MEM32(o) && MEM8(o + 0xD4) == 103 && HEALTH(o) > 0 && !(MEM8(o + 0x9D) & 0x10); }
static int busy_(uint32_t o) { return FOE_OF(o) || MEM32(o + 0x18) || MEM32(o + 0x10) || MEM32(o + 0x28) || MEM8(o + 0xF2) || MEM8(o + 0xF6); }
static void walk_end(Walk* w, uint32_t o) { w->done = 1; w->ex = X(o); w->ey = Y(o); if (soldier(o) && MODE(o) == GO) MODE(o) = 0; }
/* On to the next point, or the rest of the way to this one. 0: there is no way. */
static int walk_on(Walk* w, uint32_t o) {
    static uint8_t to[WALK_STEPS][2];
    int gx = w->xy[w->at][0], gy = w->xy[w->at][1], straight;
    int n = bb_route(o, X(o), Y(o), gx, gy, to, &straight);
    if (n < 0) return 0;
    uint8_t mine = (uint8_t)(1u << (MEM8(o + 0xF7) & 7));
    if (w->at == w->n - 1 && n && to[n - 1][0] == gx && to[n - 1][1] == gy)       /* the last one */
        while (n && ((CLAIM(to[n - 1][0], to[n - 1][1]) & mine && !(to[n - 1][0] == MEM8(o + 0xDD) && to[n - 1][1] == MEM8(o + 0xDE) && !still(o))) || HERE(to[n - 1][0], to[n - 1][1]) & 1)) n--;
    if (!n) { walk_end(w, o); return 1; }
    int x = to[n - 1][0], y = to[n - 1][1];
    uint32_t stands = HERE(x, y) & 1, a[2] = { (uint32_t)x << 16 | 0x8000, (uint32_t)y << 16 | 0x8000 };
    CLAIM(x, y) &= (uint8_t)~mine; HERE(x, y) &= ~1u;                             /* only passing: whoever is there does not matter */
    bb_route_lay(to, n);
    guest(sub_004418A0, o, 2, a);
    bb_route_lay(NULL, 0);
    HERE(x, y) |= stands;
    w->ex = (uint8_t)x; w->ey = (uint8_t)y; w->straight = (uint8_t)straight; w->done = 0;
    if (soldier(o)) { MODE(o) = GO; SPOT(o) = 0; REST(o) = 0; }
    return 1;
}
void squad_path(uint32_t p, int x, int y) {
    uint32_t b = BLOCK(p);
    walks_ready(MEM32(0x4842C4));
    for (uint32_t i = 0; i < MEM8(b + 0x451) && i < 32; i++) {
        uint32_t o = MEM32(b + 0x452 + 4 * i);
        if (o >= 5000 || !walker(o = OBJECTS + 314 * o) || MEM8(o + 0xF7) != p || MEM8(o + 0xF2) == 0x73) continue;
        Walk* w = walk_of(o);
        if (w && w->n) {
            uint8_t* last = w->xy[w->n - 1];
            if (w->n >= WALK_MOST || (last[0] == x && last[1] == y)) continue;
            int fell_short = w->ex != last[0] || w->ey != last[1];                /* first to where the others stand: this path is the safe one */
            w->xy[w->n][0] = (uint8_t)x; w->xy[w->n++][1] = (uint8_t)y;
            if (!w->done) continue;
            w->at = (uint8_t)(w->n - 1 - fell_short);
            w->done = 0; w->tries = 0;
        }
        else {
            for (w = PATHS->w; w < PATHS->w + WALKS && w->id; w++) {}
            if (w == PATHS->w + WALKS) return;
            uint32_t a[3] = { (uint32_t)x, (uint32_t)y, 1 };
            guest(sub_0043FAE0, o, 3, a);                                         /* whatever he did before is over */
            memset(w, 0, sizeof *w);
            w->id = (uint16_t)(id_of(o) + 1); w->of = (uint8_t)p; w->n = 1;
            w->sx = X(o); w->sy = Y(o); w->xy[0][0] = (uint8_t)x; w->xy[0][1] = (uint8_t)y;
        }
        build_sent(o, 0);
        if (!walk_on(w, o)) memset(w, 0, sizeof *w);
    }
}
int squad_path_end(int* x, int* y, int* n) {
    uint32_t b = BLOCK(MEM8(0x4843F0)), first = 0;
    for (uint32_t i = 0; i < MEM8(b + 0x451) && i < 32; i++) {
        uint32_t o = MEM32(b + 0x452 + 4 * i);
        if (o >= 5000 || !walker(o = OBJECTS + 314 * o) || MEM8(o + 0xF7) != MEM8(0x4843F0)) continue;
        const Walk* w = walk_of(o);
        if (w && w->n) { *x = w->xy[w->n - 1][0]; *y = w->xy[w->n - 1][1]; *n = w->n; return (int)o; }
        if (!first) first = o;
    }
    if (first) { *x = X(first); *y = Y(first); *n = 0; }
    return (int)first;
}
static void walks_step(void) {
    walks_ready(PATHS->mark == 0x4B4C4157 && PATHS->tick + 1 == MEM32(0x4842C4) ? PATHS->tick : MEM32(0x4842C4));
    PATHS->tick = MEM32(0x4842C4);
    for (int i = 0; i < WALKS; i++) {
        Walk* w = &PATHS->w[i];
        if (!w->id) continue;
        uint32_t o = OBJECTS + 314u * (w->id - 1u);
        if (!walker(o) || MEM8(o + 0xF7) != w->of || busy_(o)) { memset(w, 0, sizeof *w); continue; }
        if (g_net_log && !w->done) {                     /* --net-log: every square he treads on */
            static uint16_t at[WALKS];
            uint16_t now = (uint16_t)(X(o) | Y(o) << 8);
            if (now != at[i]) fprintf(stderr, "[walk] %u: %u,%u, health %d\n", w->id - 1u, X(o), Y(o), HEALTH(o)), at[i] = now;
        }
        if (w->done) { if (!still(o) || far_(w->ex, w->ey, o) > 1) memset(w, 0, sizeof *w); continue; }
        if (!still(o)) { if (soldier(o)) MODE(o) = GO; continue; }
        if (X(o) == w->xy[w->at][0] && Y(o) == w->xy[w->at][1]) {
            w->tries = 0;
            if (++w->at >= w->n) { w->at = (uint8_t)(w->n - 1); walk_end(w, o); continue; }
        }
        else if (w->at == w->n - 1 && X(o) == w->ex && Y(o) == w->ey) { walk_end(w, o); continue; }
        else if (++w->tries > 6) { walk_end(w, o); continue; }
        if (!walk_on(w, o)) walk_end(w, o);                                       /* something was built there: he stays, on the path */
    }
}

/* ---- raiders in the story ----
 * A computer's village sends its soldiers to a square near the other's flag, and
 * then at one of its people or buildings (0x428010). On the way they looked at
 * nobody: they walked past the guards posted against them, who came running
 * after. Now a raider who comes near an armed man fights him, and when it is over
 * goes on. Whom he can not get to he soon leaves alone. He takes no other order meanwhile:
 * the village gives one every few seconds. MODE is HALT or PASS here, REST the time left. */
enum { HALT = 0xA6, PASS, PATIENCE = 20, IGNORES = 40, NOWHERE = 0xFFFF };
static int raider(uint32_t o) {
    uint32_t p = MEM8(o + 0xF7), f = MEM8(o + 0xF4);
    if (p > 3 || g_off || MEM32(G_MODE) != 2 || ours(p) || MEM8(o + 0xD4) != 103 || !(MEM32(o + 0x9C) & FIGHTER)) return 0;
    if (f != 6 && f != 7 && f != 8 && f != 16 && f != 19) return 0;
    return !MEM32(BLOCK(p) + 0x44) && !(MEM32(BLOCK(p) + 0xC00) & 2);      /* those who raid at all */
}
static int armed_foe(uint32_t o, uint32_t e) { return MEM8(e + 0xD4) == 103 && MEM32(e + 0x9C) & FIGHTER && alive(e) && team(e) != team(o); }
static uint32_t in_his_way(uint32_t o) {
    uint32_t best = 0;
    int least = 1000;
    for (uint32_t e = MEM32(0x554F98); e; e = MEM32(e + 4)) {
        if (!armed_foe(o, e) || flees(e)) continue;
        int d = far_(X(o), Y(o), e), at_me = FOE_OF(e) == o;
        if (d > (at_me && MEM8(o + 0x12C) > PASSING ? MEM8(o + 0x12C) : PASSING)) continue;
        if (MODE(o) == PASS && d > 1) continue;
        d = d * 2 - at_me;
        if (d < least) least = d, best = e;
    }
    return best;
}
static void raid_on(uint32_t o) { uint32_t to = SPOT(o); if (MODE(o) != PASS) MODE(o) = 0; SPOT(o) = NOWHERE; if (to != NOWHERE) walk(o, to); }
static void raid_think(uint32_t o) {
    uint32_t e = FOE_OF(o), f = MEM8(o + 0xF2), to;
    if (MODE(o) != HALT && MODE(o) != PASS) MODE(o) = 0;
    if ((f && f != 7) || MEM8(o + 0xF6) || MEM8(o + 0xFB) || MEM32(o + 0x18) || MEM32(o + 0x10) || MEM32(o + 0x28) || MEM32(o + 0x9C) & 0xC000000 || HEALTH(o) < 20) { MODE(o) = 0; return; }
    if (MODE(o) == PASS && (!REST(o) || !--REST(o))) MODE(o) = 0;
    if (MODE(o) == HALT && e) {
        if (armed_foe(o, e) && !flees(e)) {
            if (far_(X(o), Y(o), e) <= reach(o) && MEM32(0x4842C4) / EACH % 16) return;      /* a fight has its time, but not for ever: he may stand behind a wall */
            if (REST(o) && REST(o) <= PATIENCE && --REST(o)) return;
            MODE(o) = PASS; REST(o) = IGNORES;
        }
        charge(o, 0);
        if (MODE(o) == PASS) { raid_on(o); return; }
        e = 0;
    }
    if (MODE(o) != HALT) {
        if (e && (armed_foe(o, e) || far_(X(o), Y(o), e) <= reach(o))) return;   /* has his fight */
        if (!e && still(o)) return;                                               /* he is there, and looks round as ever */
        to = e ? NOWHERE : (uint32_t)(MEM8(o + 0xDD) | MEM8(o + 0xDE) << 8);
    }
    else to = SPOT(o);
    uint32_t foe = in_his_way(o);
    if (foe) { MODE(o) = HALT; REST(o) = PATIENCE; SPOT(o) = (uint16_t)to; charge(o, foe); }
    else if (MODE(o) == HALT) raid_on(o);
}
/* His village's order: later, if he is in a fight. */
static int raid_waits(uint32_t o, uint32_t to) {
    if (!raider(o) || MODE(o) != HALT || !FOE_OF(o) || HEALTH(o) < 20) return 0;
    SPOT(o) = (uint16_t)to;
    return 1;
}

/* ---- orders ---- */
/* Sent somewhere. The same place again, or away from a fight: he goes and does not stop. */
void bb_walk(void) {
    uint32_t o = g_ecx, x = ARG(0) & 0xFF, y = ARG(1) & 0xFF;
    walk_drop(o);
    if (raid_waits(o, x | y << 8)) { RET(0, 3); return; }
    if (soldier(o)) {
        int again = (!still(o) && abs((int)x - MEM8(o + 0xDD)) < 3 && abs((int)y - MEM8(o + 0xDE)) < 3);
        MODE(o) = FOE_OF(o) || again ? GO : 0;
        SPOT(o) = 0; REST(o) = 0;
    }
    else if (ARG(2)) build_sent(o, 0);
    sub_0043FAE0();
}
void bb_charge(void) {                    /* an enemy was picked for him */
    uint32_t o = g_ecx;
    walk_drop(o);
    if (raid_waits(o, NOWHERE)) { RET(0, 3); return; }
    if (soldier(o)) { MODE(o) = ARG(0) ? TOLD : 0; SPOT(o) = 0; REST(o) = 0; }
    sub_0043F440();
}
/* The hand. Every order to walk lights it, so pressed after one it would only
 * have gone out: the first press sets a post, the next one lifts it, and for
 * all who are chosen alike. */
void squad_stand(uint32_t o) {
    static int on;
    walk_drop(o);
    if (!soldier(o)) return;
    uint32_t b = BLOCK(MEM8(o + 0xF7)), n = MEM8(b + 0x451), in = 0;
    for (uint32_t i = 0; i < n && i < 32; i++) in |= MEM32(b + 0x452 + 4 * i) == id_of(o);
    if (!in) on = MODE(o) != GUARD;
    else if (MEM32(b + 0x452) == id_of(o)) {
        on = 0;
        for (uint32_t i = 0; i < n && i < 32; i++) {
            uint32_t q = MEM32(b + 0x452 + 4 * i);
            if (q < 5000 && MEM32(q = OBJECTS + 314 * q) && soldier(q) && MODE(q) != GUARD) on = 1;
        }
    }
    MODE(o) = on ? GUARD : 0; REST(o) = 0;
    SPOT(o) = on ? (uint16_t)(X(o) | Y(o) << 8) : 0;
    ARG(1) = on ? STAND : 0;
}
/* Another order, to guard somebody: his post is given up. */
void squad_leave(uint32_t o) { walk_drop(o); if (soldier(o) && MODE(o) == GUARD) { MODE(o) = 0; SPOT(o) = 0; REST(o) = 0; } }
/* What the hand would do to the chosen: 1 set posts, 0 lift them, -1 none of them is a soldier. */
int squad_hand(void) {
    uint32_t b = BLOCK(MEM8(0x4843F0)), n = MEM8(b + 0x451);
    int on = -1;
    for (uint32_t i = 0; i < n && i < 32; i++) {
        uint32_t q = MEM32(b + 0x452 + 4 * i);
        if (q >= 5000 || !MEM32(q = OBJECTS + 314 * q) || !soldier(q)) continue;
        if (MODE(q) != GUARD) return 1;
        on = 0;
    }
    return on;
}
/* The look round for enemies of 1997: not at his post, nor on his way through, nor at what he could not get to. */
void bb_look(void) {
    uint32_t o = g_ecx, had = FOE_OF(o);
    if (!soldier(o)) { sub_004473A0(); return; }
    if (MODE(o) == GUARD || MODE(o) == GO || (REST(o) && REST(o) <= TIRED)) { RET(0, 0); return; }
    if (had) { sub_004473A0(); return; }
    int none = MODE(o) == 0;
    recall(o);
    sub_004473A0();
    if (FOE_OF(o) && flees(FOE_OF(o)) && (reach(o) <= 2 || far_(X(o), Y(o), FOE_OF(o)) > reach(o))) charge(o, 0);
    if (none && !FOE_OF(o)) { MODE(o) = 0; SPOT(o) = 0; }
}
int squad_guards(uint32_t o) { return soldier(o) && MODE(o) == GUARD; }

/* ---- blows ---- */
/* A footman's mace head flies two squares, three for a veteran, and burst on the first square with
 * anything on it (0x44E271): with a tree between him and the enemy he beat the tree, which takes
 * no harm, for good. Trees, rocks and the like no longer stop it short of where it was aimed. */
uint8_t bb_over(uint32_t mace, uint8_t in_way) {
    static const uint8_t wild[] = { 0, 5, 6, 48, 49, 55, 57, 83, 131, 142, 201, 205, 215, 218 };      /* as k_wild in build.c */
    if (!in_way || MEM8(mace + 0xD4) != 0x94) return in_way;
    int found = 0;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
        if (X(o) != X(mace) || Y(o) != Y(mace) || MEM32(o + 0x9C) & 0x801000) continue;
        if (memchr(wild, MEM8(o + 0xD4), sizeof wild)) found = 1;
    }
    return found && (X(mace) != MEM8(mace + 0xE3) || Y(mace) != MEM8(mace + 0xE4)) ? 0 : in_way;
}
/* Each comrade who fights the same enemy adds 15 in the hundred, up to 60. */
uint32_t bb_blow(uint32_t victim, uint32_t from, uint32_t damage) {
    if (from && damage) ui_struck(victim, from);
    if (!from || !damage || damage > 10000 || FOE_OF(from) != victim || !soldier(from)) return damage;
    if (MEM8(victim + 0xD4) != 103 && MEM8(victim + 0xD4) != 104) return damage;
    uint32_t n = 0, t = team(from);
    for (uint32_t o = MEM32(0x554F98); o && n < 4; o = MEM32(o + 4))
        if (o != from && FOE_OF(o) == victim && MEM8(o + 0xF2) == 7 && soldier(o) && team(o) == t && HEALTH(o) > 0) n++;
    return damage + damage * 15 * n / 100;
}

/* ---- each step ---- */
enum { MOST = 1024 };
static struct { uint32_t o, by; uint8_t team; } g_foe[MOST];      /* by: the villages' teams it fights with, a bit each */
static int g_foes;
static int crowd(uint32_t enemy, uint32_t t) {        /* who stands or runs at it already, with a sword */
    int n = 0;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (FOE_OF(o) == enemy && MEM8(o + 0xD4) == 103 && team(o) == t && reach(o) <= 2) n++;
    return n;
}
static uint32_t pick(uint32_t o, int passing) {
    uint32_t best = 0, t = team(o);
    int least = 1 << 30, post = MODE(o) == GUARD, sees = MEM8(o + 0x12C);
    for (int i = 0; i < g_foes; i++) {
        uint32_t e = g_foe[i].o, at = FOE_OF(e);
        if (g_foe[i].team == t) continue;
        int d = far_(X(o), Y(o), e), me = at == o, busy = g_foe[i].by >> t & 1;
        int limit = passing ? PASSING : busy ? NEARBY : sees;
        if (d > limit && d > reach(o)) continue;
        if (flees(e) && (reach(o) <= 2 || d > reach(o))) continue;
        if (passing && !me && !(at && MEM8(at + 0xD4) == 103 && team(at) == t && MEM32(at + 0x9C) & FIGHTER)) continue;
        if (post && far_(SPOT(o) & 0xFF, SPOT(o) >> 8, e) > POST + (reach(o) > 2 ? reach(o) : 1)) continue;
        if (REST(o) && REST(o) <= TIRED && d > reach(o)) continue;
        int c = busy ? crowd(e, t) : 0;
        if (c >= ROUND && reach(o) <= 2 && d > 2) continue;                  /* no room left: another one */
        int score = d * 8 + HEALTH(e) / 32 - (c > 4 ? 4 : c) * 6 - me * 12;
        if (score < least) { least = score; best = e; }
    }
    return best;
}
static void think(uint32_t o) {
    uint32_t e = FOE_OF(o), f = MEM8(o + 0xF2);
    if (REST(o) > TIRED && (!e || REST(o) < TRY || REST(o) > TRIES)) REST(o) = 0;     /* old saves and the missions' files have anything there */
    if (REST(o) && REST(o) <= TIRED) REST(o)--;
    if (MODE(o) && (MODE(o) < GUARD || MODE(o) > TOLD)) { MODE(o) = 0; SPOT(o) = 0; }
    if ((f && f != 7) || MEM8(o + 0xF6) || MEM8(o + 0xFB) || MEM32(o + 0x18) || MEM32(o + 0x10) || MEM32(o + 0x28) || MEM32(o + 0x9C) & 0xC000000) return;      /* busy, inside, or with somebody he guards */
    if (MODE(o) == GO) { if (!still(o)) return; MODE(o) = 0; }
    if (e) {
        if (MODE(o) == TOLD) return;
        int lost = flees(e) && (reach(o) <= 2 || far_(X(o), Y(o), e) > reach(o));
        if (f == 7 && !lost) return;
        if (MODE(o) == GUARD && far_(SPOT(o) & 0xFF, SPOT(o) >> 8, e) > POST + 1 + reach(o)) { charge(o, 0); walk(o, SPOT(o)); return; }
        if (!lost && far_(X(o), Y(o), e) <= reach(o)) return;
        for (int i = 0; i < g_foes; i++) if (g_foe[i].o != e && FOE_OF(g_foe[i].o) == o && far_(X(o), Y(o), g_foe[i].o) <= 2) { charge(o, g_foe[i].o); return; }      /* runs after one, and another strikes him */
        if (lost) charge(o, 0);
        else if (still(o)) {
            uint32_t a[2] = { e, 0 };
            REST(o) = REST(o) < TRY ? TRY : REST(o) + 1;
            if (REST(o) < TRIES) { guest(sub_0043FD10, o, 2, a); return; }
            REST(o) = TIRED; charge(o, 0);                                   /* he can not get there */
        }
        else if (reach(o) > 2 || far_(X(o), Y(o), e) < 3 || crowd(e, team(o)) <= ROUND) return;
        uint32_t other = pick(o, 0);
        if (other && other != e) charge(o, other);
        return;
    }
    if (MODE(o) == TOLD) MODE(o) = 0;
    int passing = !still(o);
    if (HEALTH(o) >= 20 && (e = pick(o, passing)) != 0) {
        recall(o);
        charge(o, e);
        return;
    }
    if (passing) return;
    if (MODE(o) == BACK) { uint32_t to = SPOT(o); MODE(o) = 0; SPOT(o) = 0; if (far_(to & 0xFF, to >> 8, o) > 1) walk(o, to); }
    else if (MODE(o) == GUARD && !REST(o) && far_(SPOT(o) & 0xFF, SPOT(o) >> 8, o) > 1) { walk(o, SPOT(o)); REST(o) = 8; }
}
void squad_step(void) {
    uint32_t tick = MEM32(0x4842C4), any = 0;
    if (g_test) test_look();
    walks_step();
    g_foes = 0;
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
        if (MEM8(o + 0xD4) == 103 && !(MEM32(o + 0x9C) & FIGHTER) && MODE(o) >= GUARD && MODE(o) <= TOLD) { MODE(o) = 0; SPOT(o) = 0; }      /* a soldier no more */
        if ((tick + id_of(o)) % EACH == 0 && soldier(o)) any = 1;
        if (g_foes < MOST && alive(o)) { g_foe[g_foes].o = o; g_foe[g_foes].by = 0; g_foe[g_foes++].team = (uint8_t)team(o); }
    }
    for (uint32_t o = MEM32(0x554F98), next; o; o = next) {
        next = MEM32(o + 4);
        if ((tick + id_of(o)) % EACH == 0 && raider(o) && HEALTH(o) > 0 && !(MEM32(o + 0x9C) & 0x801000)) raid_think(o);
    }
    if (!any) return;
    for (int i = 0; i < g_foes; i++) {     /* who fights whom */
        uint32_t at = FOE_OF(g_foe[i].o);
        if (!at) continue;
        if (MEM8(at + 0xD4) == 103 && team(at) < 8) g_foe[i].by |= 1u << team(at);
        if (MEM32(g_foe[i].o + 0x9C) & FIGHTER && g_foe[i].team < 8) for (int k = 0; k < g_foes; k++) if (g_foe[k].o == at) g_foe[k].by |= 1u << g_foe[i].team;
    }
    for (uint32_t o = MEM32(0x554F98), next; o; o = next) {
        next = MEM32(o + 4);
        if ((tick + id_of(o)) % EACH == 0 && HEALTH(o) > 0 && !(MEM32(o + 0x9C) & 0x801000) && soldier(o)) think(o);
    }
}
/* --build 7008,XYZ,HOW@TICK: X footmen of the first village against Y fighters of kind 8 of nobody's,
 * for the tests. HOW: 0 they stand and are chosen, 1 not chosen, 2 the hand is on, 3 sent past the enemy, 4 the same, told twice, 5 the hand is pressed, 6 pressed twice; and 10 more: the rules of 1997. */
void squad_test(int who, int how) {
    int n = who / 100, m = who / 10 % 10, k = 0, cx = 96, cy = 96, best = -1;
    for (int y = 40; y < 150; y += 3) for (int x = 40; x < 150; x += 3) {      /* the most open spot */
        int free_ = 0;
        for (int j = -12; j <= 12; j++) for (int i = -14; i <= 14; i++) free_ += !MEM8(0x559B66u + 12u * (uint32_t)((y + j) * 192 + x + i)) && !MEM8(0x559B60u + 12u * (uint32_t)((y + j) * 192 + x + i) + 1);
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if ((MEM8(o + 0xD4) == 103 || MEM8(o + 0xD4) == 104) && far_(x, y, o) < 20) { free_ = 0; break; }
        if (free_ > best) best = free_, cx = x, cy = y;
    }
    g_off = how >= 10; how %= 10;
    uint32_t b = BLOCK(0);
    for (int i = 0; i < n + m; i++) {
        int mine = i < n, r = mine ? i : i - n, x = cx + (mine ? -4 : how == 3 || how == 4 ? 1 : 7) + r % 3, y = cy - 2 + r / 3 * 2 + ((how == 3 || how == 4) && !mine ? 2 : 0);
        uint32_t a[5] = { mine ? 0 : 4, 103, (uint32_t)x << 16 | 0x8000, (uint32_t)y << 16 | 0x8000, (uint32_t)MEM8(0x559B65u + 12u * (uint32_t)(y * 192 + x)) << 16 }, kind = mine ? 7 : 8, stand = 22, o;
        guest(sub_00433BA0, 0x553F90, 5, a);
        for (o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == 103 && MEM8(o + 0xF7) == a[0] && X(o) == x && Y(o) == y) break;
        if (!o) continue;
        guest(sub_00437F30, o, 1, &kind);
        guest(sub_00438220, o, 1, &stand);
        if (mine) {
            if (how != 1) { MEM32(b + 0x452 + 4 * (uint32_t)k++) = id_of(o); MEM8(b + 0x451) = (uint8_t)k; MEM8(o + 0x12D) |= 1; }
            if (how == 2 && !g_off) { MODE(o) = GUARD; SPOT(o) = (uint16_t)(X(o) | Y(o) << 8); }
        }
    }
    g_hand = how >= 5 ? how - 4 : 0; g_told = how == 3 || how == 4 ? how - 2 : 0; g_x = cx; g_y = cy; g_test = 1;
}
static void test_look(void) {
    int n[2] = { 0, 0 }, h[2] = { 0, 0 }, fight = 0, arrived = 0, guards = 0;
    for (uint32_t o = MEM32(0x554F98), next; o; o = next) {
        next = MEM32(o + 4);
        int them = MEM8(o + 0xF7) == 4;
        if (MEM8(o + 0xD4) != 103 || (!them && MEM8(o + 0xF7)) || !(MEM32(o + 0x9C) & FIGHTER) || HEALTH(o) <= 0) continue;
        n[them]++; h[them] += HEALTH(o); fight += !them && MEM8(o + 0xF2) == 7; arrived += !them && far_(g_x + 11, g_y, o) < 4;
        if (g_hand && !them && (g_test == 2 || (g_hand == 2 && g_test == 4))) { uint32_t a[2] = { 2, MEM8(o + 0xFC) == STAND ? 0 : STAND }; guest(bb_manner, o, 2, a); }      /* as the button does (0x419D26) */
        guards += !them && squad_guards(o);
        if (g_told && !them && (g_test == 2 || (g_told == 2 && g_test == 4))) {
            uint32_t a[3] = { (uint32_t)g_x + 11, (uint32_t)g_y, 1 };
            if (g_off) guest(sub_0043FAE0, o, 3, a); else guest(bb_walk, o, 3, a);
        }
        if (them && g_test == 2 && !g_told) { uint32_t a[3] = { (uint32_t)g_x - 3, (uint32_t)g_y, 1 }; guest(sub_0043FAE0, o, 3, a); }
    }
    if (g_test % 60 == 1) fprintf(stderr, "[squad] %4d: ours %d health %d, %d fighting, %d arrived; theirs %d health %d; %d on guard\n", g_test, n[0], h[0], fight, arrived, n[1], h[1], guards);
    g_test++;
}
