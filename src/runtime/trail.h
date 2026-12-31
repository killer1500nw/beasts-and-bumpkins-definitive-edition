/*
 * Beasts & Bumpkins - the path clicked out with Shift, drawn on the land (squad.c
 * has it; part of ddraw.c).
 *
 * Drawn when the land is, under everything that lies over the map. The game goes
 * on with its last two pictures and draws only what changed, so each dot
 * remembers what it covered, and is taken off again before the land is drawn anew.
 */
#include "walk.h"
#include <math.h>
typedef struct { uint8_t* bits; int n, w, h, pitch; struct { int at; uint8_t was, is; } dot[60000]; } Trail;
static Trail g_trail[2];
static struct { Surface* s; Trail* t; double fat; uint8_t *cover; int cw; } g_tr;

static void trail_off(uint8_t* front, uint8_t* back) {
    for (int k = 0; k < 2; k++) {
        Trail* t = &g_trail[k];
        if (!t->bits) continue;
        if (t->bits != front && t->bits != back) { t->bits = NULL; continue; }
        for (int i = t->n - 1; i >= 0; i--) if (t->bits[t->dot[i].at] == t->dot[i].is) t->bits[t->dot[i].at] = t->dot[i].was;     /* else something was drawn there since */
        if (t->bits == back) t->bits = NULL;
    }
}
static int trail_covered(int x, int y) {                 /* by the panels, when the land is not zoomed and on the same picture */
    enum { CELL = 4, W = WIDEST / CELL + 1, H = 480 / CELL + 1 };
    static uint8_t is[W * H];
    if (g_z != 1) return 0;
    if (!g_tr.cover) memset(is, 0, sizeof is), g_tr.cover = is;
    uint8_t* c = &is[y / CELL * W + x / CELL];
    if (!*c) *c = (uint8_t)(1 + (dd_over(x / CELL * CELL + CELL / 2, y / CELL * CELL + CELL / 2) != 0));
    return *c == 2;
}
static void trail_dot(int x, int y, uint8_t c) {
    Surface* s = g_tr.s;
    Trail* t = g_tr.t;
    if (x < 0 || y < (int)bb_map_top || x >= (int)bb_map_w || y >= (int)bb_map_h || x >= s->w || y >= s->h || t->n >= (int)(sizeof t->dot / sizeof t->dot[0]) || trail_covered(x, y)) return;
    int at = y * s->pitch + x;
    t->dot[t->n].at = at; t->dot[t->n].was = s->bits[at]; t->dot[t->n++].is = c;
    s->bits[at] = c;
}
/* The middle of a square, on the picture (the reverse of 0x414BE0); in halves of a square. */
static void trail_at(double x, double y, double* px, double* py) {
    *px = (x - y) * 39 + (int)MEM32(0x5DB014) - (int)MEM32(0x6024B8);
    *py = (x + y) * 20 + (int)MEM32(0x6A9078) - (int)MEM32(0x602484);
}
static void trail_line(double x0, double y0, double x1, double y1, double wide, double dash, uint8_t c) {
    double dx = x1 - x0, dy = y1 - y0, len = sqrt(dx * dx + dy * dy), w = bb_map_w, h = bb_map_h, t0 = 0, t1 = 1;
    double p[4] = { -dx, dx, -dy, dy }, q[4] = { x0 + 8, w + 8 - x0, y0 + 8, h + 8 - y0 };
    for (int i = 0; i < 4; i++) {                        /* only what is on the picture */
        if (p[i] == 0) { if (q[i] < 0) return; continue; }
        double r = q[i] / p[i];
        if (p[i] < 0) { if (r > t0) t0 = r; } else if (r < t1) t1 = r;
    }
    if (t0 >= t1 || len < 0.5) return;
    int along = fabs(dx) > fabs(dy);
    double at = t0 * len, to = t1 * len, step = len / (along ? fabs(dx) : fabs(dy)), slope = len / (along ? fabs(dx) : fabs(dy));
    for (; at <= to; at += step) {
        if (dash > 0 && fmod(at, 2 * dash) >= dash) continue;
        int x = (int)floor(x0 + dx * at / len), y = (int)floor(y0 + dy * at / len), n = (int)(wide * slope + 0.5);
        if (n < 1) n = 1;
        for (int k = -n / 2; k < n - n / 2; k++) { if (along) trail_dot(x, y + k, c); else trail_dot(x + k, y, c); }
    }
}
static void trail_mark(double x, double y, double big, uint8_t c, uint8_t edge) {      /* a small tile on the ground */
    double w = 9 * big, h = 5 * big;
    for (int j = (int)-h - 2; j <= h + 2; j++) for (int i = (int)-w - 4; i <= w + 4; i++) {
        double d = fabs(i) / w + fabs(j) / h;
        if (d <= 1.35) trail_dot((int)x + i, (int)y + j, d <= 0.9 ? c : edge);
    }
}
typedef struct { uint8_t a[2], b[2], what; } Leg;        /* what: 0 behind him, 1 to come, 2 what a click would add */
/* The way of a part, remembered a little while: each takes a search if it is not straight. */
static const uint8_t (*trail_way(uint32_t who, const Leg* l, int* n, int* straight))[2] {
    enum { KEPT = 128 };
    static struct { Leg l; uint8_t may, known; int n, straight; uint32_t when; uint8_t to[WALK_STEPS][2]; } kept[KEPT];
    uint32_t now = MEM32(0x4842C4), h = (l->a[0] * 31u + l->a[1] * 131u + l->b[0] * 17u + l->b[1] * 257u) % KEPT;
    if (!kept[h].known || memcmp(kept[h].l.a, l->a, 4) || kept[h].may != MEM8(who + 0xD5) || now - kept[h].when > 24) {
        kept[h].l = *l; kept[h].may = MEM8(who + 0xD5); kept[h].known = 1; kept[h].when = now;
        kept[h].n = bb_route(who, l->a[0], l->a[1], l->b[0], l->b[1], kept[h].to, &kept[h].straight);
    }
    *n = kept[h].n; *straight = kept[h].straight;
    return (const uint8_t (*)[2])kept[h].to;
}
static Leg g_legs[2048];
static int g_nlegs;
static void leg_add(const uint8_t* a, const uint8_t* b, int what) {
    Leg l = { { a[0], a[1] }, { b[0], b[1] }, (uint8_t)what };
    for (int i = 0; i < g_nlegs; i++) if (!memcmp(&g_legs[i], &l, sizeof l)) return;
    if (g_nlegs < (int)(sizeof g_legs / sizeof g_legs[0])) g_legs[g_nlegs++] = l;
}
static void trail_draw(Surface* s) {
    uint32_t me = MEM32(0x4844A8);
    int x0, y0, x1, y1, next;
    uint32_t who[32];
    int n = 0;
    if (MEM32(G_MODE) != 2 || !me || !s || s->bpp != 8) return;
    for (uint32_t i = 0; i < MEM8(me + 0x451) && i < 32; i++) {
        uint32_t id = MEM32(me + 0x452 + 4 * i), o = MEM32(0x553F90) + 314 * id;
        const Walk* w = id < 5000 && MEM32(o) && MEM8(o + 0xF7) == MEM8(0x4843F0) ? squad_walk(o) : NULL;
        if (w && w->n) who[n++] = o;
    }
    next = ui_path_next(&x0, &y0, &x1, &y1);
    if (!n && !next) return;
    g_tr.t = &g_trail[g_trail[0].bits && g_trail[0].bits != s->bits];
    if (g_trail[1].bits == s->bits) g_trail[1].bits = NULL;
    g_tr.t->bits = s->bits; g_tr.t->n = 0;
    g_tr.s = s; g_tr.fat = g_z < 1.5 ? 1 : g_z < 2.25 ? 1.5 : 2; g_tr.cover = NULL;
    colors_now();
    uint8_t dark = nearest(40, 26, 10), gold = nearest(255, 214, 70), past = nearest(170, 130, 60), white = nearest(255, 255, 245), red = nearest(230, 50, 40);
    double f = g_tr.fat, ax, ay, bx, by;
    g_nlegs = 0;
    for (int i = 0; i < n; i++) {
        const Walk* w = squad_walk(who[i]);
        const uint8_t* a = &w->sx;
        int to = w->done ? w->n : w->at;
        for (int k = 0; k < to; k++) leg_add(a, w->xy[k], 0), a = w->xy[k];
    }
    for (int i = 0; i < n; i++) {
        const Walk* w = squad_walk(who[i]);
        for (int k = w->at + 1; !w->done && k < w->n; k++) leg_add(w->xy[k - 1], w->xy[k], 1);
    }
    if (next) { uint8_t a[2] = { (uint8_t)x0, (uint8_t)y0 }, b[2] = { (uint8_t)x1, (uint8_t)y1 }; leg_add(a, b, 2); if (!n) who[0] = (uint32_t)next; }
    for (int pass = 0; pass < 2; pass++) {               /* the dark edge first, so that crossings are clean */
        double wide = pass ? 2 * f : 4 * f;
        for (int i = 0; i < g_nlegs; i++) {
            int m, straight;
            const uint8_t (*to)[2] = trail_way(who[0], &g_legs[i], &m, &straight);
            uint8_t c = g_legs[i].what == 0 ? past : g_legs[i].what == 1 ? gold : m < 0 ? red : white;
            double dash = g_legs[i].what == 0 ? 3 * f : g_legs[i].what == 2 ? 6 * f : 0;
            trail_at(g_legs[i].a[0] + 0.5, g_legs[i].a[1] + 0.5, &ax, &ay);
            for (int k = straight || m < 0 ? m - 1 : 0; k < m || (m <= 0 && k < 0); k++) {
                if (straight || m < 0) trail_at(g_legs[i].b[0] + 0.5, g_legs[i].b[1] + 0.5, &bx, &by); else trail_at(to[k][0] + 0.5, to[k][1] + 0.5, &bx, &by);
                if (pass || !dash) trail_line(ax, ay, bx, by, wide, dash, pass ? c : dark);
                ax = bx; ay = by;
                if (m <= 0) break;
            }
        }
        for (int i = 0; i < n; i++) {                    /* from each to where he goes just now */
            const Walk* w = squad_walk(who[i]);
            uint32_t o = who[i], way = MEM32(o + 0xEC);
            if (w->done) continue;
            trail_at((int)MEM32(o + 0x62) / 65536.0, (int)MEM32(o + 0x66) / 65536.0, &ax, &ay);
            if (!w->straight && way) {
                int x = MEM8(o + 0xD6), y = MEM8(o + 0xD7);
                for (int k = MEM8(o + 0xF1); k < MEM8(o + 0xF0); k++) {
                    if (k > MEM8(o + 0xF1)) { uint32_t d = MEM8(way + (uint32_t)k) >> 1 & 0x7Cu; x += (int8_t)MEM8(0x484580 + d); y += (int8_t)MEM8(0x484600 + d); }
                    trail_at(x + 0.5, y + 0.5, &bx, &by);
                    trail_line(ax, ay, bx, by, wide, 0, pass ? gold : dark);
                    ax = bx; ay = by;
                }
            }
            trail_at(w->xy[w->at][0] + 0.5, w->xy[w->at][1] + 0.5, &bx, &by);
            trail_line(ax, ay, bx, by, wide, 0, pass ? gold : dark);
        }
    }
    for (int i = 0; i < n; i++) {
        const Walk* w = squad_walk(who[i]);
        for (int k = 0; k < w->n; k++) {
            int seen = 0;                                /* the others' same points */
            for (int j = 0; j < i && !seen; j++) { const Walk* v = squad_walk(who[j]); seen = v->n == w->n && v->at == w->at && !memcmp(v->xy, w->xy, (size_t)w->n * 2); }
            if (seen) break;
            trail_at(w->xy[k][0] + 0.5, w->xy[k][1] + 0.5, &bx, &by);
            trail_mark(bx, by, k == w->n - 1 ? 1.2 * f : 0.7 * f, k < w->at || w->done ? past : k == w->n - 1 ? white : gold, dark);
        }
    }
}
