/*
 * The villagers' way-finding (the loops in sub_00451C00), done directly.
 *
 * The game looks for a way by spreading out from where the villager stands,
 * square by square, until it meets the goal. For a goal far off or out of reach
 * that is most of the map, twice, and everything waits. This is the same search
 * in the same order with the same limit, so it finds the same ways, faster;
 * only the limit for far goals is put right (bb_path).
 * --check-paths runs the game's own beside it and compares all they wrote.
 */
#include "bb.h"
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

/* At the head of the game's loop. 1: done, 0: let the game's own run. */
int bb_path(uint32_t who, uint32_t esp, uint32_t limit, int kind) {
    uint32_t n = MEM16(COUNT), at, last, gx = MEM8(esp + 0x2C), gy = MEM8(esp + 0x30), may = MEM8(who + 0xD5);
    limit &= 0xFFFF;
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
void bb_path_report(void) { if (g_check_paths) fprintf(stderr, "[paths] %ld compared, %ld different; the slowest: the game's %.2f ms, this %.2f ms\n", g_ck.runs, g_ck.bad, g_ck.worst, g_ck.worst_own); }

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
