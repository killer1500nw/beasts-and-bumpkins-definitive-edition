/*
 * The host's DirectDraw: IDirectDraw, IDirectDrawSurface and
 * IDirectDrawPalette over memory, for a game written for DirectX 3.
 * Adapted from Virtual Springfield's ddraw.c (sp00nznet, MIT; see
 * THIRD_PARTY.md).
 *
 * The game asks for an exclusive 640x480 8-bit screen with a back buffer. The
 * mode is only remembered; each flip hands the picture and its palette to
 * pcrecomp's presenter, which scales it in an ordinary window. Objects and
 * pixels are in the arena, so a save state holds them; the function tables are
 * this build's, and dd_refresh fills them in again after a load.
 *
 * Only what the game calls is implemented; every other method logs itself.
 */
#define CINTERFACE
#include "bb.h"
#include <mmsystem.h>
#include <ddraw.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "present/present.h"
#include "recomp_funcs.h"

#define TRACE(...) do { if (g_trace_dd) fprintf(stderr, "[ddraw] " __VA_ARGS__); } while (0)
#define UNIMPL(name) do { fprintf(stderr, "[ddraw] %s: not implemented\n", name); return DDERR_UNSUPPORTED; } while (0)
#define free(p) bb_free(p)

typedef struct Palette {
    void* vt;
    LONG ref;
    PALETTEENTRY e[256];
} Palette;

typedef struct Surface {
    void* vt;
    LONG ref;
    DWORD caps;                          /* DDSCAPS_* the game asked for */
    int w, h, bpp, pitch;
    uint8_t* bits;
    struct Surface* back;                /* a flipping primary's back buffer */
    Palette* pal;
    DDCOLORKEY ck_src;
    int has_ck_src;
} Surface;

typedef struct DDraw {
    void* vt;
    LONG ref;
} DDraw;

#define g_primary (*(Surface**)&hs->primary)
#define WIDEST 1120
#define G_WIDTH 0x484444
extern uint32_t bb_extra;
#define g_mode_w hs->mode_w
#define g_mode_h hs->mode_h
#define g_mode_bpp hs->mode_bpp
static long g_frames;
static struct { Surface* s; HDC dc; HBITMAP dib; uint8_t* bits; int pitch; } g_dc;   /* while GetDC is out */

/* The game's own loop (sub_00430160) that gives a picture its night or day
 * colors. It does all of its artwork at once, so a pixel at a time was a pause. */
void bb_recolor(uint32_t pic, uint32_t esp, uint32_t keep) {
    uint8_t map[256];
    int w = (int)MEM32(pic + 0x44), h = (int)MEM32(pic + 0x48), pitch = (int)MEM32(esp + 0x2C);
    uint8_t* p = (uint8_t*)PTR(MEM32(esp + 0x14));
    memcpy(map, PTR(esp + 0x88), 256);
    map[keep & 255] = (uint8_t)keep;
    for (int y = 0; y < h; y++, p += pitch) for (int x = 0; x < w; x++) p[x] = map[p[x]];
}

/* ---- --pace: which frames were slow, and what they waited for ---- */
int g_pace;
static struct { double t, start, ms[PACE_N], sum, worst; int n, pal, slow, shows; } g_pc;
double pace_ms(void) {
    LARGE_INTEGER t, f;
    if (!g_pace) return 0;
    QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f);
    return t.QuadPart * 1000.0 / f.QuadPart;
}
void pace_add(int what, double since) { if (g_pace) g_pc.ms[what] += pace_ms() - since; }
/* Which lifted function the game is in, a thousand times a second. */
static uint32_t g_smp[4096]; static volatile LONG g_nsmp;
static DWORD WINAPI pace_sampler(LPVOID u) {
    (void)u; timeBeginPeriod(1);
    for (;;) { Sleep(1); LONG i = g_nsmp; if (i < 4096) { g_smp[i] = g_cur_func; g_nsmp = i + 1; } }
}
static void pace_where(void) {
    int n = g_nsmp;
    for (int k = 0; k < 6; k++) {
        int best = 0, at = 0;
        for (int i = 0; i < n; i++) { int c = 0; if (!g_smp[i]) continue; for (int j = i; j < n; j++) c += g_smp[j] == g_smp[i]; if (c > best) best = c, at = i; }
        if (!best) break;
        uint32_t f = g_smp[at];
        fprintf(stderr, " %06X:%d", f, best);
        for (int i = 0; i < n; i++) if (g_smp[i] == f) g_smp[i] = 0;
    }
    fputc('\n', stderr);
}
static void pace_frame(void) {
    static int on;
    if (!g_pace) return;
    if (!on) { on = 1; CloseHandle(CreateThread(NULL, 0, pace_sampler, NULL, 0, NULL)); }
    double now = pace_ms(), d = now - g_pc.t;
    if (!g_pc.start) g_pc.start = now;
    if (g_pc.t && MEM32(G_MODE) == 2) {
        g_pc.n++; g_pc.sum += d;
        if (d > g_pc.worst) g_pc.worst = d;
        double work = d - g_pc.ms[PACE_SHOW] - g_pc.ms[PACE_WAIT];
        if (work > 9) { fprintf(stderr, "[work] %7.2f s: %5.1f ms:", (now - g_pc.start) / 1000, work); pace_where(); }
        if (d > 25 && !g_headless) {
            g_pc.slow++;
            fprintf(stderr, "[pace] %7.2f s: frame %5.1f ms: colors %.1f show %.1f pad %.1f wait %.1f blit %.1f, palette set %d times, shown %d times\n",
                    (now - g_pc.start) / 1000, d, g_pc.ms[0], g_pc.ms[1], g_pc.ms[2], g_pc.ms[3], g_pc.ms[4], g_pc.pal, g_pc.shows);
        }
    }
    g_pc.t = now; g_pc.pal = g_pc.shows = 0;
    memset(g_pc.ms, 0, sizeof g_pc.ms); g_nsmp = 0;
}
void pace_report(void) {
    if (g_pace && g_pc.n) fprintf(stderr, "[pace] %d frames, mean %.1f ms, worst %.1f, over 25 ms: %d\n", g_pc.n, g_pc.sum / g_pc.n, g_pc.worst, g_pc.slow);
}

/* ------------------------------------------------------------ presenting */

static void lut_of(const Surface* s, uint32_t* lut) {
    for (int i = 0; i < 256; i++) {
        PALETTEENTRY p = s->pal ? s->pal->e[i] : (PALETTEENTRY){ (BYTE)i, (BYTE)i, (BYTE)i, 0 };
        lut[i] = (uint32_t)p.peRed << 16 | (uint32_t)p.peGreen << 8 | p.peBlue;
    }
}

/* ---- widescreen ----
 * The game draws its map as wide as its own display width says (G_WIDTH), and
 * its full pages - the title, letters, finance, briefings - are 640x480
 * pictures. So the width follows what is on the screen, set where each turn of
 * the main loop begins, and the presenter is shown that much of the surface. */
uint32_t bb_up;                          /* on the map: how much lower than the game's the top bar is */
uint32_t bb_extra;                       /* the map's width past 640 (run_lift.py's patches) */

/* ---- zoom ----
 * Further out, the game draws its map - and only that - with pixels as they
 * are, on pictures of our own that much bigger than the screen. Everything over
 * the map keeps its size: it is drawn as ever, on a screen first filled with a
 * color nothing uses, and the two are put together for the presenter. */
enum { BIG_W = 2800, BIG_H = 1200, KEY = 38 };
static struct { int on, w, h; uint8_t* px; } g_big[2];     /* of the front and the back buffer */
static uint8_t g_big_px[2][BIG_W * BIG_H];
static double g_zoom = 1;                /* what the player wants, and what is so just now */
static double g_z = 1;
static int g_redraw;                     /* a state was loaded */
uint32_t bb_map_w = 640, bb_map_h = 480, bb_map_top = 41;
/* How deep into the land the game looks for things to move and draw. It has 48
 * rows, of 20 lines each: a screen of 480 and as much again for what stands
 * below it and is tall. Of a view zoomed out that is not all: whoever walked
 * past it kept the last picture drawn of them, and stood still on the screen. */
uint32_t bb_map_deep(void) { return ((bb_map_h + 480) / 20 << 16) - 1; }
uint32_t bb_held[6];                     /* the pointer as it was, while it is the map's */
uint32_t bb_big(uint32_t v) { return (uint32_t)(int)floor((int)v * g_z + 0.5); }
uint32_t bb_small(uint32_t v) { return (uint32_t)(int)floor((int)v / g_z + 0.5); }
uint32_t bb_scroll(uint32_t v) { return MEM32(0x4846EC) ? v : bb_big(v); }      /* (that: on its way to a place) */

/* The screen's picture s over the map, w by h at the map's size or, for the
 * presenter's ways of scaling that count the pixels, at the screen's. */
static void compose(const uint8_t* ui, int pitch, int vw, int vh, const uint8_t* map, int w, int h, const uint32_t* lut, uint32_t* out, int shrunk) {
    static __declspec(thread) struct { int a, k; } col[BIG_W];
    if (shrunk) {
        for (int y = 0; y < vh; y++) for (int x = 0; x < vw; x++) {
            uint8_t c = ui[y * pitch + x];
            if (c != KEY) { *out++ = lut[c]; continue; }
            const uint8_t* m = map + (4 * y + 1) * h / (4 * vh) * BIG_W, *n = map + (4 * y + 3) * h / (4 * vh) * BIG_W;
            int a = (4 * x + 1) * w / (4 * vw), b = (4 * x + 3) * w / (4 * vw);
            uint32_t p = lut[m[a]], q = lut[m[b]], r = lut[n[a]], t = lut[n[b]];
            *out++ = ((p & 0xFF00FF) + (q & 0xFF00FF) + (r & 0xFF00FF) + (t & 0xFF00FF)) >> 2 & 0xFF00FF |
                     ((p & 0xFF00) + (q & 0xFF00) + (r & 0xFF00) + (t & 0xFF00)) >> 2 & 0xFF00;
        }
        return;
    }
    static __declspec(thread) uint8_t any[2048];
    for (int y = 0; y < vh; y++) {
        const uint8_t* u = ui + y * pitch;
        int x = 0;
        while (x < vw && u[x] == KEY) x++;
        any[y] = x < vw;
    }
    for (int x = 0; x < w; x++) {                          /* which of the screen's pixels, and how much of 256 is the first's */
        int a = x * vw / w, end = (a + 1) * w - x * vw;
        col[x].a = a; col[x].k = end >= vw || a + 1 >= vw ? 256 : end * 256 / vw;
    }
    for (int y = 0; y < h; y++, out += w) {
        int a = y * vh / h, end = (a + 1) * h - y * vh, k = end >= vh || a + 1 >= vh ? 256 : end * 256 / vh;
        const uint8_t *m = map + y * BIG_W, *u = ui + a * pitch, *v = k == 256 ? u : u + pitch;
        if (!any[a] && (k == 256 || !any[a + 1])) { for (int x = 0; x < w; x++) out[x] = lut[m[x]]; continue; }
        for (int x = 0; x < w; x++) {
            int i = col[x].a, j = col[x].k == 256 ? i : i + 1;
            uint8_t p = u[i], q = u[j], r = v[i], t = v[j];
            if (p == q && p == r && p == t) { out[x] = lut[p == KEY ? m[x] : p]; continue; }
            uint32_t c[4] = { lut[p == KEY ? m[x] : p], lut[q == KEY ? m[x] : q], lut[r == KEY ? m[x] : r], lut[t == KEY ? m[x] : t] };
            uint32_t kx = (uint32_t)col[x].k, f[4] = { kx * k >> 8, (256 - kx) * k >> 8, kx * (256 - k) >> 8, 0 }, rb = 0, g = 0;
            f[3] = 256 - f[0] - f[1] - f[2];
            for (int n = 0; n < 4; n++) rb += (c[n] & 0xFF00FF) * f[n], g += (c[n] >> 8 & 0xFF) * f[n];
            out[x] = rb >> 8 & 0xFF00FF | g & 0xFF00;
        }
    }
}

static int map_view(void) { return MEM32(G_MODE) == 2 && MEM32(0x48443C) == 0 && MEM32(0x5CA308) == 0; }
/* Not G_WIDTH: that is a strip's while one is drawn, and other threads ask too. */
int dd_view_w(void) {
    int w = (640 + (int)bb_extra);
    if (!g_primary) return hs->mode_w ? hs->mode_w : 640;
    return w > 0 && w < g_primary->w ? w : g_primary->w;
}

/* ---- the build panel ----
 * The game's is a drawer, 90 high, pulled out by a stone tab, with a stone wall
 * as wide as the screen. Here it is always out, and only its tiles, smaller,
 * over the map: the game draws them into a strip of our own, wide enough for
 * all, and each goes from there to the screen, its picture shrunk and its price
 * as it is. The scroll counts pixels of the small tiles. */
#define PANEL       0x5F90D8u            /* +0 out, +4 where it goes, +8 scroll, +16 where it is */
#define G_HEIGHT    0x484448u
#define G_CLIP      0x4EEBC8u            /* x, y, w, h of what the game's pictures may touch */
enum { TILE = 69, TILE_H = 90, PIC = 71, PRICE = 73,     /* the game's: a tile, its picture's rows, its price's first */
       SMALL = BB_TILE, SMALL_PIC = 43, SMALL_PRICE = 13, SMALL_H = SMALL_PIC + SMALL_PRICE,
       TILES = 64, STRIP_W = TILES * TILE + 4 };
static uint8_t g_strip[STRIP_W * TILE_H];
static struct { int on; Surface* s; Surface was; uint32_t w, h, y, scroll, clip[4]; } g_draw;

enum { BAR_W = 640, BAR_H = 41, LOW_W = 484, LOW_H = 31, LOW_CUT = 325, LOW_STONE = 31, LOW_MONEY = 110 };
static int panel_n(void) {
    uint32_t me = MEM32(0x4844A8);
    int n = me ? MEM8(me + 0x2BE) : 0;
    return n < TILES ? n : TILES;
}
static int panel_scroll(void) { return (int)MEM32(PANEL + 8); }
/* Where on the screen the tiles end. */
static int panel_right(void) {
    int n = panel_n(), x = n * SMALL + (n > 0) - panel_scroll();
    return x < (int)MEM32(G_WIDTH) ? x : (int)MEM32(G_WIDTH);
}

static int draw_begin(void) {
    Surface* s = g_primary ? g_primary->back : NULL;
    if (g_draw.on || !s || s->bpp != 8) return 0;
    g_draw.on = 1; g_draw.s = s; g_draw.was = *s;
    g_draw.w = MEM32(G_WIDTH); g_draw.h = MEM32(G_HEIGHT);
    g_draw.y = MEM32(PANEL + 16); g_draw.scroll = MEM32(PANEL + 8);
    for (int i = 0; i < 4; i++) g_draw.clip[i] = MEM32(G_CLIP + 4 * i);
    return 1;
}
static void draw_end(void) {
    Surface* s = g_draw.s;
    s->bits = g_draw.was.bits; s->w = g_draw.was.w; s->h = g_draw.was.h; s->pitch = g_draw.was.pitch;
    MEM32(G_WIDTH) = g_draw.w; MEM32(G_HEIGHT) = g_draw.h;
    MEM32(PANEL + 16) = g_draw.y; MEM32(PANEL + 8) = g_draw.scroll;
    for (int i = 0; i < 4; i++) MEM32(G_CLIP + 4 * i) = g_draw.clip[i];
    g_draw.on = 0;
}

void bb_panel_begin(void) {
    if (!draw_begin()) return;
    Surface* s = g_draw.s;
    s->bits = g_strip; s->w = s->pitch = STRIP_W; s->h = TILE_H;
    MEM32(G_WIDTH) = (uint32_t)panel_n() * TILE;                                /* and so no wall */
    MEM32(G_HEIGHT) = TILE_H;
    MEM32(PANEL + 16) = MEM32(PANEL + 8) = 0;
    MEM32(G_CLIP) = MEM32(G_CLIP + 4) = 0;
    MEM32(G_CLIP + 8) = MEM32(G_WIDTH) + 1; MEM32(G_CLIP + 12) = TILE_H;
}

/* The palette's nearest color, remembered until that color changes. */
static uint32_t g_lut[256], g_turn = 1, g_changed[256];       /* the palette, and when each last changed */
static void colors_now(void) {
    uint32_t lut[256];
    lut_of(g_primary, lut);
    if (!memcmp(lut, g_lut, sizeof lut)) return;
    g_turn++;
    for (int i = 0; i < 256; i++) if (lut[i] != g_lut[i]) g_lut[i] = lut[i], g_changed[i] = g_turn;
}
static uint8_t nearest(int r, int g, int b) {
    static uint8_t is[1 << 18];
    static uint32_t since[1 << 18];
    int k = r >> 2 << 12 | g >> 2 << 6 | b >> 2, best = 0, least = 1 << 30;
    if (since[k] && since[k] >= g_changed[is[k]]) return is[k];
    for (int i = 0; i < 256; i++) {
        if (i == KEY) continue;
        int dr = (int)(g_lut[i] >> 16 & 255) - r, dg = (int)(g_lut[i] >> 8 & 255) - g, db = (int)(g_lut[i] & 255) - b;
        int d = 3 * dr * dr + 4 * dg * dg + 2 * db * db;
        if (d < least) least = d, best = i;
    }
    since[k] = g_turn;
    return is[k] = (uint8_t)best;
}
typedef struct { uint8_t* p; int pitch, w, h; } Pic;
/* The first cols columns of a picture made small, each new pixel the mean of
 * what it covers. */
static void shrink(Pic a, Pic o, int cols) {
    for (int y = 0; y < o.h; y++)
        for (int x = 0; x < cols; x++) {
            int x0 = x * a.w, x1 = x0 + a.w, y0 = y * a.h, y1 = y0 + a.h, r = 0, g = 0, b = 0, all = 0;
            for (int v = y0 / o.h; v * o.h < y1; v++)
                for (int u = x0 / o.w; u * o.w < x1; u++) {
                    int l = u * o.w > x0 ? u * o.w : x0, e = (u + 1) * o.w < x1 ? (u + 1) * o.w : x1;
                    int t = v * o.h > y0 ? v * o.h : y0, f = (v + 1) * o.h < y1 ? (v + 1) * o.h : y1;
                    int k = (e - l) * (f - t);
                    uint32_t c = g_lut[a.p[v * a.pitch + u]];
                    r += k * (int)(c >> 16 & 255); g += k * (int)(c >> 8 & 255); b += k * (int)(c & 255); all += k;
                }
            o.p[y * o.pitch + x] = nearest(r / all, g / all, b / all);
        }
}
/* A small picture kept, until its original or one of the colors in it changes. */
typedef struct { uint8_t had[640 * 41], out[484 * 43], used[256]; int cols; uint32_t since; } Kept;
static uint8_t* kept(Kept* k, Pic a, int w, int h, int cols) {
    int same = k->since && k->cols == cols;
    for (int y = 0; y < a.h && same; y++) same = !memcmp(k->had + y * a.w, a.p + y * a.pitch, (size_t)a.w);
    for (int i = 0; i < 256 && same; i++) same = !k->used[i] || g_changed[i] <= k->since;
    if (same) return k->out;
    for (int y = 0; y < a.h; y++) memcpy(k->had + y * a.w, a.p + y * a.pitch, (size_t)a.w);
    shrink(a, (Pic){ k->out, w, w, h }, cols);
    memset(k->used, 0, sizeof k->used);
    for (int i = 0; i < a.w * a.h; i++) k->used[k->had[i]] = 1;
    for (int y = 0; y < h; y++) for (int x = 0; x < cols; x++) k->used[k->out[y * w + x]] = 1;
    k->cols = cols; k->since = g_turn;
    return k->out;
}
void dd_grass(int x, int y, int w, int h) {
    Surface* s = g_draw.s;
    if (!g_draw.on || x < 0 || y < 0 || x + w > s->w || y + h > s->h) return;
    colors_now();
    uint8_t c[4] = { nearest(4, 76, 4), nearest(4, 76, 4), nearest(0, 64, 0), nearest(8, 88, 8) };
    uint32_t r = 7;
    for (int v = 0; v < h; v++) for (int u = 0; u < w; u++) { r = r * 1103515245u + 12345u; s->bits[(y + v) * s->pitch + x + u] = c[r >> 20 & 3]; }
}
/* A picture larger than its tile stays off the others: what is around is kept, and put back. */
void dd_tile(int x, int y, int w, int h, int back) {
    enum { SIDE = 120, W = 300, H = 300 };
    static uint8_t held[H][W];
    Surface* s = g_draw.s;
    if (!g_draw.on || w + 2 * SIDE > W || h + 2 * SIDE > H) return;
    for (int v = 0; v < h + 2 * SIDE; v++) for (int u = 0; u < w + 2 * SIDE; u++) {
        int at = x + u - SIDE, row = y + v - SIDE;
        if (at < 0 || row < 0 || at >= s->w || row >= s->h || (u >= SIDE && u < SIDE + w && v >= SIDE && v < SIDE + h)) continue;
        uint8_t* d = &s->bits[row * s->pitch + at];
        if (back) *d = held[v][u]; else held[v][u] = *d;
    }
}
static void panel_put(void) {
    static Kept tile[TILES];
    const uint8_t* pic[TILES];
    Surface* s = g_draw.s;
    int n = panel_n(), w = panel_right(), top = (int)MEM32(G_HEIGHT) - SMALL_H, scroll = panel_scroll();
    colors_now();
    for (int i = 0; i < n; i++) pic[i] = kept(&tile[i], (Pic){ g_strip + i * TILE, STRIP_W, TILE, PIC }, SMALL, SMALL_PIC, SMALL);
    if (w > s->w) w = s->w;
    for (int x = 0; x < w; x++) {
        int at = x + scroll, i = at / SMALL, c = at % SMALL;
        uint8_t* d = s->bits + top * s->pitch + x;
        if (i >= n) i = n - 1, c = SMALL - 1;                                   /* the last one's edge */
        for (int y = 0; y < SMALL_PIC; y++) d[y * s->pitch] = pic[i][y * SMALL + c];
        const uint8_t* q = g_strip + i * TILE + PRICE * STRIP_W + (c < 6 ? c : c >= SMALL - 6 ? c + TILE - SMALL : c + (TILE - SMALL) / 2);
        for (int y = 0; y < SMALL_PRICE; y++) d[(SMALL_PIC + y) * s->pitch] = q[y * STRIP_W];
    }
}
/* The game says next which part of the screen it drew on: args, or 0. */
void bb_panel_end(uint32_t args) {
    if (!g_draw.on) return;
    draw_end();
    double t = pace_ms();
    panel_put();
    pace_add(PACE_COLORS, t);
    if (args) {
        MEM32(args) = 0; MEM32(args + 4) = MEM32(G_HEIGHT) - SMALL_H - 1;
        MEM32(args + 8) = (uint32_t)panel_right(); MEM32(args + 12) = MEM32(G_HEIGHT) - 1;
    }
}
/* For the game's own division by its tile's width. */
uint32_t bb_panel_x(uint32_t x) { return (uint32_t)((panel_scroll() + (int)x) / SMALL * TILE - panel_scroll()); }
/* Where the panel begins, down from the top, over a point across. */
uint32_t bb_panel_y(uint32_t x) { return (int)x < panel_n() * SMALL - panel_scroll() ? MEM32(PANEL + 16) : MEM32(G_HEIGHT); }
/* Below which line the screen's sides scroll the panel and not the map: only
 * the mouse, and only a panel with more on it than fits. */
uint32_t bb_panel_side(void) {
    int keys = MEM32(0x484520) || MEM32(0x484528) || MEM32(0x484524) || MEM32(0x48452C);
    return !keys && panel_n() * SMALL > (int)MEM32(G_WIDTH) ? MEM32(PANEL + 4) : MEM32(G_HEIGHT);
}

int dd_panel(int x, int y, int way) {
    uint32_t by = (uint32_t)(way * SMALL * 2);
    if (panel_n() * SMALL <= (int)MEM32(G_WIDTH) || y < (int)bb_panel_y((uint32_t)x)) return 0;
    guest(sub_0041A9E0, PANEL, 1, &by);
    return 1;
}

/* ---- whoever is chosen ----
 * The face, its bubble and its counts are drawn for the bottom right corner of
 * 640x480: here, for the screen's, above the panel when its tiles reach there. */
static uint32_t jobs_of(int* n);
#define FACE 0x6A98E0u                    /* x, y; +0x20 shown */
enum { JOB = 34 };                        /* from one of a villager's buttons to the next */
static int face_up(void) {
    int n;
    jobs_of(&n);
    return panel_right() > (int)MEM32(G_WIDTH) - (n ? 134 + n * JOB : 130) ? SMALL_H : 0;
}
static int wheel_down(void) { return 188 - face_up(); }     /* the spells' wheel: over the face, not under the bar */
uint32_t bb_wheel_down(void) { return (uint32_t)wheel_down(); }
void bb_face_begin(void) {
    int up = face_up();
    if (!draw_begin()) return;
    g_draw.s->bits += (int)bb_extra - up * g_draw.s->pitch;
    MEM32(G_WIDTH) = 640;
    MEM32(G_CLIP) = 0; MEM32(G_CLIP + 4) = (uint32_t)up; MEM32(G_CLIP + 8) = 640; MEM32(G_CLIP + 12) = MEM32(G_HEIGHT) - (uint32_t)up;
}
void bb_face_end(uint32_t args) {
    if (!g_draw.on) return;
    draw_end();
    if (args) for (int i = 0; i < 4; i++) MEM32(args + 4 * i) += i & 1 ? 0u - (uint32_t)face_up() : bb_extra;
}

/* The groups' tabs, in a row under the bar: the number, and how many they are. A
 * click chooses it, a second one goes there; with Ctrl it becomes whoever is
 * chosen, with Shift they join it. "+" makes a new one. For a controller too. */
enum { TAB_X = 208, TAB_W = 32, TAB_H = 20, TAB_GAP = 3 };
static int tabs_now(int8_t* tab) {        /* which, left to right; the new one as 16 + its number */
    int n = 0, add;
    if (!g_opt.groups || !bb_up || !map_view()) return 0;
    for (int g = 1; g <= GROUPS; g++) if (ui_group_size(g % GROUPS)) tab[n++] = (int8_t)(g % GROUPS);
    if ((add = ui_group_new()) >= 0) tab[n++] = (int8_t)(16 + add);
    return n;
}
static int tab_at(int x, int y) {
    int8_t tab[GROUPS + 1];
    int n = tabs_now(tab), i = (x - TAB_X) / (TAB_W + TAB_GAP);
    return x >= TAB_X && i < n && y >= LOW_H + 3 && y < LOW_H + 3 + TAB_H ? tab[i] : -1;
}
static void small_text(uint8_t* p, int pitch, const char* t, int big, uint8_t c) {
    static const uint8_t font[11][7] = { { 14,17,19,21,25,17,14 }, { 4,12,4,4,4,4,14 }, { 14,17,1,2,4,8,31 }, { 31,2,4,2,1,17,14 }, { 2,6,10,18,31,2,2 },
        { 31,16,30,1,1,17,14 }, { 6,8,16,30,17,17,14 }, { 31,1,2,4,8,8,8 }, { 14,17,17,14,17,17,14 }, { 14,17,17,15,1,2,12 }, { 0,4,4,31,4,4,0 } };
    for (; *t; t++, p += 6 * big) for (int y = 0; y < 7 * big; y++) for (int x = 0; x < 5 * big; x++)
        if (font[*t == '+' ? 10 : *t - '0'][y / big] >> (4 - x / big) & 1) p[y * pitch + x] = c;
}
static void again(uint32_t* was, uint32_t* left, const uint32_t* now) {      /* where it was, that much of the map is to be drawn again */
    for (int k = 0; k < 2; k++) {
        if (*left) {
            uint32_t a[5] = { was[0], was[1], was[2], was[3], 1 };
            --*left;
            guest(sub_00418900, 0x5D19E0, 5, a);
        }
        if (!now) return;
        if (k || !memcmp(now, was, 16)) { *left = 3; if (!k) continue; return; }
        memcpy(was, now, 16); *left = 3;
    }
}
static void tabs_draw(void) {
    static uint32_t was[4], left;
    int8_t tab[GROUPS + 1];
    int n = tabs_now(tab);
    if (n && draw_begin()) {
        Surface* s = g_draw.s;
        colors_now();
        uint8_t dark = nearest(28, 34, 32), stone = nearest(120, 116, 130), gold = nearest(226, 178, 80), white = nearest(240, 236, 220);
        for (int i = 0; i < n; i++) {
            int x = TAB_X + i * (TAB_W + TAB_GAP), g = tab[i] & 15, add = tab[i] >= 16, on = !add && ui_group_chosen(g);
            char t[8];
            if (x + TAB_W > (int)g_draw.w) break;
            uint8_t* p = s->bits + (LOW_H + 3) * s->pitch + x;
            for (int y = 0; y < TAB_H; y++) for (int q = 0; q < TAB_W; q++)
                p[y * s->pitch + q] = y < 1 + on || q < 1 + on || y >= TAB_H - 1 - on || q >= TAB_W - 1 - on ? on ? gold : stone : dark;
            sprintf(t, "%d", g);
            small_text(p + 3 * s->pitch + 4, s->pitch, add ? "+" : t, 2, add ? white : gold);
            if (!add) sprintf(t, "%d", ui_group_size(g));
            small_text(p + 10 * s->pitch + 17, s->pitch, t, 1, white);
        }
        draw_end();
    }
    uint32_t now[4] = { TAB_X, LOW_H + 3, (uint32_t)(TAB_X + n * (TAB_W + TAB_GAP)), LOW_H + 3 + TAB_H + 1 };
    again(was, &left, n ? now : NULL);
}

/* What a villager can be told to do: the game has the buttons in the top bar,
 * here they are beside the face. The full pages keep the game's. */
static uint32_t jobs_of(int* n) {        /* whoever is chosen, if ours and with something to do */
    uint32_t me = MEM32(0x4844A8);
    *n = 0;
    if (!bb_up || !me || !MEM8(me + 0x451)) return 0;
    uint32_t o = MEM32(0x553F90) + 314 * MEM32(me + 0x452);
    if (MEM8(o + 0xF7) != MEM8(0x4843F0)) return 0;
    int c = (int)MEM32(0x5E5EEE + 292 * MEM8(o + 0xF4));
    if (c > 0 && c <= 6 && MEM32(FACE + 0x20)) *n = c;
    return o;
}
static int job_x(int i) { return (int)MEM32(G_WIDTH) - 134 - (i + 1) * JOB; }
static int job_y(void) { return (int)MEM32(G_HEIGHT) - 38 - face_up(); }
static int job_at(int x, int y) {
    int n;
    jobs_of(&n);
    if (y < job_y() || y >= job_y() + 35) return -1;
    for (int i = 0; i < n; i++) if (x >= job_x(i) && x < job_x(i) + JOB) return i;
    return -1;
}
static void picture(uint32_t pic, int x, int y, int frame) {
    uint32_t a[4] = { (uint32_t)x, (uint32_t)y, (uint32_t)frame, 1 };
    guest(sub_0042FD90, pic, 4, a);
}
void bb_jobs_draw(void) {
    static uint32_t was[4], left;         /* where they were: that much of the map is to be drawn again */
    int n;
    tabs_draw();
    uint32_t o = jobs_of(&n);
    for (int i = 0; i < n; i++) {
        uint8_t job = MEM8(0x5E5EE8 + 292 * MEM8(o + 0xF4) + i);
        picture(MEM32(MEM8(o + 0xFC) == job ? 0x63F030 : 0x63F0A0), job_x(i), job_y(), MEM8(0x5F6F58 + 33 * job));
    }
    uint32_t now[4] = { (uint32_t)job_x(n - 1), (uint32_t)job_y(), (uint32_t)job_x(0) + JOB + 2, (uint32_t)job_y() + 36 };
    again(was, &left, n ? now : NULL);
    g_esp += 4;
}
/* A click on the face, or on a button beside it. */
void bb_face_click(void) {
    int i = job_at((int)ARG(0), (int)ARG(1)), tab = tab_at((int)ARG(0), (int)ARG(1));
    if (tab >= 0) {
        uint32_t snd = MEM32(0x4842D8);
        guest(sub_00415860, 0, 1, &snd);
        ui_group(tab & 15, tab >= 16 ? GROUP_NEW : MEM32(0x484738) ? GROUP_SET : MEM32(0x48473C) ? GROUP_ADD : GROUP_PICK);
        MEM8(0x5C5B64) = 0;
        RET(1, 2);
        return;
    }
    if (i >= 0) {
        uint32_t a = (uint32_t)i, snd = MEM32(0x4842D8);
        guest(sub_00419CD0, 0, 1, &a);
        guest(sub_00415860, 0, 1, &snd);
        MEM8(0x5C5B64) = 0;
        RET(1, 2);
        return;
    }
    ARG(0) -= bb_extra; ARG(1) += (uint32_t)face_up();
    sub_0042A480();
}
/* The hints: of the spells' wheel and of these buttons. */
void bb_wheel_hint(void) {
    int i = job_at((int)ARG(0), (int)ARG(1)), n, tab = tab_at((int)ARG(0), (int)ARG(1));
    if (tab >= 0) {
        *(char*)PTR(ARG(2)) = 0;          /* its number says it */
        RET(1, 3);
        return;
    }
    if (i >= 0) {
        uint32_t o = jobs_of(&n);
        strcpy((char*)PTR(ARG(2)), (const char*)PTR(0x5F6F38 + 33 * MEM8(0x5E5EE8 + 292 * MEM8(o + 0xF4) + i)));
        RET(1, 3);
        return;
    }
    ARG(0) -= bb_extra; ARG(1) += bb_up - (uint32_t)wheel_down();
    sub_0041B950();
}
/* Is this point on something that lies over the map? */
int dd_over(int x, int y) {
    int n, w = (int)MEM32(G_WIDTH), up = face_up();
    jobs_of(&n);
    if (y < LOW_H || y >= (int)bb_panel_y((uint32_t)x) || job_at(x, y) >= 0 || tab_at(x, y) >= 0) return 1;
    if (MEM32(FACE + 0x20) && x >= (int)(MEM32(FACE) + bb_extra) && y >= (int)MEM32(FACE + 4) - up) return 1;
    if (MEM32(0x5EAC80) && x < 0xB4 && y < 0x93) return 1;
    if (MEM8(0x6B0858 + 0x20) && x >= w - 143 && y >= 30 + wheel_down() && y < 190 + wheel_down()) return 1;
    static const uint32_t page[] = { 0x6B08C0, 0x6A8EF8 };
    for (int i = 0; i < 2; i++)
        if (MEM32(page[i]) && x >= (int)MEM32(page[i] + 6) && y >= (int)MEM32(page[i] + 10) && x <= (int)MEM32(page[i] + 14) && y <= (int)MEM32(page[i] + 18)) return 1;
    return 0;
}

void bb_bar_at(uint32_t args);
/* ---- the top bar ----
 * A 640x41 picture. On the map it is smaller: the game draws it, and later the
 * money, into a strip of our own. Its right part, with the buttons of whoever
 * is chosen, goes to the corner, and bare stone from beside it fills the gap.
 * What hangs under it - the map of the land, the season, the spells - keeps its
 * size and moves up. The full pages are made for the game's own bar. */
static uint8_t g_bar[BAR_W * BAR_H];

void bb_bar_begin(int fresh) {
    if (!bb_up || !draw_begin()) return;
    Surface* s = g_draw.s;
    if (fresh) memset(g_bar, 0, sizeof g_bar);                 /* its corners are see-through */
    s->bits = g_bar; s->w = s->pitch = BAR_W; s->h = BAR_H;
    MEM32(G_WIDTH) = BAR_W;
    MEM32(G_CLIP) = MEM32(G_CLIP + 4) = 0; MEM32(G_CLIP + 8) = BAR_W; MEM32(G_CLIP + 12) = BAR_H;
}
static void bar_put(Kept* k, int cols) {
    Surface* s = g_primary->back;
    double t = pace_ms();
    colors_now();
    const uint8_t* q = kept(k, (Pic){ g_bar, BAR_W, BAR_W, BAR_H }, LOW_W, LOW_H, cols);
    for (int y = 0; y < LOW_H; y++) memcpy(s->bits + y * s->pitch, q + y * LOW_W, (size_t)cols);
    pace_add(PACE_COLORS, t);
}
/* After the last digit: all of the money. */
void bb_bar_money(void) {
    static Kept k;
    if (bb_up && g_primary && g_primary->back && g_primary->back->bpp == 8) bar_put(&k, LOW_MONEY);
}
void bb_bar_end(int fresh) {
    static Kept k;
    Surface* s = g_draw.s;
    if (!g_draw.on) return;
    draw_end();
    if (!fresh) return;
    bar_put(&k, LOW_W);
    int gap = (int)MEM32(G_WIDTH) - LOW_W, pairs = (gap + 2 * LOW_STONE - 1) / (2 * LOW_STONE);
    int n = (gap + 2 * pairs - 1) / (2 * pairs);               /* there and back, so that both ends join */
    for (int y = 0; y < LOW_H; y++) {
        uint8_t* d = s->bits + y * s->pitch + LOW_CUT;
        memmove(d + gap, d, LOW_W - LOW_CUT);
        for (int x = 0; x < gap; x++) {
            int k = x % (2 * n);
            d[x] = d[k < n ? -1 - k : k - 2 * n];
        }
    }
}
/* ---- what there is to eat and drink ----
 * In the bar's right end, where the buttons were: the villagers, and the bread,
 * milk, water and ale in all of their own buildings together. */
enum { G_PEOPLE, G_BREAD, G_MILK, G_WATER, G_ALE, GOODS };
static int g_good_x[GOODS + 1], g_good[GOODS];
static uint8_t g_food[BAR_W * BAR_H];
static void face_small(uint8_t* to, int w, int h) {        /* a villager's picture, over the stone */
    enum { P = 102 };
    static uint8_t a[P * P], b[P * P], mask[64 * 64], pic[64 * 64];
    static uint32_t since;
    Surface* s = g_draw.s;
    if (since != g_turn) {
        since = g_turn;
        s->w = s->pitch = P; s->h = P;
        MEM32(G_WIDTH) = P; MEM32(G_CLIP + 8) = MEM32(G_CLIP + 12) = P;
        memset(a, 1, sizeof a); memset(b, 2, sizeof b);
        s->bits = a; picture(MEM32(0x663500), 0, 0, 0);
        s->bits = b; picture(MEM32(0x663500), 0, 0, 0);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int all = 0, in = 0;
            for (int v = y * P / h; v < (y + 1) * P / h; v++) for (int u = x * P / w; u < (x + 1) * P / w; u++) all++, in += a[v * P + u] == b[v * P + u];
            mask[y * w + x] = in * 2 > all;
        }
        for (int i = 0; i < P * P; i++) if (a[i] != b[i]) a[i] = 0;
        shrink((Pic){ a, P, P, P }, (Pic){ pic, w, w, h }, w);
    }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (mask[y * w + x]) to[y * BAR_W + x] = pic[y * w + x];
}
void bb_bar_food(void) {
    static const uint8_t frame[GOODS] = { 0, 1, 2, 0, 3 };
    static Kept k;
    uint32_t me = MEM32(0x4844A8);
    g_esp += 4;
    if (!bb_up || !me) return;
    int n[GOODS] = { 0 }, ale = 0, x = 12;
    uint8_t who = MEM8(0x4843F0);
    for (uint32_t o = MEM32(0x554F98), i = 0; o && i < 5000; o = MEM32(o + 4), i++) {
        if (MEM8(o + 0xF7) != who) continue;
        uint8_t t = MEM8(o + 0xD4), kind = MEM8(0x6638C7 + 914 * t);
        int have = MEM32(o + 0x38) ? MEM16(MEM32(o + 0x38)) : 0;
        if (t == 0x67 || t == 0x68) n[G_PEOPLE]++;
        else if (kind == 7) n[G_BREAD] += have;
        else if (kind == 0x12) n[G_MILK] += have;
        else if (kind == 1) n[G_WATER] += have;
        else if (kind == 9) n[G_ALE] += have, ale = 1;
    }
    if (!draw_begin()) return;
    colors_now();
    Surface* s = g_draw.s;
    for (int y = 0; y < BAR_H; y++) for (int i = 0; i < BAR_W; i++) {
        int q = i % 124;                                                     /* bare stone, there and back */
        g_food[y * BAR_W + i] = g_bar[y * BAR_W + 393 + (q < 62 ? q : 123 - q)];
    }
    for (int i = 0; i < GOODS; i++) {
        char t[12];
        g_good_x[i] = x; g_good[i] = i != G_ALE || ale;
        if (!g_good[i]) continue;
        if (i == G_PEOPLE) face_small(g_food + 6 * BAR_W + x, 28, 28);
        s->bits = g_food; s->w = s->pitch = BAR_W; s->h = BAR_H;
        MEM32(G_WIDTH) = BAR_W; MEM32(G_CLIP) = MEM32(G_CLIP + 4) = 0; MEM32(G_CLIP + 8) = BAR_W; MEM32(G_CLIP + 12) = BAR_H;
        if (i != G_PEOPLE) picture(MEM32(0x640CE0), x, 6, frame[i]);
        x += i == G_PEOPLE ? 30 : 24;
        sprintf(t, "%d", n[i]);
        for (const char* c = t; *c; c++, x += 13) picture(MEM32(0x5F9174), x, 14, *c - '0');
        x += 12;
    }
    g_good_x[GOODS] = x;
    draw_end();
    if (x > 560) x = 560;
    if (x < 190) x = 190;                                                    /* over all of the buttons' places */
    int cols = x * LOW_W / BAR_W, at = (int)MEM32(G_WIDTH) - 6 - cols;
    const uint8_t* q = kept(&k, (Pic){ g_food, BAR_W, BAR_W, BAR_H }, LOW_W, LOW_H, cols);
    for (int y = 0; y < LOW_H; y++) memcpy(s->bits + y * s->pitch + at, q + y * LOW_W, (size_t)cols);
    for (int i = 0; i <= GOODS; i++) g_good_x[i] = at + g_good_x[i] * LOW_W / BAR_W;
}
void bb_bar_hint(void) {
    static const uint32_t name[GOODS] = { 0, 0x603858, 0x60385C, 0x603854, 0 };
    int x = (int)ARG(0), y = (int)ARG(1);
    if (bb_up && y < LOW_H) for (int i = 0; i < GOODS; i++) if (g_good[i] && x >= g_good_x[i] && x < g_good_x[i + 1]) {
        strcpy((char*)PTR(ARG(2)), name[i] && MEM32(name[i]) ? (const char*)PTR(MEM32(name[i])) : i == G_PEOPLE ? "villagers" : "ale");
        RET(1, 3);
        return;
    }
    bb_bar_at(g_esp + 4);
    sub_0041A0B0();
}
/* A click's or a hint's x and y, as on the game's own bar. */
void bb_bar_at(uint32_t args) {
    int x = (int)MEM32(args), y = (int)MEM32(args + 4);
    if (!bb_up) return;
    if (x >= LOW_CUT) x = LOW_CUT - 20;                                        /* bare stone */
    MEM32(args) = (uint32_t)((x * BAR_W + BAR_W / 2) / LOW_W);
    MEM32(args + 4) = y < LOW_H ? (uint32_t)((y * BAR_H + BAR_H / 2) / LOW_H) : (uint32_t)y + bb_up;
}
/* The map of the land, drawn where the game has it but higher. */
void bb_land_begin(void) { if (draw_begin()) g_draw.s->bits -= (int)bb_up * g_draw.s->pitch; }
void bb_land_end(void) { if (g_draw.on) draw_end(); }

/* All of it at once, so that every corner can be clicked; the game's own shows
 * only what is near. The wheel over it changes that. A pixel right is 19/8 of a
 * square's x - y, one down 19/4 of its x + y: the land's diamond is 160 by 80. */
enum { LAND_X = 10, LAND_Y = 48, LAND_W = 160, LAND_H = 98 };
int dd_over_land(int x, int y) {
    return MEM32(0x5EAC80) && !MEM8(0x5EAC8D) && MEM32(G_MODE) == 2 && x < 0xAC && y + (int)bb_up > 0x30 && y + (int)bb_up < 0x92;
}
void bb_land(void) {
    if (!g_opt.land || !g_draw.on) { sub_0041D670(); return; }
    int cx = (int)ARG(1), cy = (int)ARG(2), snow = MEM32(0x484768) == 3 ? 0x100 : 0;
    const uint8_t* cells = (const uint8_t*)PTR(0x559B60);
    colors_now();
    for (int y = LAND_Y; y < LAND_Y + LAND_H; y++) {
        uint8_t* to = g_draw.s->bits + y * g_draw.s->pitch;
        for (int x = LAND_X; x < LAND_X + LAND_W; x++) {
            int n = 0, seen = 0, r = 0, g = 0, b = 0;
            for (int i = 0; i < 4; i++) {                      /* the mean of what the pixel covers */
                int u = (x - cx) * 19 / 8 + (i & 1), v = 192 + (y - cy) * 19 / 4 + (i & 2), px = (u + v) >> 1, py = (v - u) >> 1;
                if (px < 1 || py < 1 || px > 190 || py > 190) continue;
                n++;
                const uint8_t* c = cells + (py * 192 + px) * 12;
                uint32_t f = *(const uint32_t*)(c + 8);
                if (!(f & 0x1800)) continue;
                seen++;
                uint8_t k = (uint8_t)((c[1] ? 0xC4 : MEM8(0x559250 + 4 * (c[0] + snow) + (i & 3))) + ((f & 0x1000) != 0));
                r += g_lut[k] >> 16 & 255; g += g_lut[k] >> 8 & 255; b += g_lut[k] & 255;
            }
            to[x] = seen ? nearest(r / n, g / n, b / n) : 0;
        }
    }
    for (int pass = 0; pass < 2; pass++)
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
            int ox = MEM8(o + 0xD8), oy = MEM8(o + 0xD9), type = MEM8(o + 0xD4);
            uint32_t f = MEM32(0x559B68 + (uint32_t)(oy * 192 + ox) * 12);
            uint32_t at[4] = { (uint32_t)(cx + (ox - oy) * 8 / 19), (uint32_t)(cy + (ox + oy - 192) * 4 / 19), 0, 1 };
            if (pass) {                                        /* the places' names, over all else */
                if (type != 98 || !(f & 0x800) || !MEM32(o + 0x3C)) continue;
                int half = (int)strlen((const char*)PTR(MEM32(o + 0x3C))) * 2 + 3, x = (int)at[0];
                if (x > LAND_X + LAND_W - half) x = LAND_X + LAND_W - half;
                if (x < LAND_X + half) x = LAND_X + half;
                uint32_t a[4] = { MEM32(o + 0x3C), (uint32_t)x, at[1] - 7, 1 };
                guest(sub_00430560, 0x5C5B70, 4, a);
            } else if (!(f & 0x4000) && (type == 103 || type == 104)) {
                at[2] = type == 104 ? 5 : MEM8(o + 0xF7);
                guest(sub_0042FD90, MEM32(0x6AFCFC), 4, at);
            }
        }
    /* what the screen shows of it */
    int mx = cx + ((int)MEM32(0x4846E4) - (int)MEM32(0x4846E8)) * 8 / 19, my = cy + ((int)MEM32(0x4846E4) + (int)MEM32(0x4846E8) - 192) * 4 / 19;
    int w = (int)(bb_map_w / 2 / 40 * 8 / 19), h = (int)(bb_map_h / 2 / 20 * 4 / 19);
    uint8_t white = nearest(255, 255, 255);
    for (int y = my - h; y <= my + h; y++)
        for (int x = mx - w; x <= mx + w; x++)
            if ((y == my - h || y == my + h || x == mx - w || x == mx + w) && x >= LAND_X && y >= LAND_Y && x < LAND_X + LAND_W && y < LAND_Y + LAND_H)
                g_draw.s->bits[y * g_draw.s->pitch + x] = white;
    RET(0, 0);
}
/* The square that a click on it means. */
void bb_land_at(void) {
    if (!g_opt.land) { sub_0041DD80(); return; }
    int u = ((int)MEM32(0x4846B8) - (int)ARG(0)) * 19 / 8, v = 192 + ((int)MEM32(0x4846BC) - (int)ARG(1)) * 19 / 4;
    int x = (u + v) / 2, y = (v - u) / 2;
    MEM8(ARG(4)) = (uint8_t)(x < 1 ? 1 : x > 190 ? 190 : x);
    MEM8(ARG(5)) = (uint8_t)(y < 1 ? 1 : y > 190 ? 190 : y);
    RET(0, 0);
}

/* Each turn: the panel out, and the spells' wheel in the corner. */
int g_test_wizard;                       /* --wizard: whoever is chosen is one, with every spell */
int g_test_tiles;                        /* --tiles N: that many different ones to build, to test */
static void panel_out(void) {
    if (MEM32(G_MODE) != 2) return;
    uint32_t me = MEM32(0x4844A8);
    if (g_test_tiles && me) {
        int n = 0;
        for (uint32_t id = 1; id < 220 && n < g_test_tiles; id++)
            if (MEM16(0x6638B8 + 914 * id) && MEM8(0x663538 + 914 * id) > ' ') MEM8(me + 0x27E + n++) = (uint8_t)id;
        MEM8(me + 0x2BE) = (uint8_t)n;
    }
    if (g_test_wizard && me && MEM8(me + 0x451) == 1) {
        MEM8(MEM32(0x553F90) + 314 * MEM32(me + 0x452) + 0xF4) = 9;
        for (uint32_t i = 0; i < 7; i++) MEM8(me + 0x9E0 + i) = 1;
    }
    MEM32(PANEL) = 1;
    MEM32(PANEL + 4) = MEM32(PANEL + 16) = MEM32(G_HEIGHT) - SMALL_H;
    int most = panel_n() * SMALL - (int)MEM32(G_WIDTH);
    if (panel_scroll() > most) MEM32(PANEL + 8) = (uint32_t)(most > 0 ? most : 0);
    MEM32(0x6B0860) = 500 + bb_extra;
    uint32_t wheel = 60 - bb_up + (map_view() ? (uint32_t)wheel_down() : 0);
    if (MEM32(0x6B0864) != wheel) { MEM32(0x6B0864) = wheel; MEM8(0x4847BC) = 2; }
}

/* The game draws its map (sub_0040B9E0). */
void bb_map_pass(void) {
    Surface *s[2] = { g_primary, g_primary ? g_primary->back : NULL }, was[2];
    uint32_t w = MEM32(G_WIDTH), h = MEM32(G_HEIGHT);
    if (g_z == 1 || !s[1] || s[1]->bpp != 8) { sub_0040B9E0(); return; }
    for (int i = 0; i < 2; i++) {
        was[i] = *s[i];
        if (!g_big[i].px) g_big[i].px = g_big_px[i];
        s[i]->bits = g_big[i].px; s[i]->w = (int)bb_map_w; s[i]->h = (int)bb_map_h; s[i]->pitch = BIG_W;
    }
    MEM32(G_WIDTH) = bb_map_w; MEM32(G_HEIGHT) = bb_map_h;
    sub_0040B9E0();
    MEM32(G_WIDTH) = w; MEM32(G_HEIGHT) = h;
    for (int i = 0; i < 2; i++) { s[i]->bits = was[i].bits; s[i]->w = was[i].w; s[i]->h = was[i].h; s[i]->pitch = was[i].pitch; }
    g_big[1].on = 1; g_big[1].w = (int)bb_map_w; g_big[1].h = (int)bb_map_h;
    for (int y = 0; y < s[1]->h; y++) memset(s[1]->bits + y * s[1]->pitch, KEY, w);
}
/* The game darkens a box for a text: what is under it has to be there first. */
void bb_box_begin(uint32_t args) {
    Surface* s = g_primary ? g_primary->back : NULL;
    if (!s || !g_big[1].on) return;
    int vw = dd_view_w();
    for (int y = max(0, (int)MEM32(args + 4)); y <= (int)MEM32(args + 12) && y < s->h; y++)
        for (int x = max(0, (int)MEM32(args)); x <= (int)MEM32(args + 8) && x < vw; x++) {
            uint8_t* p = s->bits + y * s->pitch + x;
            if (*p == KEY) *p = g_big[1].px[(2 * y + 1) * g_big[1].h / (2 * s->h) * BIG_W + (2 * x + 1) * g_big[1].w / (2 * vw)];
        }
}
/* One step out (1) or in (-1) about the pointer. */
double dd_zoom(int way, int mx, int my) {
    double z = g_zoom + way * 0.25, was = g_z;
    int w = (int)MEM32(G_WIDTH), h = (int)MEM32(G_HEIGHT);
    if (z < 1 || z > 2.5 || !map_view() || !g_primary || g_primary->bpp != 8) return g_zoom;
    g_zoom = z;
    dd_view();
    int mid[2] = { w / 2, (h + 0x29 - (int)bb_up) / 2 };
    MEM32(0x4846EC) = 0;
    MEM32(0x5FE288) += (uint32_t)(int)((mx - mid[0]) * (was - z));
    MEM32(0x5FE290) += (uint32_t)(int)((my - mid[1]) * (was - z));
    for (uint32_t i = 0; i < 32; i++) {                        /* the numbers that float up from things */
        MEM32(0x5EACA8 + 0x114 * i) += (uint32_t)(int)(mid[0] * (z - was));
        MEM32(0x5EACAC + 0x114 * i) += (uint32_t)(int)(mid[1] * (z - was));
    }
    return z;
}

/* A state from before widescreen has a 640 wide screen: give it the room. */
static void widen(Surface* s) {
    for (; s; s = s->back) {
        uint8_t* b = (uint8_t*)bb_alloc((size_t)WIDEST * s->h, 1);
        if (!b) return;
        for (int y = 0; y < s->h; y++) memcpy(b + y * WIDEST, s->bits + y * s->pitch, (size_t)s->w);
        bb_free(s->bits);
        s->bits = b; s->w = s->pitch = WIDEST;
    }
    hs->mode_w = WIDEST;
}

void dd_view(void) {
    Surface* s = g_primary;
    int map = map_view();
    int w = map ? g_opt.width : 640;
    if (!s || s->bpp != 8) return;
    if (s->w == 640) widen(s);
    if (w > s->w) w = s->w;
    uint32_t up = map ? BAR_H - LOW_H : 0;
    double z = map ? g_zoom : 1;
    int same = (int)MEM32(G_WIDTH) == w && bb_up == up && g_z == z && !g_redraw;
    g_z = z; g_redraw = 0;
    bb_up = up;
    bb_extra = (uint32_t)(w - 640);
    MEM32(G_WIDTH) = (uint32_t)w;
    bb_map_w = (uint32_t)(w * z); bb_map_h = (uint32_t)(MEM32(G_HEIGHT) * z); bb_map_top = (uint32_t)((0x29 - bb_up) * z);
    panel_out();
    if (same) return;
    MEM8(0x4847BC) = 2;                  /* the game's "draw all of it again", for both buffers */
    for (int i = 0; i < 2 && s; i++, s = s->back)
        if (s->w > 640) for (int y = 0; y < s->h; y++) memset(s->bits + y * s->pitch + 640, 0, (size_t)s->w - 640);
}

/* The presenter gives the mouse in pixels of what it last showed. */
static double g_shown = 1, g_compose_ms;
static int g_compose_n;
void pace_compose(void) { if (g_compose_n) fprintf(stderr, "[pace] zoom: %.2f ms a frame\n", g_compose_ms / g_compose_n); }
LPARAM dd_unscale(LPARAM l) { return g_shown == 1 ? l : MAKELPARAM((int)((short)LOWORD(l) / g_shown), (int)((short)HIWORD(l) / g_shown)); }

/* The title's menu with the picture of the land in its corner, in full color. */
static const uint32_t* with_picture(const Surface* s, int w, const uint32_t* lut) {
    enum { W = 640, H = 480, PW = 192, PH = 96, X = W - PW - 6, Y = 14 };
    static uint32_t out[W * H];
    const uint32_t* pic = w == W && s->h == H && s->bpp == 8 ? ui_picture() : NULL;
    if (!pic) return NULL;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) out[y * W + x] = lut[s->bits[y * s->pitch + x]];
    for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) if (pic[y * PW + x]) out[(Y + y) * W + X + x] = pic[y * PW + x] & 0xFFFFFF;
    return out;
}

void dd_present(void) {
    uint32_t lut[256];
    Surface* s = g_primary;
    if (!s) return;
    g_frames++;
    if (g_headless && g_pace && g_big[0].on) {                 /* what it takes to put them together */
        static uint32_t out[BIG_W * BIG_H];
        lut_of(s, lut);
        double t = pace_ms();
        compose(s->bits, s->pitch, dd_view_w(), s->h, g_big[0].px, g_big[0].w, g_big[0].h, lut, out, 0);
        g_compose_ms += pace_ms() - t; g_compose_n++;
    }
    if (g_headless || !g_wnd) return;
    lut_of(s, lut);
    present_frame f = { s->bits, dd_view_w(), s->h, s->bpp, s->pitch, lut, 0, 0 };
    double t = pace_ms();
    const uint32_t* title = with_picture(s, f.w, lut);
    if (title) { f.px = title; f.bpp = 32; f.pitch = f.w * 4; f.pal = NULL; }
    g_shown = 1;
    if (g_big[0].on) {
        static uint32_t out[BIG_W * BIG_H];
        int shrunk = g_present.scale == PRESENT_CRT || g_present.scale == PRESENT_INTEGER;
        compose(s->bits, s->pitch, f.w, f.h, g_big[0].px, g_big[0].w, g_big[0].h, lut, out, shrunk);
        if (!shrunk) { g_shown = (double)g_big[0].w / f.w; f.w = g_big[0].w; f.h = g_big[0].h; }
        f.px = out; f.bpp = 32; f.pitch = f.w * 4; f.pal = NULL;
    }
    pace_add(PACE_COLORS, t);
    t = pace_ms();
    int scale = g_present.scale, cw = 0, ch = 0;
    present_client(&cw, &ch);
    if (scale == PRESENT_NEAREST && (f.w > cw || f.h > ch)) g_present.scale = PRESENT_SHARP;   /* rather than leave pixels out */
    present_show(g_wnd, &f);
    g_present.scale = scale;
    pace_add(PACE_SHOW, t);
    g_pc.shows++;
}
long dd_frames(void) { return g_frames; }

static void shot(const char* path) {
    Surface* s = g_primary;
    int vw = dd_view_w();
    uint32_t lut[256];
    if (!s) return;
    lut_of(s, lut);
    uint32_t* zoomed = NULL;
    int vh = s->h;
    if (g_big[0].on && (zoomed = (uint32_t*)malloc((size_t)g_big[0].w * g_big[0].h * 4)) != NULL) {
        compose(s->bits, s->pitch, vw, vh, g_big[0].px, g_big[0].w, g_big[0].h, lut, zoomed, 0);
        vw = g_big[0].w; vh = g_big[0].h;
    }
    const uint32_t* title = zoomed ? NULL : with_picture(s, vw, lut);
    BITMAPFILEHEADER fh = { 0x4D42 };
    BITMAPINFOHEADER ih = { sizeof ih, vw, -vh, 1, 32, BI_RGB };
    fh.bfOffBits = sizeof fh + sizeof ih;
    fh.bfSize = fh.bfOffBits + vw * vh * 4;
    FILE* f = fopen(path, "wb");
    if (!f) { if (zoomed) (free)(zoomed); return; }
    fwrite(&fh, sizeof fh, 1, f);
    fwrite(&ih, sizeof ih, 1, f);
    if (zoomed) { fwrite(zoomed, 4, (size_t)vw * vh, f); (free)(zoomed); }
    else if (title) fwrite(title, 4, (size_t)vw * vh, f);
    else for (int y = 0; y < s->h; y++)
        for (int x = 0; x < vw; x++) {
            uint32_t c = s->bpp == 8 ? lut[s->bits[y * s->pitch + x]] : ((uint16_t*)(s->bits + y * s->pitch))[x];
            if (s->bpp == 16) c = (c >> 11 << 19) | ((c >> 5 & 63) << 10) | ((c & 31) << 3);
            fwrite(&c, 4, 1, f);
        }
    fclose(f);
    fprintf(stderr, "[vars] %u %u %u %u %u %u %u\n", MEM32(0x48426C), MEM32(0x484274), MEM32(0x484278), MEM32(0x48443C), MEM32(0x4847B4), MEM32(0x5CA308), MEM32(0x484754)); fprintf(stderr, "[shot] frame %ld -> %s\n", g_frames, path);
}

/* From another thread: taken when the game next shows a frame, a whole one. */
static const char* volatile g_shot;
void present_d3d_shot(const char* path);
void dd_shot(const char* path) {
    if (!g_headless) { present_d3d_shot(path); Sleep(100); return; }   /* the window as it is */
    g_shot = path;
    for (int i = 0; i < 500 && g_shot; i++) Sleep(2);
    if (g_shot) { g_shot = NULL; shot(path); }
}

/* ------------------------------------------------------------ palette */

static HRESULT WINAPI pal_QueryInterface(IDirectDrawPalette* p, REFIID r, void** o) { (void)p; (void)r; *o = NULL; return E_NOINTERFACE; }
static ULONG WINAPI pal_AddRef(IDirectDrawPalette* p) { return InterlockedIncrement(&((Palette*)p)->ref); }
static ULONG WINAPI pal_Release(IDirectDrawPalette* p) {
    LONG n = InterlockedDecrement(&((Palette*)p)->ref);
    if (!n) free(p);
    return n;
}
static HRESULT WINAPI pal_GetCaps(IDirectDrawPalette* p, DWORD* c) { (void)p; *c = DDPCAPS_8BIT | DDPCAPS_ALLOW256; return DD_OK; }
static HRESULT WINAPI pal_GetEntries(IDirectDrawPalette* p, DWORD f, DWORD start, DWORD n, PALETTEENTRY* e) {
    (void)f;
    if (start + n > 256) return DDERR_INVALIDPARAMS;
    memcpy(e, ((Palette*)p)->e + start, n * sizeof *e);
    return DD_OK;
}
static HRESULT WINAPI pal_Initialize(IDirectDrawPalette* p, IDirectDraw* d, DWORD f, PALETTEENTRY* e) { (void)p; (void)d; (void)f; (void)e; return DDERR_ALREADYINITIALIZED; }
static DWORD g_flipped;                  /* when the game last showed a frame */
static int g_late;                       /* colors set since, not shown yet */
void dd_late(void) {                     /* no frame came after all */
    if (g_late && timeGetTime() - g_flipped >= 50) { g_late = 0; dd_present(); }
}
/* The screen changed without a new frame: a nightfall's colors, the pointer
 * drawn again after a click. The frame about to come shows it; shown here too,
 * each would wait for the screen once more. */
static void show_soon(void) {
    if (timeGetTime() - g_flipped < 50) g_late = 1;
    else dd_present();
}
static HRESULT WINAPI pal_SetEntries(IDirectDrawPalette* p, DWORD f, DWORD start, DWORD n, PALETTEENTRY* e) {
    (void)f;
    if (start + n > 256) return DDERR_INVALIDPARAMS;
    memcpy(((Palette*)p)->e + start, e, n * sizeof *e);
    TRACE("Palette::SetEntries(%lu, %lu)\n", start, n);
    g_pc.pal++;
    if (g_primary && g_primary->pal == (Palette*)p) {
        show_soon();
    }
    return DD_OK;
}
static IDirectDrawPaletteVtbl g_pal_vt = {
    pal_QueryInterface, pal_AddRef, pal_Release, pal_GetCaps, pal_GetEntries, pal_Initialize, pal_SetEntries,
};

/* ------------------------------------------------------------ surface */


static Surface* surf_new(int w, int h, int bpp, DWORD caps) {
    Surface* s = (Surface*)bb_alloc(sizeof *s, 1);
    if (!s) return NULL;
    s->vt = hs->surf_vt;
    s->ref = 1;
    s->caps = caps;
    s->w = w;
    s->h = h;
    s->bpp = bpp;
    s->pitch = ((w * bpp / 8) + 3) & ~3;
    s->bits = (uint8_t*)bb_alloc((uint32_t)s->pitch * h + 16, 1);
    if (!s->bits) { bb_free(s); return NULL; }
    return s;
}

#define S(p) ((Surface*)(p))

static HRESULT WINAPI s_QueryInterface(IDirectDrawSurface* p, REFIID r, void** o) {
    (void)p;
    fprintf(stderr, "[ddraw] Surface::QueryInterface({%08lX-...}): no\n", r->Data1);
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI s_AddRef(IDirectDrawSurface* p) { return InterlockedIncrement(&S(p)->ref); }
static ULONG WINAPI s_Release(IDirectDrawSurface* p) {
    Surface* s = S(p);
    LONG n = InterlockedDecrement(&s->ref);
    if (!n) {
        TRACE("Surface %dx%d released\n", s->w, s->h);
        if (s == g_primary) g_primary = NULL;
        if (s->back) s_Release((IDirectDrawSurface*)s->back);
        if (s->pal) pal_Release((IDirectDrawPalette*)s->pal);
        bb_free(s->bits);
        free(s);
    }
    return n;
}
static HRESULT WINAPI s_AddAttachedSurface(IDirectDrawSurface* p, IDirectDrawSurface* a) { (void)p; (void)a; UNIMPL("AddAttachedSurface"); }
static HRESULT WINAPI s_AddOverlayDirtyRect(IDirectDrawSurface* p, RECT* r) { (void)p; (void)r; UNIMPL("AddOverlayDirtyRect"); }

/* Clip a src rect and a dst position to both surfaces; 0 if nothing is left. */
static int clip(Surface* d, Surface* s, RECT* sr, int* dx, int* dy) {
    if (sr->left < 0) { *dx -= sr->left; sr->left = 0; }
    if (sr->top < 0) { *dy -= sr->top; sr->top = 0; }
    if (sr->right > s->w) sr->right = s->w;
    if (sr->bottom > s->h) sr->bottom = s->h;
    if (*dx < 0) { sr->left -= *dx; *dx = 0; }
    if (*dy < 0) { sr->top -= *dy; *dy = 0; }
    if (*dx + sr->right - sr->left > d->w) sr->right = sr->left + d->w - *dx;
    if (*dy + sr->bottom - sr->top > d->h) sr->bottom = sr->top + d->h - *dy;
    return sr->right > sr->left && sr->bottom > sr->top;
}

static void copy_rect(Surface* d, int dx, int dy, Surface* s, RECT sr, int keyed) {
    int bpp = d->bpp / 8, w = sr.right - sr.left;
    uint32_t key = s->ck_src.dwColorSpaceLowValue;
    for (int y = sr.top; y < sr.bottom; y++) {
        uint8_t* dst = d->bits + (size_t)(dy + y - sr.top) * d->pitch + (size_t)dx * bpp;
        const uint8_t* src = s->bits + (size_t)y * s->pitch + (size_t)sr.left * bpp;
        if (!keyed) memmove(dst, src, (size_t)w * bpp);
        else if (bpp == 1) { for (int x = 0; x < w; x++) if (src[x] != key) dst[x] = src[x]; }
        else for (int x = 0; x < w; x++)
            if (((const uint16_t*)src)[x] != key) ((uint16_t*)dst)[x] = ((const uint16_t*)src)[x];
    }
}

static void fill_rect(Surface* d, RECT r, uint32_t c) {
    if (r.left < 0) r.left = 0;
    if (r.top < 0) r.top = 0;
    if (r.right > d->w) r.right = d->w;
    if (r.bottom > d->h) r.bottom = d->h;
    for (int y = r.top; y < r.bottom; y++) {
        uint8_t* row = d->bits + (size_t)y * d->pitch;
        if (d->bpp == 8) memset(row + r.left, (int)c, r.right - r.left);
        else for (int x = r.left; x < r.right; x++) ((uint16_t*)row)[x] = (uint16_t)c;
    }
}

static HRESULT WINAPI s_Blt(IDirectDrawSurface* p, RECT* dr, IDirectDrawSurface* src, RECT* sr, DWORD f, DDBLTFX* fx) {
    Surface* d = S(p), *s = S(src);
    RECT drc = dr ? *dr : (RECT){ 0, 0, d->w, d->h };
    TRACE("Blt %dx%d <- %p flags %08lX\n", d->w, d->h, (void*)s, f);
    if (f & DDBLT_COLORFILL) {
        fill_rect(d, drc, fx ? fx->dwFillColor : 0);
    } else if (s) {
        RECT src_rc = sr ? *sr : (RECT){ 0, 0, s->w, s->h };
        int dw = drc.right - drc.left, dh = drc.bottom - drc.top;
        int sw = src_rc.right - src_rc.left, sh = src_rc.bottom - src_rc.top;
        int keyed = (f & DDBLT_KEYSRC) && s->has_ck_src;
        if (dw == sw && dh == sh) {
            int dx = drc.left, dy = drc.top;
            if (clip(d, s, &src_rc, &dx, &dy)) copy_rect(d, dx, dy, s, src_rc, keyed);
        } else if (dw > 0 && dh > 0 && sw > 0 && sh > 0) {
            /* nearest-neighbour, clipped to both surfaces */
            for (int y = 0; y < dh; y++) {
                int ty = drc.top + y, fy = src_rc.top + y * sh / dh;
                if (ty < 0 || ty >= d->h || fy < 0 || fy >= s->h) continue;
                for (int x = 0; x < dw; x++) {
                    int tx = drc.left + x, fx_ = src_rc.left + x * sw / dw;
                    if (tx < 0 || tx >= d->w || fx_ < 0 || fx_ >= s->w) continue;
                    if (d->bpp == 16) {
                        uint16_t c = ((uint16_t*)(s->bits + (size_t)fy * s->pitch))[fx_];
                        if (!keyed || c != s->ck_src.dwColorSpaceLowValue) ((uint16_t*)(d->bits + (size_t)ty * d->pitch))[tx] = c;
                        continue;
                    }
                    uint8_t c = s->bits[(size_t)fy * s->pitch + fx_];
                    if (!keyed || c != s->ck_src.dwColorSpaceLowValue) d->bits[(size_t)ty * d->pitch + tx] = c;
                }
            }
        }
    } else {
        fprintf(stderr, "[ddraw] Blt flags %08lX with no source: ignored\n", f);
    }
    if (d == g_primary) show_soon();
    return DD_OK;
}
static HRESULT WINAPI s_BltBatch(IDirectDrawSurface* p, DDBLTBATCH* b, DWORD n, DWORD f) { (void)p; (void)b; (void)n; (void)f; UNIMPL("BltBatch"); }
static HRESULT WINAPI s_BltFast(IDirectDrawSurface* p, DWORD x, DWORD y, IDirectDrawSurface* src, RECT* sr, DWORD t) {
    Surface* d = S(p), *s = S(src);
    RECT r = sr ? *sr : (RECT){ 0, 0, s->w, s->h };
    int dx = (int)x, dy = (int)y;
    TRACE("BltFast %dx%d <- %dx%d at %d,%d trans %lX\n", d->w, d->h, s->w, s->h, dx, dy, t);
    if (clip(d, s, &r, &dx, &dy)) copy_rect(d, dx, dy, s, r, (t & DDBLTFAST_SRCCOLORKEY) && s->has_ck_src);
    if (d == g_primary) show_soon();
    return DD_OK;
}
static HRESULT WINAPI s_DeleteAttachedSurface(IDirectDrawSurface* p, DWORD f, IDirectDrawSurface* a) { (void)p; (void)f; (void)a; return DD_OK; }
static HRESULT WINAPI s_EnumAttachedSurfaces(IDirectDrawSurface* p, void* c, LPDDENUMSURFACESCALLBACK cb) { (void)p; (void)c; (void)cb; UNIMPL("EnumAttachedSurfaces"); }
static HRESULT WINAPI s_EnumOverlayZOrders(IDirectDrawSurface* p, DWORD f, void* c, LPDDENUMSURFACESCALLBACK cb) { (void)p; (void)f; (void)c; (void)cb; UNIMPL("EnumOverlayZOrders"); }

/* The front and back buffers trade pixels, as the hardware would trade
 * scan-out addresses. */
static HRESULT WINAPI s_Flip(IDirectDrawSurface* p, IDirectDrawSurface* to, DWORD f) {
    Surface* a = S(p), *b = to ? S(to) : a->back;
    (void)f;
    if (!b) return DDERR_NOTFLIPPABLE;
    uint8_t* bits = a->bits;
    a->bits = b->bits;
    b->bits = bits;
    if (a == g_primary) { uint8_t* px = g_big[0].px; g_big[0] = g_big[1]; g_big[1].px = px; g_big[1].on = 0; }
    if (a == g_primary) { g_late = 0; dd_present(); g_flipped = timeGetTime(); if (g_shot) { shot(g_shot); g_shot = NULL; } }
    pace_frame();
    return DD_OK;
}
static HRESULT WINAPI s_GetAttachedSurface(IDirectDrawSurface* p, DDSCAPS* c, IDirectDrawSurface** o) {
    Surface* s = S(p);
    (void)c;
    if (!s->back) { *o = NULL; return DDERR_NOTFOUND; }
    s_AddRef((IDirectDrawSurface*)s->back);
    *o = (IDirectDrawSurface*)s->back;
    return DD_OK;
}
static HRESULT WINAPI s_GetBltStatus(IDirectDrawSurface* p, DWORD f) { (void)p; (void)f; return DD_OK; }
static HRESULT WINAPI s_GetCaps(IDirectDrawSurface* p, DDSCAPS* c) { c->dwCaps = S(p)->caps; return DD_OK; }
static HRESULT WINAPI s_GetClipper(IDirectDrawSurface* p, IDirectDrawClipper** c) { (void)p; *c = NULL; return DDERR_NOCLIPPERATTACHED; }
static HRESULT WINAPI s_GetColorKey(IDirectDrawSurface* p, DWORD f, DDCOLORKEY* k) {
    if (!(f & DDCKEY_SRCBLT) || !S(p)->has_ck_src) return DDERR_NOCOLORKEY;
    *k = S(p)->ck_src;
    return DD_OK;
}
/* GDI draws in a DIB section with the surface's picture, copied back after. */
static HRESULT WINAPI s_GetDC(IDirectDrawSurface* p, HDC* o) {
    Surface* s = S(p);
    if (s->bpp != 8) UNIMPL("GetDC in 16 bits");
    struct { BITMAPINFOHEADER h; RGBQUAD c[256]; } bi = { { sizeof(BITMAPINFOHEADER), s->w, -s->h, 1, 8, BI_RGB } };
    if (g_dc.s) return DDERR_DCALREADYCREATED;
    Palette* pal = s->pal ? s->pal : g_primary ? g_primary->pal : NULL;
    for (int i = 0; i < 256; i++) {
        bi.c[i].rgbRed = pal ? pal->e[i].peRed : (BYTE)i;
        bi.c[i].rgbGreen = pal ? pal->e[i].peGreen : (BYTE)i;
        bi.c[i].rgbBlue = pal ? pal->e[i].peBlue : (BYTE)i;
    }
    g_dc.dib = CreateDIBSection(NULL, (BITMAPINFO*)&bi, DIB_RGB_COLORS, (void**)&g_dc.bits, NULL, 0);
    if (!g_dc.dib) return DDERR_OUTOFMEMORY;
    memcpy(g_dc.bits, s->bits, (size_t)s->pitch * s->h);
    g_dc.dc = CreateCompatibleDC(NULL);
    SelectObject(g_dc.dc, g_dc.dib);
    g_dc.s = s;
    *o = g_dc.dc;
    return DD_OK;
}
static HRESULT WINAPI s_GetFlipStatus(IDirectDrawSurface* p, DWORD f) { (void)p; (void)f; return DD_OK; }
static HRESULT WINAPI s_GetOverlayPosition(IDirectDrawSurface* p, LONG* x, LONG* y) { (void)p; (void)x; (void)y; UNIMPL("GetOverlayPosition"); }
static HRESULT WINAPI s_GetPalette(IDirectDrawSurface* p, IDirectDrawPalette** o) {
    Surface* s = S(p);
    if (!s->pal) { *o = NULL; return DDERR_NOPALETTEATTACHED; }
    pal_AddRef((IDirectDrawPalette*)s->pal);
    *o = (IDirectDrawPalette*)s->pal;
    return DD_OK;
}
static void pixel_format(int bpp, DDPIXELFORMAT* pf) {
    memset(pf, 0, sizeof *pf);
    pf->dwSize = sizeof *pf;
    pf->dwRGBBitCount = bpp;
    if (bpp == 8) pf->dwFlags = DDPF_RGB | DDPF_PALETTEINDEXED8;
    else {
        pf->dwFlags = DDPF_RGB;
        pf->dwRBitMask = 0xF800; pf->dwGBitMask = 0x07E0; pf->dwBBitMask = 0x001F;
    }
}
static HRESULT WINAPI s_GetPixelFormat(IDirectDrawSurface* p, DDPIXELFORMAT* pf) { pixel_format(S(p)->bpp, pf); return DD_OK; }
static void describe(Surface* s, DDSURFACEDESC* d) {
    memset(d, 0, sizeof *d);
    d->dwSize = sizeof *d;
    d->dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PITCH | DDSD_PIXELFORMAT;
    d->dwWidth = s->w;
    d->dwHeight = s->h;
    d->lPitch = s->pitch;
    d->ddsCaps.dwCaps = s->caps;
    pixel_format(s->bpp, &d->ddpfPixelFormat);
}
static HRESULT WINAPI s_GetSurfaceDesc(IDirectDrawSurface* p, DDSURFACEDESC* d) { describe(S(p), d); return DD_OK; }
static HRESULT WINAPI s_Initialize(IDirectDrawSurface* p, IDirectDraw* dd, DDSURFACEDESC* d) { (void)p; (void)dd; (void)d; return DDERR_ALREADYINITIALIZED; }
static HRESULT WINAPI s_IsLost(IDirectDrawSurface* p) { (void)p; return DD_OK; }
static HRESULT WINAPI s_Lock(IDirectDrawSurface* p, RECT* r, DDSURFACEDESC* d, DWORD f, HANDLE e) {
    Surface* s = S(p);
    (void)f; (void)e;
    describe(s, d);
    d->dwFlags |= DDSD_LPSURFACE;
    d->lpSurface = s->bits + (r ? (size_t)r->top * s->pitch + (size_t)r->left * (s->bpp / 8) : 0);
    return DD_OK;
}
static HRESULT WINAPI s_ReleaseDC(IDirectDrawSurface* p, HDC dc) {
    Surface* s = S(p);
    (void)dc;
    if (g_dc.s != s) return DDERR_NODC;
    GdiFlush();
    memcpy(s->bits, g_dc.bits, (size_t)s->pitch * s->h);
    DeleteDC(g_dc.dc);
    DeleteObject(g_dc.dib);
    g_dc.s = NULL;
    if (s == g_primary) show_soon();
    return DD_OK;
}
static HRESULT WINAPI s_Restore(IDirectDrawSurface* p) { (void)p; return DD_OK; }
static HRESULT WINAPI s_SetClipper(IDirectDrawSurface* p, IDirectDrawClipper* c) { (void)p; (void)c; return DD_OK; }
static HRESULT WINAPI s_SetColorKey(IDirectDrawSurface* p, DWORD f, DDCOLORKEY* k) {
    Surface* s = S(p);
    if (f & DDCKEY_SRCBLT) {
        s->has_ck_src = k != NULL;
        if (k) s->ck_src = *k;
        TRACE("SetColorKey src %lu\n", k ? k->dwColorSpaceLowValue : 0);
        return DD_OK;
    }
    fprintf(stderr, "[ddraw] SetColorKey flags %08lX ignored\n", f);
    return DD_OK;
}
static HRESULT WINAPI s_SetOverlayPosition(IDirectDrawSurface* p, LONG x, LONG y) { (void)p; (void)x; (void)y; UNIMPL("SetOverlayPosition"); }
static HRESULT WINAPI s_SetPalette(IDirectDrawSurface* p, IDirectDrawPalette* pal) {
    Surface* s = S(p);
    if (pal) pal_AddRef(pal);
    if (s->pal) pal_Release((IDirectDrawPalette*)s->pal);
    s->pal = (Palette*)pal;
    if (s == g_primary) show_soon();
    return DD_OK;
}
static HRESULT WINAPI s_Unlock(IDirectDrawSurface* p, void* r) {
    (void)r;
    if (S(p) == g_primary) show_soon();
    return DD_OK;
}
static HRESULT WINAPI s_UpdateOverlay(IDirectDrawSurface* p, RECT* a, IDirectDrawSurface* d, RECT* b, DWORD f, DDOVERLAYFX* fx) { (void)p; (void)a; (void)d; (void)b; (void)f; (void)fx; UNIMPL("UpdateOverlay"); }
static HRESULT WINAPI s_UpdateOverlayDisplay(IDirectDrawSurface* p, DWORD f) { (void)p; (void)f; UNIMPL("UpdateOverlayDisplay"); }
static HRESULT WINAPI s_UpdateOverlayZOrder(IDirectDrawSurface* p, DWORD f, IDirectDrawSurface* r) { (void)p; (void)f; (void)r; UNIMPL("UpdateOverlayZOrder"); }

static IDirectDrawSurfaceVtbl g_surf_vt = {
    s_QueryInterface, s_AddRef, s_Release, s_AddAttachedSurface, s_AddOverlayDirtyRect, s_Blt, s_BltBatch,
    s_BltFast, s_DeleteAttachedSurface, s_EnumAttachedSurfaces, s_EnumOverlayZOrders, s_Flip,
    s_GetAttachedSurface, s_GetBltStatus, s_GetCaps, s_GetClipper, s_GetColorKey, s_GetDC, s_GetFlipStatus,
    s_GetOverlayPosition, s_GetPalette, s_GetPixelFormat, s_GetSurfaceDesc, s_Initialize, s_IsLost, s_Lock,
    s_ReleaseDC, s_Restore, s_SetClipper, s_SetColorKey, s_SetOverlayPosition, s_SetPalette, s_Unlock,
    s_UpdateOverlay, s_UpdateOverlayDisplay, s_UpdateOverlayZOrder,
};

/* ------------------------------------------------------------ IDirectDraw */

static HRESULT WINAPI dd_QueryInterface(IDirectDraw* p, REFIID r, void** o) {
    (void)p;
    fprintf(stderr, "[ddraw] DirectDraw::QueryInterface({%08lX-...}): no\n", r->Data1);
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI dd_AddRef(IDirectDraw* p) { return InterlockedIncrement(&((DDraw*)p)->ref); }
static ULONG WINAPI dd_Release(IDirectDraw* p) {
    LONG n = InterlockedDecrement(&((DDraw*)p)->ref);
    if (!n) free(p);
    return n;
}
static HRESULT WINAPI dd_Compact(IDirectDraw* p) { (void)p; return DD_OK; }
static HRESULT WINAPI dd_CreateClipper(IDirectDraw* p, DWORD f, IDirectDrawClipper** c, IUnknown* u) { (void)p; (void)f; (void)c; (void)u; UNIMPL("CreateClipper"); }
static HRESULT WINAPI dd_CreatePalette(IDirectDraw* p, DWORD f, PALETTEENTRY* e, IDirectDrawPalette** o, IUnknown* u) {
    Palette* pal = (Palette*)bb_alloc(sizeof *pal, 1);
    (void)p; (void)u;
    pal->vt = hs->pal_vt;
    pal->ref = 1;
    if (e) memcpy(pal->e, e, sizeof pal->e);
    TRACE("CreatePalette(%08lX)\n", f);
    *o = (IDirectDrawPalette*)pal;
    return DD_OK;
}
static HRESULT WINAPI dd_CreateSurface(IDirectDraw* p, DDSURFACEDESC* d, IDirectDrawSurface** o, IUnknown* u) {
    DWORD caps = d->dwFlags & DDSD_CAPS ? d->ddsCaps.dwCaps : 0;
    int bpp = d->dwFlags & DDSD_PIXELFORMAT ? (int)d->ddpfPixelFormat.dwRGBBitCount : g_mode_bpp;
    Surface* s;
    (void)p; (void)u;
    if (caps & DDSCAPS_PRIMARYSURFACE) {
        s = surf_new(g_mode_w, g_mode_h, g_mode_bpp, caps | DDSCAPS_VISIBLE | DDSCAPS_FRONTBUFFER);
        if (d->dwFlags & DDSD_BACKBUFFERCOUNT && d->dwBackBufferCount)
            s->back = surf_new(g_mode_w, g_mode_h, g_mode_bpp, DDSCAPS_BACKBUFFER | DDSCAPS_FLIP | DDSCAPS_VIDEOMEMORY);
        g_primary = s;
    } else {
        s = surf_new((int)d->dwWidth, (int)d->dwHeight, bpp, caps ? caps : DDSCAPS_OFFSCREENPLAIN);
    }
    TRACE("CreateSurface(caps %08lX, %dx%dx%d%s) -> %p\n", caps, s ? s->w : 0, s ? s->h : 0,
            s ? s->bpp : 0, s && s->back ? ", 1 back buffer" : "", (void*)s);
    if (!s) return DDERR_OUTOFMEMORY;
    if (d->dwFlags & DDSD_CKSRCBLT) { s->ck_src = d->ddckCKSrcBlt; s->has_ck_src = 1; }
    *o = (IDirectDrawSurface*)s;
    return DD_OK;
}
static HRESULT WINAPI dd_DuplicateSurface(IDirectDraw* p, IDirectDrawSurface* s, IDirectDrawSurface** o) { (void)p; (void)s; (void)o; UNIMPL("DuplicateSurface"); }
static HRESULT WINAPI dd_EnumDisplayModes(IDirectDraw* p, DWORD f, DDSURFACEDESC* d, void* c, LPDDENUMMODESCALLBACK cb) {
    DDSURFACEDESC m;
    (void)p; (void)f; (void)d;
    memset(&m, 0, sizeof m);
    m.dwSize = sizeof m;
    m.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PITCH | DDSD_PIXELFORMAT;
    m.dwWidth = m.lPitch = 640;
    m.dwHeight = 480;
    pixel_format(8, &m.ddpfPixelFormat);
    cb(&m, c);
    return DD_OK;
}
static HRESULT WINAPI dd_EnumSurfaces(IDirectDraw* p, DWORD f, DDSURFACEDESC* d, void* c, LPDDENUMSURFACESCALLBACK cb) { (void)p; (void)f; (void)d; (void)c; (void)cb; UNIMPL("EnumSurfaces"); }
static HRESULT WINAPI dd_FlipToGDISurface(IDirectDraw* p) { (void)p; return DD_OK; }
static HRESULT WINAPI dd_GetCaps(IDirectDraw* p, DDCAPS* drv, DDCAPS* hel) {
    (void)p;
    /* A card from 1997 that can do what the game asks: blits, colour keys,
     * a palette, flipping. */
    DDCAPS* c[2] = { drv, hel };
    for (int i = 0; i < 2; i++) {
        if (!c[i]) continue;
        DWORD size = c[i]->dwSize ? c[i]->dwSize : sizeof(DDCAPS);
        memset(c[i], 0, size);
        c[i]->dwSize = size;
        c[i]->dwCaps = DDCAPS_BLT | DDCAPS_BLTCOLORFILL | DDCAPS_COLORKEY | DDCAPS_PALETTE | DDCAPS_BLTSTRETCH;
        c[i]->dwCKeyCaps = DDCKEYCAPS_SRCBLT;
        c[i]->dwPalCaps = DDPCAPS_8BIT;
        c[i]->dwVidMemTotal = c[i]->dwVidMemFree = 8u << 20;
        c[i]->ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_BACKBUFFER | DDSCAPS_OFFSCREENPLAIN |
                               DDSCAPS_PALETTE | DDSCAPS_VIDEOMEMORY | DDSCAPS_SYSTEMMEMORY;
    }
    return DD_OK;
}
static HRESULT WINAPI dd_GetDisplayMode(IDirectDraw* p, DDSURFACEDESC* d) {
    (void)p;
    memset(d, 0, sizeof *d);
    d->dwSize = sizeof *d;
    d->dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PITCH | DDSD_PIXELFORMAT;
    d->dwWidth = g_mode_w;
    d->dwHeight = g_mode_h;
    d->lPitch = g_mode_w * g_mode_bpp / 8;
    pixel_format(g_mode_bpp, &d->ddpfPixelFormat);
    return DD_OK;
}
static HRESULT WINAPI dd_GetFourCCCodes(IDirectDraw* p, DWORD* n, DWORD* c) { (void)p; (void)c; *n = 0; return DD_OK; }
static HRESULT WINAPI dd_GetGDISurface(IDirectDraw* p, IDirectDrawSurface** o) { (void)p; (void)o; UNIMPL("GetGDISurface"); }
static HRESULT WINAPI dd_GetMonitorFrequency(IDirectDraw* p, DWORD* f) { (void)p; *f = 60; return DD_OK; }
static HRESULT WINAPI dd_GetScanLine(IDirectDraw* p, DWORD* l) { (void)p; *l = 0; return DD_OK; }
static HRESULT WINAPI dd_GetVerticalBlankStatus(IDirectDraw* p, BOOL* b) { (void)p; *b = TRUE; return DD_OK; }
static HRESULT WINAPI dd_Initialize(IDirectDraw* p, GUID* g) { (void)p; (void)g; return DDERR_ALREADYINITIALIZED; }
static HRESULT WINAPI dd_RestoreDisplayMode(IDirectDraw* p) { (void)p; return DD_OK; }
static HRESULT WINAPI dd_SetCooperativeLevel(IDirectDraw* p, HWND w, DWORD f) {
    (void)p;
    TRACE("SetCooperativeLevel(%p, %08lX)\n", (void*)w, f);
    return DD_OK;
}
static HRESULT WINAPI dd_SetDisplayMode(IDirectDraw* p, DWORD w, DWORD h, DWORD bpp) {
    (void)p;
    TRACE("SetDisplayMode(%lux%lux%lu)\n", w, h, bpp);
    if ((bpp != 8 && bpp != 16) || w > 2048 || h > 1536) return DDERR_INVALIDMODE;
    /* The videos (16 bits) are 640 wide; the game's screen has room for the
     * widest map, and dd_view says how much of it is in use. */
    g_mode_w = bpp == 8 ? WIDEST : 640; g_mode_h = (int)h; g_mode_bpp = (int)bpp;
    MEM32(G_WIDTH) = 640;
    bb_extra = bb_up = 0;
    return DD_OK;
}
/* Paces the game at 60 Hz, as the vertical blank it waits for did. */
static HRESULT WINAPI dd_WaitForVerticalBlank(IDirectDraw* p, DWORD f, HANDLE e) {
    static DWORD next;
    (void)p; (void)f; (void)e;
    DWORD now = timeGetTime();
    dd_late();
    double t = pace_ms();
    if ((LONG)(next - now) > 0 && next - now < 17) Sleep(next - now);
    pace_add(PACE_WAIT, t);
    next = (now > next ? now : next) + 16;
    return DD_OK;
}

static IDirectDrawVtbl g_dd_vt = {
    dd_QueryInterface, dd_AddRef, dd_Release, dd_Compact, dd_CreateClipper, dd_CreatePalette, dd_CreateSurface,
    dd_DuplicateSurface, dd_EnumDisplayModes, dd_EnumSurfaces, dd_FlipToGDISurface, dd_GetCaps, dd_GetDisplayMode,
    dd_GetFourCCCodes, dd_GetGDISurface, dd_GetMonitorFrequency, dd_GetScanLine, dd_GetVerticalBlankStatus,
    dd_Initialize, dd_RestoreDisplayMode, dd_SetCooperativeLevel, dd_SetDisplayMode, dd_WaitForVerticalBlank,
};


void dd_refresh(void) {
    g_big[0].on = g_big[1].on = 0; g_redraw = 1;
    memcpy(hs->dd_vt, &g_dd_vt, sizeof g_dd_vt);
    memcpy(hs->surf_vt, &g_surf_vt, sizeof g_surf_vt);
    memcpy(hs->pal_vt, &g_pal_vt, sizeof g_pal_vt);
}

void shim_DirectDrawCreate(void) {
    DDraw* dd = (DDraw*)bb_alloc(sizeof *dd, 1);
    dd_refresh();
    dd->vt = hs->dd_vt;
    dd->ref = 1;
    MEM32(ARG(1)) = VA(dd);
    RET(DD_OK, 3);
}
