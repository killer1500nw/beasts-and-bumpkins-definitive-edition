/* ---- the title's room, as wide as the screen (part of ddraw.c) ----
 * The game's menus are 640x480, before a picture of a tower room. What lies
 * beyond its edges is made here of the picture itself: the torch, the wall and
 * the round window, cut through by its edges, are completed by their other
 * halves, the desk and the floor go on, and it gets darker further out. The
 * pointer may go there too: it is drawn on a layer of its own over all of it. */
#include "lettering.h"
enum { SIDE = (WIDEST - 640) / 2 };
static struct { int drawn, shown; uint8_t over[2][WIDEST * 480]; int now; } g_room;      /* this frame has a menu; the one on the screen has */
static uint8_t g_room_page[SW * SH];
static uint32_t g_side[2][480 * SIDE + 1], *g_from_px;    /* where each pixel's sources begin; those, their share of 256 in the low byte */
static uint32_t g_side_px[2][480 * SIDE];
int dd_side(void) { return g_room.shown && g_primary && g_primary->bpp == 8 ? (g_opt.width - 640) / 2 : 0; }

static float ease(float a, float b, float v) { v = (v - a) / (b - a); v = v < 0 ? 0 : v > 1 ? 1 : v; return v * v * (3 - 2 * v); }
/* What goes d pixels beyond the left or the right edge, in row y: up to four places of the picture, each over the ones before. */
typedef struct { float x, y, part; } From;
static int from_where(int right, float d, float y, From* f) {
    if (right) {
        float c = 640 - 29 * ease(55, 118, y);                /* the window's middle */
        f[0] = (From){ 640 - d, y, 1 };
        f[1] = (From){ 2 * c - (639 + d), y, ease(0, 10, d) };
        f[2] = (From){ 639 - d * 0.22f, y, ease(352, 374, y) * ease(0, 10, d) };
        return 3;
    }
    f[0] = (From){ d - 1, y, 1 };
    f[1] = (From){ (d - 1) * 0.8f, y < 104 ? y + ease(0, 6, d) * 7 * (1 - ease(92, 104, y)) : y, (1 - ease(22, 28, d)) * (1 - ease(110, 125, y)) };      /* the flames, not the same twice */
    f[2] = (From){ d < 24 ? 46 - d * 0.9f : d, y - 72, ease(150, 160, y) * (1 - ease(212, 222, y)) * ease(0, 5, d) * (1 - ease(84, 92, d)) };           /* bare wall, no second quill */
    f[3] = (From){ 8 + d * 0.06f < 20 ? 8 + d * 0.06f : 20, y + d * 0.1f, ease(206, 216, y) * (1 - ease(268, 280, y)) * ease(0, 4, d) * (1 - ease(150, 160, d)) };
    return 4;
}
static void sides_plan(void) {
    size_t n = 0, room = 4000000;
    if (g_from_px || !(g_from_px = (uint32_t*)(malloc)(room * 4))) return;
    for (int r = 0; r < 2; r++) {
        for (int y = 0; y < 480; y++) for (int e = 0; e < SIDE; e++) {
            From f[4];
            float d = (float)e + 1, left = 1 - 0.45f * ease(0, 110, d) - 0.35f * ease(90, 240, d);
            g_side[r][y * SIDE + e] = (uint32_t)n;
            for (int k = from_where(r, d, (float)y, f); k-- && left > 0.004f; ) {
                float x = f[k].x < 0 ? 0 : f[k].x > 639 ? 639 : f[k].x, v = f[k].y < 0 ? 0 : f[k].y > 479 ? 479 : f[k].y, part = left * f[k].part;
                int a = (int)x, b = (int)v;
                float s = x - a, t = v - b, dim = !r && k == 2 ? 1 - 0.62f * ease(150, 225, (float)y) : 1;
                left -= part;
                for (int q = 0; q < 4; q++) {
                    int w = (int)(256 * part * dim * (q & 1 ? s : 1 - s) * (q & 2 ? t : 1 - t) + 0.5f);
                    if (w > 255) w = 255;
                    if (w > 0 && n < room) g_from_px[n++] = (uint32_t)(((b + (q >> 1) < 480 ? b + (q >> 1) : 479) * 640 + (a + (q & 1) < 640 ? a + (q & 1) : 639)) << 8 | w);
                }
            }
        }
        g_side[r][480 * SIDE] = (uint32_t)n;
    }
}
static void sides_ready(const uint32_t* lut) {
    static uint32_t was[256];
    static uint8_t had[SW * SH];
    static int any;
    if (any && !memcmp(was, lut, sizeof was) && !memcmp(had, g_room_page, sizeof had)) return;
    memcpy(was, lut, sizeof was); memcpy(had, g_room_page, sizeof had);
    sides_plan();
    if (!g_from_px) return;
    any = 1;
    for (int r = 0; r < 2; r++) for (int i = 0; i < 480 * SIDE; i++) {
        uint32_t rb = 0, g = 0;
        for (uint32_t k = g_side[r][i]; k < g_side[r][i + 1]; k++) {
            uint32_t c = lut[g_room_page[g_from_px[k] >> 8]], w = g_from_px[k] & 255;
            rb += (c & 0xFF00FF) * w; g += (c >> 8 & 255) * w;
        }
        g_side_px[r][i] = (rb >> 8 & 0xFF00FF) | (g & 0xFF00);
    }
}
/* The whole screen: the menu in the middle, the room beside it, the pointer over both. */
static uint32_t* room_all(const Surface* s, const uint32_t* lut, int w) {
    static uint32_t out[WIDEST * 480];
    int e = (w - 640) / 2;
    const uint8_t* over = g_room.over[!g_room.now];
    sides_ready(lut);
    for (int y = 0; y < 480; y++) {
        uint32_t* o = out + y * w;
        const uint8_t *p = over + y * WIDEST + SIDE - e, *b = s->bits + y * s->pitch;
        for (int x = 0; x < e; x++) { o[x] = g_side_px[0][y * SIDE + e - 1 - x]; o[e + 640 + x] = g_side_px[1][y * SIDE + x]; }
        for (int x = 0; x < 640; x++) o[e + x] = lut[b[x]];
        for (int x = 0; x < w; x++) if (p[x] != KEY) o[x] = lut[p[x]];
    }
    return out;
}
/* Something the game draws, on a picture of our own. */
static void elsewhere(uint8_t* to, int w, recomp_func_t fn, uint32_t ecx, int n, const uint32_t* a) {
    Surface* s = g_draw.s;
    s->bits = to; s->w = s->pitch = w; s->h = SH;
    MEM32(G_WIDTH) = (uint32_t)w; MEM32(G_CLIP) = MEM32(G_CLIP + 4) = 0; MEM32(G_CLIP + 8) = (uint32_t)w; MEM32(G_CLIP + 12) = SH;
    guest(fn, ecx, n, a);
}
void bb_menu_pointer(void) {
    uint32_t a[3] = { (uint32_t)((int16_t)ARG(0) + SIDE), ARG(1), ARG(2) }, page[4] = { 0, 0, 255, 1 };
    if (!MEM32(0x5CA308) || g_opt.width <= 640 || !MEM32(0x5C77B8) || !draw_begin()) { sub_004193F0(); return; }
    uint8_t* over = g_room.over[g_room.now];
    elsewhere(g_room_page, SW, sub_0042FD90, MEM32(0x5C77B8), 4, page);
    memset(over, KEY, sizeof g_room.over[0]);
    elsewhere(over, WIDEST, sub_004193F0, 0x6B0830, 3, a);
    draw_end();
    g_room.drawn = 1;
    RET(0, 3);
}
static void room_flip(void) { g_room.shown = g_room.drawn; g_room.drawn = 0; g_room.now ^= 1; }

/* DEFINITIVE EDITION, under the logo and behind the menu's lines; not where a long page needs the room. */
void bb_title_logo(void) {
    enum { TOP = 139 };
    uint32_t menu = 0x5CA308;
    Surface* s = g_primary ? g_primary->back : NULL;
    sub_0042FD90();
    if (!s || s->bpp != 8 || (int)MEM32(menu + 0x12) < TOP + 6) return;
    colors_now();
    int x0 = 317 - LETTERS_W / 2;
    for (int pass = 0; pass < 2; pass++) for (int y = 0; y < LETTERS_H; y++) for (int x = 0; x < LETTERS_W; x++) {
        char c = k_letters[y][x];
        int k = c <= '9' ? c - '0' : c - 'a' + 10;
        if (!k) continue;
        uint8_t* p = s->bits + (TOP + y + 2 * !pass) * s->pitch + x0 + x + 2 * !pass;
        int r = (int)(g_lut[*p] >> 16 & 255), g = (int)(g_lut[*p] >> 8 & 255), b = (int)(g_lut[*p] & 255);
        int to[3] = { 255, 226 - 24 * y / LETTERS_H, 128 - 52 * y / LETTERS_H }, all = 15;
        if (!pass) { to[0] = 20; to[1] = 14; to[2] = 4; all = 19; }
        *p = nearest(r + (to[0] - r) * k / all, g + (to[1] - g) * k / all, b + (to[2] - b) * k / all);
    }
}
