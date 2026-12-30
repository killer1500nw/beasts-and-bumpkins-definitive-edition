/* ---- the page before a battle, drawn (part of ddraw.c) ----
 * Of what the game has: the stone and the leather of its page about the
 * village (stats.mfb), and the look of its form for the laws (punish.mfb):
 * stone cut into fields, a gold line around it, gold arrows. The title has the
 * map's colors, so its pictures can be used there. setup.h says what is where. */
enum { SW = 640, SH = 480 };
static uint8_t g_rock[SW * SH], g_hide[SW * SH], g_light[256], g_dark[256], g_deep[256];
static uint32_t g_rock_since;
/* The whole screen of a bare piece of a picture: rows of it, each begun somewhere else and mirrored
 * at its end, faded into the next one; first the piece's light and dark places are evened out. */
static void tiles(const uint8_t* page, int px, int py, int pw, int ph, int fade, uint8_t* out) {
    static float a[640 * 200][3], even[640 * 200][3];
    float sum[3] = { 0 };
    for (int i = 0; i < pw * ph; i++) for (int j = 0; j < 3; j++) sum[j] += a[i][j] = (float)(g_lut[page[(py + i / pw) * SW + px + i % pw]] >> (16 - 8 * j) & 255);
    for (int x = 0; x < pw; x++) {                            /* the mean around each column */
        float m[3] = { 0 };
        int n = 0;
        for (int u = max(0, x - 16); u <= min(pw - 1, x + 16); u++) for (int v = 0; v < ph; v += 2, n++) for (int j = 0; j < 3; j++) m[j] += a[v * pw + u][j];
        for (int v = 0; v < ph; v++) for (int j = 0; j < 3; j++) even[v * pw + x][j] = a[v * pw + x][j] - 0.85f * (m[j] / n - sum[j] / (pw * ph));
    }
    int step = ph - fade;
    for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++) {
        int row = y / step, v = y % step;
        float c[3] = { 0 };
        for (int k = 0; k < 2; k++) {                          /* this row, and at its top the end of the one before */
            int r = row - k, q = v + k * step, u = (x + (r + 7) * 1237 % 1999) % (2 * pw);
            float part = v >= fade ? (float)!k : k ? 1 - (v + 0.5f) / fade : (v + 0.5f) / fade;
            if (part <= 0 || q >= ph) continue;
            const float* p = even[q * pw + (u < pw ? u : 2 * pw - 1 - u)];
            for (int j = 0; j < 3; j++) c[j] += part * p[j];
        }
        for (int j = 0; j < 3; j++) c[j] = c[j] < 0 ? 0 : c[j] > 255 ? 255 : c[j];
        out[y * SW + x] = nearest((int)c[0], (int)c[1], (int)c[2]);
    }
}
static void rock_ready(void) {
    static uint8_t page[SW * SH];
    if (g_rock_since == g_turn) return;
    g_rock_since = g_turn;
    for (int i = 0; i < 256; i++) {
        int r = (int)(g_lut[i] >> 16 & 255), g = (int)(g_lut[i] >> 8 & 255), b = (int)(g_lut[i] & 255);
        g_light[i] = nearest(min(255, r + 60), min(255, g + 60), min(255, b + 64));
        g_dark[i] = nearest(r * 9 / 20, g * 9 / 20, b * 10 / 20);
        g_deep[i] = nearest(r * 15 / 20, g * 15 / 20, b * 15 / 20);
    }
    memset(page, nearest(72, 72, 92), sizeof page);
    uint32_t pic = build_pic("stats.mfb");
    if (pic) {
        Surface *s = g_draw.s, was = *s;
        uint32_t gw = MEM32(G_WIDTH), clip[4];
        memcpy(clip, PTR(G_CLIP), 16);
        s->bits = page; s->w = s->pitch = SW; s->h = SH;
        MEM32(G_WIDTH) = SW; MEM32(G_CLIP) = MEM32(G_CLIP + 4) = 0; MEM32(G_CLIP + 8) = SW; MEM32(G_CLIP + 12) = SH;
        picture(pic, 0, 0, 0);
        s->bits = was.bits; s->w = was.w; s->h = was.h; s->pitch = was.pitch;
        MEM32(G_WIDTH) = gw; memcpy(PTR(G_CLIP), clip, 16);
    }
    tiles(page, 196, 396, 416, 22, 5, g_rock);
    tiles(page, 236, 57, 330, 62, 16, g_hide);
}
/* A piece of stone or leather: raised (1), sunk (-1) or flat, its edges lit from above. */
static void slab(int x, int y, int w, int h, const uint8_t* of, const uint8_t* shade, int up, int edge) {
    Surface* s = g_draw.s;
    for (int v = 0; v < h; v++) for (int u = 0; u < w; u++) {
        int tx = x + u, ty = y + v, l = u, r = w - 1 - u, t = v, b = h - 1 - v;
        if (tx < 0 || ty < 0 || tx >= SW || ty >= SH || tx >= s->w || ty >= s->h) continue;
        uint8_t c = of[ty * SW + tx];
        int near_ = min(min(l, r), min(t, b));
        if (up && near_ < edge) c = (t == near_ || r == near_) == (up > 0) ? g_light[c] : g_dark[c];
        else if (shade) c = shade[c];
        s->bits[ty * s->pitch + tx] = c;
    }
}
static void ring(int x, int y, int w, int h, uint8_t c) { fill(x, y, x + w, y + 1, c); fill(x, y + h - 1, x + w, y + h, c); fill(x, y, x + 1, y + h, c); fill(x + w - 1, y, x + w, y + h, c); }
static void arrow_down(int x, int y, int on) {
    uint8_t a = on ? nearest(255, 200, 60) : nearest(110, 110, 130), b = on ? nearest(240, 130, 10) : nearest(90, 90, 110);
    for (int v = 0; v < 5; v++) fill(x + v, y + v, x + 9 - v, y + v + 1, v < 2 ? a : b);
}
static void title_mid(const char* t, int x, int w, int y) { text(TITLE_FONT, t, x + (w - text_w(TITLE_FONT, t)) / 2, y, 0); }
static void land_picture(int x0, int y0) {
    Surface* s = g_draw.s;
    const uint32_t* pic = ui_picture();
    if (pic) for (int y = 0; y < PICTURE_H; y++) for (int x = 0; x < PICTURE_W; x++) { uint32_t c = pic[y * PICTURE_W + x]; if (c) s->bits[(y0 + y) * s->pitch + x0 + x] = nearest((int)(c >> 16 & 255), (int)(c >> 8 & 255), (int)(c & 255)); }
}
void bb_menu_draw(void) {
    int n;
    if (!setup_on() || !draw_begin()) { sub_0041E700(); return; }
    uint32_t none = 0;
    const Wid* q = setup_wids(&n);
        colors_now(); rock_ready();
    uint8_t gold = nearest(255, 180, 30), rust = nearest(200, 110, 10), black = nearest(12, 10, 14);
    for (; n--; q++) {
        int x = q->x, y = q->y, w = q->w, h = q->h;
        switch (q->kind) {
        case W_PANEL: slab(x, y, w, h, g_rock, NULL, 1, 3); ring(5, 5, SW - 10, SH - 10, gold); ring(6, 6, SW - 12, SH - 12, rust); break;
        case W_TITLE: slab(x, y, w, h, g_rock, g_deep, -1, 2); title_mid(q->t, x, w, y + h - 9); break;
        case W_LEATHER: slab(x, y, w, h, g_rock, NULL, 1, 2); slab(x + 4, y + 4, w - 8, h - 8, g_hide, NULL, -1, 1); break;
        case W_SUNK: slab(x, y, w, h, g_rock, g_deep, -1, 2); break;
        case W_FIELD:
            slab(x, y, w, h, g_rock, q->on ? g_deep : NULL, -1, 2);
            if (q->on) { slab(x + w - 18, y + 2, 16, h - 4, g_rock, NULL, 1, 1); arrow_down(x + w - 15, y + h / 2 - 2, 1); }
            if (q->hot || q->lit) ring(x, y, w, h, gold);
            white_text(q->t, x + 7, y + 15);
            break;
        case W_BUTTON:
            slab(x, y, w, h, g_rock, q->on ? NULL : g_deep, 1, 2);
            if (q->hot) ring(x, y, w, h, gold);
            if (q->on) title_mid(q->t, x, w, y + h / 2 + 7); else white_text(q->t, x + (w - text_w(LINE_FONT, q->t)) / 2, y + h / 2 + 5);
            break;
        case W_TAB:
            slab(x, y, w, h, g_rock, q->lit ? g_deep : NULL, q->lit ? -1 : 1, 2);
            if (q->hot) ring(x, y, w, h, gold);
            title_mid(q->t, x, w, y + h / 2 + 7);
            break;
        case W_GEM: {
            uint8_t c = q->on ? nearest((int)(k_village[q->lit] >> 16 & 255), (int)(k_village[q->lit] >> 8 & 255), (int)(k_village[q->lit] & 255)) : nearest(60, 60, 74);
            slab(x, y, w, h, g_rock, g_deep, -1, 1);
            for (int v = 0; v < 12; v++) for (int u = 0; u < 12; u++) { int d = (2 * u - 11) * (2 * u - 11) + (2 * v - 11) * (2 * v - 11); if (d < 140) fill(x + 3 + u, y + 3 + v, x + 4 + u, y + 4 + v, d > 90 ? black : u + v < 9 && u + v > 5 ? g_light[c] : c); }
            break; }
        case W_PICTURE: land_picture(x, y); break;
        case W_GOLD: text(TITLE_FONT, q->t, x, y + 14, 0); break;
        case W_TEXT: white_text(q->t, x, y + LINE_UP); break;
        case W_RIGHT: white_text(q->t, x - text_w(LINE_FONT, q->t), y + LINE_UP); break;
        case W_LIST: slab(x, y, w, h, g_hide, NULL, 1, 2); ring(x, y, w, h, gold); break;
        case W_ITEM: if (q->hot) slab(x, y, w, h, g_rock, NULL, 1, 1); if (q->lit) fill(x + 3, y + 7, x + 7, y + 11, gold); white_text(q->t, x + 11, y + 14); break;
        }
    }
    draw_end();
    guest(sub_00420A60, 0x6AF100, 1, &none);                  /* no stars around a line */
    g_esp += 4;
}
