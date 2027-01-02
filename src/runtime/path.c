/*
 * The villagers' way-finding (the loops in sub_00451C00), done directly.
 *
 * The game looks for a way by spreading out from where the villager stands,
 * square by square, until it meets the goal. For a goal far off or out of reach
 * that is most of the map, twice, and everything waits. This is the same search
 * in the same order with the same limit, so it finds the same ways, faster;
 * only the limit for far goals is put right (bb_path).
 * --check-paths runs the game's own beside it and compares all they wrote.
 *
 * Whoever is held up by fences, walls and water gets a better one: way() below.
 */
#include "bb.h"
#include "battle.h"
#include "walk.h"
#include <stdlib.h>
#include <string.h>

#define QUEUE 0x6046A0u                  /* x, y, and which one it was reached from */
#define COUNT 0x4847A8u
#define CELL0 0x559B66u
#define ROW 192
#define MAP_BYTES (ROW * ROW * 12u)

typedef struct { uint8_t x, y; uint16_t from; } Step;
int g_check_paths;
static struct { uint8_t *map; Step* q; uint32_t n, at, last; long runs, bad; int on; double t, own, worst, worst_own; } g_ck;
static double ms(void) { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return t.QuadPart * 1000.0 / f.QuadPart; }

static void search(uint8_t* c0, Step* q, uint32_t* count, uint32_t* at_, uint32_t* last,
                   uint32_t gx, uint32_t gy, uint32_t limit, int kind, uint32_t may) {
    static const int dx[8] = { 0, 1, 0, -1, -1, 1, 1, -1 }, dy[8] = { -1, 0, 1, 0, -1, -1, 1, 1 };
    const uint8_t* ground = (const uint8_t*)PTR(0x6A9092u);
    uint32_t n = *count, at = 0, x, y;
    int ways = kind && !(may & 4) ? 4 : 8;
    do {
        x = q[at].x; y = q[at].y;
        if (x == gx && y == gy) break;
        if (x && y && x < 0xBF && y < 0xBF) {
            uint8_t* c = c0 + (y * ROW + x) * 12;
            for (int i = 0; i < ways; i++) {
                uint8_t* to = c + (dy[i] * ROW + dx[i]) * 12;
                if (kind) { if (*to || (!(ground[to[-6] * 8] & may) && !to[-5])) continue; }
                else if (*to >= 0x40) continue;
                if (n >= limit) continue;
                q[n].x = (uint8_t)(x + dx[i]); q[n].y = (uint8_t)(y + dy[i]); q[n].from = (uint16_t)at;
                n++;
                *to += kind ? 1 : 0x40;
            }
        }
        at++;
    } while (n > at);
    *count = n; *at_ = at; *last = x | y << 8;
}

/* The quickest way, over the whole map: paths count for how much faster one
 * walks on them (the game tried for a way on paths alone first, and then
 * straight over the land), and nobody squeezes past the corner of a building or
 * between two trees unless there is no other way, and past the end of a fence
 * that meets another, woods or a wall there is none. Only the way found is left in
 * the queue. Everything here comes out the same on every computer in a battle. */
#define CELLS (ROW * ROW)
#define STEPS 250                          /* how many steps fit; the rest is looked for on the way */
static uint32_t g_best[CELLS];
static uint16_t g_from[CELLS], g_next[CELLS], g_seen[CELLS], g_mark;
static uint8_t g_done[CELLS];
static struct { uint32_t who; int failed, x, y; } g_near;
static struct { long runs, none; double ms, worst; } g_told;
extern int g_net_log;

/* Where fences and gates stand; looked up only when a search comes to need it.
 * Not those a mission's map made unbreakable (0x800000): the monk of mission 10
 * opens his yard by taking away the post at its corner, and that is the door. */
static uint32_t g_fence[CELLS], g_fences;
static int fence(int at) {
    if (!g_fences) {
        static uint32_t n;
        if (!++n) memset(g_fence, 0, sizeof g_fence), n = 1;
        g_fences = n;
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4))
            if ((MEM8(o + 0xD4) == 129 || MEM8(o + 0xD4) == 169 || (MEM8(o + 0xD4) == 29 && battle_on())) && !(MEM32(o + 0x9C) & (battle_on() ? 0x1000u : 0x801000u)) && MEM8(o + 0xD8) < ROW && MEM8(o + 0xD9) < ROW)
                g_fence[MEM8(o + 0xD9) * ROW + MEM8(o + 0xD8)] = n;
    }
    return g_fence[at] == g_fences;
}

static int ahead(int x, int y, int gx, int gy) {
    int dx = abs(x - gx), dy = abs(y - gy), least = dx < dy ? dx : dy;
    return 8 * (dx + dy) - 5 * least;                     /* never more than it takes */
}
static int way(uint32_t who, int sx, int sy, int gx, int gy, uint32_t may) {
    enum { SLOTS = 128, NONE = 0xFFFF };
    static const int dx[8] = { 0, 1, 0, -1, -1, 1, 1, -1 }, dy[8] = { -1, 0, 1, 0, -1, -1, 1, 1 };
    const uint8_t *ground = (const uint8_t*)PTR(0x6A9092u), *c0 = (const uint8_t*)PTR(CELL0), own = (uint8_t)(1u << (MEM8(who + 0xF7) & 7));
    uint16_t slot[SLOTS];
    int start = sy * ROW + sx, goal = gy * ROW + gx, waiting = 1;
    long near_d = (long)(sx - gx) * (sx - gx) + (long)(sy - gy) * (sy - gy);
    uint32_t near_g = 0;
    g_fences = 0;
    if (!++g_mark) memset(g_seen, 0, sizeof g_seen), g_mark = 1;
    memset(slot, 0xFF, sizeof slot);
    g_near.x = sx; g_near.y = sy;
    g_seen[start] = g_mark; g_best[start] = 0; g_done[start] = 0; g_next[start] = NONE;
    uint32_t f = (uint32_t)ahead(sx, sy, gx, gy);
    slot[f % SLOTS] = (uint16_t)start;
    /* A square whose way got shorter is taken out of its slot and put in another. */
    while (waiting) {
        while (slot[f % SLOTS] == NONE) f++;
        int at = slot[f % SLOTS];
        slot[f % SLOTS] = g_next[at];
        waiting--;
        g_done[at] = 1;
        if (at == goal) return 1;
        int x = at % ROW, y = at / ROW;
        const uint8_t* c = c0 + at * 12;
        long d = (long)(x - gx) * (x - gx) + (long)(y - gy) * (y - gy);
        if ((d < near_d || (d == near_d && g_best[at] < near_g)) && !(c[-2] & own) && !(c[2] & 1) && (ground[c[-6] * 8] & may))
            near_d = d, near_g = g_best[at], g_near.x = x, g_near.y = y;
        if (!x || !y || x >= ROW - 1 || y >= ROW - 1) continue;
        for (int i = 0; i < 8; i++) {
            int to = at + dy[i] * ROW + dx[i];
            const uint8_t* t = c0 + to * 12;
            if (*t || (!(ground[t[-6] * 8] & may) && !t[-5])) continue;
            uint32_t g = g_best[at] + (t[-5] ? (i < 4 ? 8 : 11) : (i < 4 ? 10 : 14));
            if (i >= 4 && (c[dx[i] * 12] || c[dy[i] * ROW * 12])) {
                const uint8_t *a = c + dx[i] * 12, *b = c + dy[i] * ROW * 12;
                int shut = (*a || (!(ground[a[-6] * 8] & may) && !a[-5])) && (*b || (!(ground[b[-6] * 8] & may) && !b[-5]));
                if (shut && (fence(at + dx[i]) || fence(at + dy[i] * ROW))) continue;      /* a fence that meets a corner is closed */
                g += 40;
            }
            int nx = x + dx[i], ny = y + dy[i], h = ahead(nx, ny, gx, gy);
            if (g_seen[to] == g_mark) {
                if (g_done[to] || g >= g_best[to]) continue;
                uint16_t* p = &slot[(g_best[to] + h) % SLOTS];
                while (*p != to) p = &g_next[*p];
                *p = g_next[to];
                waiting--;
            }
            g_seen[to] = g_mark; g_done[to] = 0;
            g_best[to] = g; g_from[to] = (uint16_t)at;
            g_next[to] = slot[(g + h) % SLOTS]; slot[(g + h) % SLOTS] = (uint16_t)to;
            waiting++;
        }
    }
    return 0;
}
/* ---- a path clicked out ----
 * From point to point it is the straight line, square by square, so that one
 * knows where they will tread; only where something stands in it, the way round. */
static int free_step(int x, int y, int dx, int dy, uint32_t may) {
    const uint8_t *ground = (const uint8_t*)PTR(0x6A9092u), *c = (const uint8_t*)PTR(CELL0) + (y * ROW + x) * 12;
#define SHUT(t) (*(t) || (!(ground[(t)[-6] * 8] & may) && !(t)[-5]))
    const uint8_t *t = c + (dy * ROW + dx) * 12, *a = c + dx * 12, *b = c + dy * ROW * 12;
    return !SHUT(t) && !(dx && dy && SHUT(a) && SHUT(b));
}
int bb_route(uint32_t who, int sx, int sy, int gx, int gy, uint8_t (*to)[2], int* straight) {
    int dx = gx - sx, dy = gy - sy, n = abs(dx) > abs(dy) ? abs(dx) : abs(dy), x = sx, y = sy;
    uint32_t may = MEM8(who + 0xD5) | 4u;
    *straight = 1;
    if (!n) return 0;
    for (int k = 1; k <= n && k <= WALK_STEPS; k++) {
        int nx = sx + (2 * k * abs(dx) + n) / (2 * n) * (dx < 0 ? -1 : 1), ny = sy + (2 * k * abs(dy) + n) / (2 * n) * (dy < 0 ? -1 : 1);
        if (nx < 1 || ny < 1 || nx > ROW - 2 || ny > ROW - 2 || !free_step(x, y, nx - x, ny - y, may)) { *straight = 0; break; }
        to[k - 1][0] = (uint8_t)nx; to[k - 1][1] = (uint8_t)ny;
        x = nx; y = ny;
    }
    if (*straight) return n < WALK_STEPS ? n : WALK_STEPS;
    int start = sy * ROW + sx, at = gy * ROW + gx, m = 0;
    int was_failed = g_near.failed, was_x = g_near.x, was_y = g_near.y;      /* the pointer asks too, and the world must not notice */
    int found = way(who, sx, sy, gx, gy, may), near_x = g_near.x, near_y = g_near.y;
    g_near.failed = was_failed; g_near.x = was_x; g_near.y = was_y;
    if (!found) { to[0][0] = (uint8_t)near_x; to[0][1] = (uint8_t)near_y; return -1; }
    for (int q = at; q != start; q = g_from[q]) m++;
    for (; m > WALK_STEPS; m--) at = g_from[at];
    for (int k = m; k; k--, at = g_from[at]) to[k - 1][0] = (uint8_t)(at % ROW), to[k - 1][1] = (uint8_t)(at / ROW);
    return m;
}
static const uint8_t (*g_lay)[2];
static int g_lay_n;
void bb_route_lay(const uint8_t (*to)[2], int n) { g_lay = to; g_lay_n = n; }
static int find(uint32_t who, uint32_t esp, int gx, int gy, uint32_t may) {
    int sx = MEM8(who + 0xD8), sy = MEM8(who + 0xD9), n = 0, start = sy * ROW + sx;
    Step* q = (Step*)PTR(QUEUE);
    MEM16(COUNT) = 1; MEM16(esp + 0x16) = 0;
    if (g_lay_n && g_lay[g_lay_n - 1][0] == gx && g_lay[g_lay_n - 1][1] == gy) {
        MEM16(esp + 0x16) = (uint16_t)g_lay_n;
        for (n = g_lay_n; n; n--) q[n].x = g_lay[n - 1][0], q[n].y = g_lay[n - 1][1], q[n].from = (uint16_t)(n - 1);
        MEM8(esp + 0x14) = (uint8_t)gx; MEM8(esp + 0x15) = (uint8_t)gy;
        g_near.who = who; g_near.failed = 0;
        return 1;
    }
    /* The game asks again, for ways over the land too: those were looked at. */
    int again = g_near.failed == 1 && g_near.who == who && (may & 4);
    double t = ms();
    int found = !again && way(who, sx, sy, gx, gy, may | 4);
    t = ms() - t; g_told.ms += t; if (t > g_told.worst) g_told.worst = t;
    g_told.runs += !again; g_told.none += !again && !found;
    g_near.who = who; g_near.failed = found ? 0 : again || (may & 4) ? 2 : 1;
    if (!found) { MEM8(esp + 0x14) = (uint8_t)sx; MEM8(esp + 0x15) = (uint8_t)sy; return 1; }
    for (int at = gy * ROW + gx; at != start; at = g_from[at]) n++;
    int skip = n > STEPS ? n - STEPS : 0, at = gy * ROW + gx;
    for (; skip; skip--) at = g_from[at], n--;
    MEM16(esp + 0x16) = (uint16_t)n;
    for (; n; n--, at = g_from[at]) q[n].x = (uint8_t)(at % ROW), q[n].y = (uint8_t)(at / ROW), q[n].from = (uint16_t)(n - 1);
    MEM8(esp + 0x14) = (uint8_t)gx; MEM8(esp + 0x15) = (uint8_t)gy;
    return 1;
}

/* Is there a way for them from here to there? Beside it will do. */
int bb_reaches(uint32_t who, int sx, int sy, int gx, int gy) {
    int kept_f = g_near.failed, kept_x = g_near.x, kept_y = g_near.y;
    int found = way(who, sx, sy, gx, gy, MEM8(who + 0xD5) | 4u);
    if (!found) found = abs(g_near.x - gx) <= 1 && abs(g_near.y - gy) <= 1;
    g_near.failed = kept_f; g_near.x = kept_x; g_near.y = kept_y;
    return found;
}

/* sub_0043FB50 sends someone somewhere. When there is no way, the game tried
 * square after square on the straight line back to them, whatever was between.
 * Now: the free square nearest to the goal of all they can get to. If even that
 * fails, the game's own. */
void bb_path_new(void) { g_near.failed = 0; }
int bb_path_near(uint32_t who, uint32_t goal_x) {
    if (g_check_paths || g_near.failed != 2 || g_near.who != who) return -1;
    g_near.failed = 0;
    MEM8(goal_x) = (uint8_t)g_near.x;
    return g_near.y;
}
/* At the end of the steps: was it only the part that fits? */
int bb_path_more(uint32_t who) {
    return !g_check_paths && MEM8(who + 0xF0) == STEPS && !MEM32(0x5E5EF6 + 292u * MEM8(who + 0xF4))
        && (MEM8(who + 0xD6) != MEM8(who + 0xDD) || MEM8(who + 0xD7) != MEM8(who + 0xDE));
}

/* At the head of the game's loop. 1: done, 0: let the game's own run. */
int bb_path(uint32_t who, uint32_t esp, uint32_t limit, int kind) {
    uint32_t n = MEM16(COUNT), at, last, gx = MEM8(esp + 0x2C), gy = MEM8(esp + 0x30), may = MEM8(who + 0xD5);
    limit &= 0xFFFF;
    if (kind && !g_check_paths) return find(who, esp, (int)gx, (int)gy, may);
    /* It is 9 for each square of the distance's square, in 16 bits: a little
     * beyond 85 squares, 120 or 147 it came round to next to nothing, and who
     * was sent that far stood still. */
    int fx = (int)MEM8(who + 0xD8) - (int)gx, fy = (int)MEM8(who + 0xD9) - (int)gy;
    if (!g_check_paths && 9 * (fx * fx + fy * fy) > 0xFFFF) limit = 0xEA60;
    if (g_check_paths) {
        if (MEM16(esp + 0x16)) return 0;                 /* already under way */
        if (!g_ck.map) { g_ck.map = (uint8_t*)malloc(MAP_BYTES); g_ck.q = (Step*)malloc(0x40000); }
        memcpy(g_ck.map, PTR(CELL0 - 6), MAP_BYTES);
        memcpy(g_ck.q, PTR(QUEUE), 0x40000);
        g_ck.n = n;
        double t = ms();
        search(g_ck.map + 6, g_ck.q, &g_ck.n, &g_ck.at, &g_ck.last, gx, gy, limit, kind, may);
        g_ck.on = 1;
        g_ck.t = ms(); g_ck.own = g_ck.t - t;
        return 0;
    }
    search((uint8_t*)PTR(CELL0), (Step*)PTR(QUEUE), &n, &at, &last, gx, gy, limit, kind, may);
    MEM16(COUNT) = (uint16_t)n;
    MEM16(esp + 0x16) = (uint16_t)at;
    MEM8(esp + 0x14) = (uint8_t)last; MEM8(esp + 0x15) = (uint8_t)(last >> 8);
    return 1;
}

/* Where the game's own search ends. */
void bb_path_check(uint32_t esp) {
    if (!g_ck.on) return;
    g_ck.on = 0;
    double t = ms() - g_ck.t;
    if (t > g_ck.worst) g_ck.worst = t, g_ck.worst_own = g_ck.own;
    g_ck.runs++;
    int same = g_ck.n == MEM16(COUNT) && g_ck.at == MEM16(esp + 0x16) && g_ck.last == MEM16(esp + 0x14)
        && !memcmp(g_ck.map, PTR(CELL0 - 6), MAP_BYTES) && !memcmp(g_ck.q, PTR(QUEUE), g_ck.n * sizeof(Step));
    if (!same && g_ck.bad++ < 5)
        fprintf(stderr, "[paths] DIFFERENT: %u/%u squares, end %u/%u, last %04X/%04X\n", g_ck.n, MEM16(COUNT), g_ck.at, MEM16(esp + 0x16), g_ck.last, MEM16(esp + 0x14));
}
void bb_path_report(void) {
    if (g_net_log && g_told.runs) fprintf(stderr, "[paths] %ld looked for, %ld without a way, %.3f ms each, %.2f ms the slowest\n", g_told.runs, g_told.none, g_told.ms / g_told.runs, g_told.worst);
    if (g_check_paths) fprintf(stderr, "[paths] %ld compared, %ld different; the slowest: the game's %.2f ms, this %.2f ms\n", g_ck.runs, g_ck.bad, g_ck.worst, g_ck.worst_own);
}

/* The marks are taken off again: the first square's and every one reached. */
int bb_path_clear(uint32_t first, int kind) {
    uint32_t n = MEM16(COUNT);
    const Step* q = (const Step*)PTR(QUEUE);
    uint8_t* c0 = (uint8_t*)PTR(CELL0), off = kind ? 0x40 : 1;
    if (g_check_paths) return 0;
    MEM8(first) -= off;
    for (uint32_t i = 1; i < n; i++) c0[(q[i].y * ROW + q[i].x) * 12] -= off;
    return 1;
}
