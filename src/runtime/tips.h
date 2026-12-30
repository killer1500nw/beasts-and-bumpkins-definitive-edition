/* ---- the objective and the advice, in a mission of the story (part of ddraw.c) ----
 * The objective hangs under the season: what to do, how hard it is, and how far
 * it has come (goals.c). A click on its head folds it away. The advice is a
 * window with a map of its own, and alone the world stands still behind it.
 * Both are made of what the game has: the bar's stone, and the leather of the
 * page about a villager, with its own things on it left out. */
enum { LINE_FONT = 0x5CF3F0, LINE_UP = 11, TITLE_FONT = 0x63F0D0, GOAL_W = 250, GOAL_HEAD = 27, GOAL_Y = SEASON_H + 2, GOAL_STEP = 14, RIM = 8 };
#define TITLE_SIZE 0.72
static struct { int x, y, w, h; } g_goal;

/* As many words to a line as there is room for. */
static int broken(uint32_t font, char* all, int room, char** line, int most) {
    int n = 0;
    for (char* p = all; n < most;) {
        while (*p == ' ') p++;
        if (!*p) break;
        char* cut = NULL;
        line[n++] = p;
        for (char* q = p;; q++) if (*q == ' ' || !*q) {
            char c = *q;
            *q = 0;
            int w = text_w(font, p);
            *q = c;
            if (w > room && cut) break;
            cut = q;
            if (!c) break;
        }
        p = cut + (*cut != 0);
        *cut = 0;
    }
    return n;
}
static void fill(int x0, int y0, int x1, int y1, uint8_t c) {
    Surface* s = g_draw.s;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)MEM32(G_WIDTH)) x1 = (int)MEM32(G_WIDTH);
    if (y1 > s->h) y1 = s->h;
    for (int y = y0; y < y1 && x1 > x0; y++) memset(s->bits + y * s->pitch + x0, c, (size_t)(x1 - x0));
}
enum { HIDE_W = 640, HIDE_H = 451 };
static const uint8_t* hide(void) {                          /* the page from its line 29 on, bare */
    static uint8_t page[HIDE_W * 480], bare[HIDE_W * HIDE_H];
    static uint32_t since, of;
    uint32_t pic = build_page();
    if (since == g_turn && of == pic) return bare;
    since = g_turn; of = pic;
    memset(page, nearest(44, 20, 6), sizeof page);
    if (pic) {
        Surface *s = g_draw.s, was = *s;
        uint32_t gw = MEM32(G_WIDTH), clip[4];
        memcpy(clip, PTR(G_CLIP), 16);
        s->bits = page; s->w = s->pitch = HIDE_W; s->h = 480;
        MEM32(G_WIDTH) = HIDE_W; MEM32(G_CLIP) = MEM32(G_CLIP + 4) = 0; MEM32(G_CLIP + 8) = HIDE_W; MEM32(G_CLIP + 12) = 480;
        picture(pic, 0, 0, 0);
        s->bits = was.bits; s->w = was.w; s->h = was.h; s->pitch = was.pitch;
        MEM32(G_WIDTH) = gw; memcpy(PTR(G_CLIP), clip, 16);
    }
    for (int y = 0; y < HIDE_H; y++) for (int x = 0; x < HIDE_W; x++) {
        enum { X = 206, Y = 66, W = 126, H = 250 };          /* a piece with nothing on it, there and back */
        int fx = x, fy = y + 29, u = x % (2 * W), v = y % (2 * H);
        if (x >= 14 && x < HIDE_W - 14 && y >= 30 && y < HIDE_H - 22) fx = X + (u < W ? u : 2 * W - 1 - u), fy = Y + (v < H ? v : 2 * H - 1 - v);
        else if (x >= HIDE_W - 14 && fy > 320 && fy < 350) fy -= 40;      /* the end of a bracket */
        bare[y * HIDE_W + x] = page[fy * HIDE_W + fx];
    }
    return bare;
}
/* Carved stone around a box, its corners cut, as around the small map; inside it, if asked, leather. */
static void carved(int x, int y, int w, int h, int rim, int leather) {
    Surface* s = g_draw.s;
    const uint8_t* q = leather ? hide() : NULL;
    uint8_t dark = nearest(24, 22, 32), light = nearest(176, 174, 198), low = nearest(66, 64, 82);
    for (int v = 0; v < h; v++) for (int u = 0; u < w; u++) {
        int r = w - 1 - u, b = h - 1 - v, e = min(min(u, r), min(v, b)), corner = min(u, r) + min(v, b) - rim / 2;
        if (corner < e) e = corner;
        if (e < 0 || x + u < 0 || x + u >= s->w || y + v < 0 || y + v >= s->h) continue;
        uint8_t* to = s->bits + (y + v) * s->pitch + x + u;
        if (e >= rim) { if (q) *to = q[(60 + v % 300) * HIDE_W + 40 + u]; continue; }
        if (e == 0 || e == rim - 1) *to = dark;
        else if (e == 1) *to = u + v < r + b && (u < r || v < b) && (u <= rim || v <= rim) && u != r - 0 && r != 1 && b != 1 ? light : low;
        else if (rim > 4 && e == rim - 2) *to = v == rim - 2 || u == rim - 2 ? low : light;
        else *to = g_bar[(8 + (y + v) % 24) * BAR_W + 393 + (x + u) % 62];
    }
}
/* The game's small letters, white: their own color is one of the season's, dark blue in summer. */
static void white_text(const char* t, int x, int y) {
    enum { W = 640, H = 24, BASE = 16 };
    static uint8_t a[W * H], b[W * H];
    Surface *s = g_draw.s, was = *s;
    uint32_t gw = MEM32(G_WIDTH), clip[4];
    int many[256] = { 0 }, most = 0;
    memcpy(clip, PTR(G_CLIP), 16);
    s->w = s->pitch = W; s->h = H;
    MEM32(G_WIDTH) = W; MEM32(G_CLIP) = MEM32(G_CLIP + 4) = 0; MEM32(G_CLIP + 8) = W; MEM32(G_CLIP + 12) = H;
    memset(a, 1, sizeof a); memset(b, 2, sizeof b);
    s->bits = a; text(LINE_FONT, t, 0, BASE, 0);
    s->bits = b; text(LINE_FONT, t, 0, BASE, 0);
    s->bits = was.bits; s->w = was.w; s->h = was.h; s->pitch = was.pitch;
    MEM32(G_WIDTH) = gw; memcpy(PTR(G_CLIP), clip, 16);
    for (int i = 0; i < W * H; i++) if (a[i] == b[i] && ++many[a[i]] > many[most]) most = a[i];
    uint8_t white = nearest(255, 250, 235), dark = nearest(12, 8, 6);
    for (int v = 0; v < H; v++) for (int u = 0; u < W; u++) {
        int i = v * W + u, tx = x + u, ty = y - BASE + v;
        if (a[i] == b[i] && tx >= 0 && tx < s->w && ty >= 0 && ty < s->h) s->bits[ty * s->pitch + tx] = a[i] == most ? white : dark;
    }
}
/* The game's title letters, smaller, for as much room as there is. Made once for each text and season. */
static void small_title(const char* t, int x, int y, int room) {
    enum { W = 640, H = 34, BASE = 22, TO_H = 34 };
    static uint8_t a[W * H], b[W * H], is[W * TO_H], on[W * TO_H];
    static char of[64];
    static uint32_t since;
    static int w, h;
    Surface* s = g_draw.s;
    if (since != g_turn || strcmp(of, t)) {
        Surface was = *s;
        uint32_t gw = MEM32(G_WIDTH), clip[4];
        double k = room / (double)(text_w(TITLE_FONT, t) + 2);
        if (k > TITLE_SIZE) k = TITLE_SIZE;
        since = g_turn; snprintf(of, sizeof of, "%s", t);
        memcpy(clip, PTR(G_CLIP), 16);
        s->w = s->pitch = W; s->h = H;
        MEM32(G_WIDTH) = W; MEM32(G_CLIP) = MEM32(G_CLIP + 4) = 0; MEM32(G_CLIP + 8) = W; MEM32(G_CLIP + 12) = H;
        memset(a, 1, sizeof a); memset(b, 2, sizeof b);
        s->bits = a; text(TITLE_FONT, t, 0, BASE, 0);
        s->bits = b; text(TITLE_FONT, t, 0, BASE, 0);
        s->bits = was.bits; s->w = was.w; s->h = was.h; s->pitch = was.pitch;
        MEM32(G_WIDTH) = gw; memcpy(PTR(G_CLIP), clip, 16);
        w = (int)(W * k); h = (int)(H * k);
        for (int v = 0; v < h; v++) for (int u = 0; u < w; u++) {
            double c[3] = { 0 }, there = 0, all = 0;
            for (int q = (int)(v / k); q < H && q < (v + 1) / k; q++) for (int p = (int)(u / k); p < W && p < (u + 1) / k; p++) {
                double part = (min(p + 1.0, (u + 1) / k) - max((double)p, u / k)) * (min(q + 1.0, (v + 1) / k) - max((double)q, v / k));
                int i = q * W + p;
                all += part;
                if (a[i] != b[i]) continue;
                there += part;
                for (int j = 0; j < 3; j++) c[j] += part * (g_lut[a[i]] >> (16 - 8 * j) & 255);
            }
            int i = v * W + u;
            on[i] = all > 0 && there > 0.2 * all;
            if (on[i]) is[i] = nearest((int)((c[0] + (all - there) * 44) / all), (int)((c[1] + (all - there) * 20) / all), (int)((c[2] + (all - there) * 6) / all));     /* its edges go into the leather */
        }
    }
    int up = h * BASE / H;
    for (int v = 0; v < h; v++) for (int u = 0; u < w; u++) {
        int tx = x + u, ty = y - up + v;
        if (on[v * W + u] && tx >= 0 && tx < s->w && ty >= 0 && ty < s->h) s->bits[ty * s->pitch + tx] = is[v * W + u];
    }
}
static void thousands(char* to, int n) {
    if (n < 0) *to++ = '-', n = -n;
    if (n >= 1000000) sprintf(to, "%d,%03d,%03d", n / 1000000, n / 1000 % 1000, n % 1000);
    else if (n >= 1000) sprintf(to, "%d,%03d", n / 1000, n % 1000);
    else sprintf(to, "%d", n);
}
static void tick(int x, int y, int ok, uint8_t good, uint8_t bad, uint8_t none) {      /* 9 by 9: a tick, a cross, an empty box */
    static const uint16_t pic[3][9] = { { 0x1FF, 0x101, 0x101, 0x101, 0x101, 0x101, 0x101, 0x101, 0x1FF }, { 0x001, 0x003, 0x006, 0x10C, 0x198, 0x0F0, 0x060, 0, 0 }, { 0x183, 0x1C7, 0x0EE, 0x07C, 0x038, 0x07C, 0x0EE, 0x1C7, 0x183 } };
    Surface* s = g_draw.s;
    int k = ok > 0 ? 1 : ok < 0 ? 2 : 0;
    for (int v = 0; v < 9; v++) for (int u = 0; u < 9; u++)
        if (pic[k][v] >> (8 - u) & 1 && x + u < s->w && y + v < s->h) s->bits[(y + v) * s->pitch + x + u] = k == 1 ? good : k ? bad : none;
}
static int goals_shown(void) { return bb_up && goals_mission() && map_view() && !MEM32(0x48443C) && !g_page.on && !g_tips.on; }

static void goals_draw(void) {
    g_goal.w = 0;
    if (!goals_shown() || !g_draw.on) return;
    Goal g[GOALS];
    int n = 0, lines = 0, W = (int)MEM32(G_WIDTH), wheel = MEM8(0x6B0858 + 0x20) != 0;
    char all[256], head[48], t[80], *line[5];
    const Advice* a = goals_advice(goals_mission());
    snprintf(all, sizeof all, "%s", goals_now(g, &n));
    lines = g_opt.goals ? broken(LINE_FONT, all, GOAL_W - 2 * RIM - 10, line, 5) : 0;
    int h = GOAL_HEAD + RIM + (g_opt.goals ? 1 + lines * GOAL_STEP + (n ? 6 : 0) + n * GOAL_STEP + 3 : -1), x = W - GOAL_W, y = GOAL_Y;
    if (wheel && y + h > 30 + wheel_down()) x -= 144;             /* the spells have that corner */
    under_keep(2, x, y, x + GOAL_W, y + h);
    colors_now();
    uint8_t rim = nearest(12, 8, 6), gold = nearest(226, 150, 40), good = nearest(10, 230, 10), bad = nearest(220, 30, 20), none = nearest(150, 146, 168), back = nearest(4, 60, 4), amber = nearest(240, 160, 30);
    carved(x, y, GOAL_W, h, RIM, 1);
    snprintf(head, sizeof head, "Mission %d Objectives (%s)", goals_mission(), a->hard);
    small_title(head, x + RIM + 5, y + 21, GOAL_W - 2 * RIM - 24);
    for (int v = 0; v < 5; v++) for (int u = -v; u <= v; u++) {      /* the arrow: folds or unfolds */
        int b = g_opt.goals ? v : 4 - v;
        g_draw.s->bits[(y + 14 + b) * g_draw.s->pitch + x + GOAL_W - RIM - 10 + u] = gold;
    }
    g_goal.x = x; g_goal.y = y; g_goal.w = GOAL_W; g_goal.h = h;
    if (!g_opt.goals) return;
    int at = y + GOAL_HEAD, in = x + RIM + 5, out = x + GOAL_W - RIM - 5;
    for (int i = 0; i < lines; i++, at += GOAL_STEP) white_text(line[i], in, at + LINE_UP);
    if (n) { fill(in, at + 3, out, at + 4, gold); at += 6; }
    for (int i = 0; i < n; i++, at += GOAL_STEP) {
        const Goal* q = &g[i];
        char p[24], r[24];
        *t = 0;
        if (q->kind == GOAL_COUNT) { thousands(p, q->now); thousands(r, q->need); snprintf(t, sizeof t, "%s / %s", p, r); }
        else if (q->kind == GOAL_VILLAGE) strcpy(t, q->ok ? "destroyed" : "");      /* how many are left is for the player to find out */
        else if (q->kind == GOAL_TIME) snprintf(t, sizeof t, "%d:%02d", q->now / 60, q->now % 60);
        else if (q->kind == GOAL_LIFE && q->ok < 0) strcpy(t, "lost");
        if (q->kind == GOAL_TIME) fill(in + 2, at + 4, in + 7, at + 9, q->now < 60 ? bad : amber);
        else if (q->kind != GOAL_LIFE || q->ok < 0) tick(in, at + 2, q->ok, good, bad, none);
        white_text(q->name, in + 14, at + LINE_UP);
        if (*t) white_text(t, out - text_w(LINE_FONT, t), at + LINE_UP);
        else if (q->kind == GOAL_LIFE && q->need > 0) {
            enum { LIFE = 62 };
            int bx = out - LIFE, full = (LIFE - 2) * q->now / q->need;
            if (full < 1) full = 1;
            fill(bx, at + 2, bx + LIFE, at + 11, rim); fill(bx + 1, at + 3, bx + LIFE - 1, at + 10, back);
            fill(bx + 1, at + 3, bx + 1 + full, at + 10, q->now * 2 > q->need ? good : q->now * 4 > q->need ? amber : bad);
        }
    }
}

/* ---- the advice ---- */
enum { TIPS_W2 = HIDE_W, TIPS_Y = LOW_H + 3, TIP_MAP_W = 240, TIP_MAP_H = 150 };
static void tips_hold(int on) {                             /* the game's own count of who wants it to stand still */
    if (on && !g_tips.held && !net_on) { MEM8(0x4843DC)++; g_tips.held = 1; }
    else if (!on && g_tips.held) { if (MEM8(0x4843DC)) MEM8(0x4843DC)--; g_tips.held = 0; }
}
void dd_tips(int on) {
    if (on < 0) on = !g_tips.on;
    if (on && !(bb_up && goals_mission() && !MEM32(0x48443C))) return;
    if (on && g_page.on) dd_page(0);
    g_tips.on = on;
    tips_hold(on);
}
/* The part of the land that matters: the places and home. Right on it is x - y, down x + y. */
static void tips_map(int x0, int y0, const Advice* a) {
    static uint8_t map[TIP_MAP_W * TIP_MAP_H];
    static uint32_t since;
    static int of, hx, hy;
    static double zoom, u0, v0;                             /* pixels to a square; the middle */
    Surface* s = g_draw.s;
    int snow = MEM32(0x484768) == 3 ? 0x100 : 0, now = goals_mission() * 8 + (int)MEM32(0x484768), many = 0;
    uint8_t white = nearest(255, 250, 235), edge = nearest(10, 6, 4), red = nearest(190, 30, 24), home = nearest(40, 80, 200);
    if (since != g_turn || of != now) {                      /* seen or not: this is advice */
        const uint8_t* cells = (const uint8_t*)PTR(0x559B60);
        since = g_turn; of = now;
        hx = hy = 0;
        for (uint32_t o = MEM32(0x554F98), i = 0; o && i < 5000; o = MEM32(o + 4), i++) {      /* the flag, or whoever there is */
            if (MEM8(o + 0xF7) || (MEM8(o + 0xD4) != 98 && (hx || MEM8(o + 0xD4) != 103))) continue;
            hx = MEM8(o + 0xD8); hy = MEM8(o + 0xD9);
            if (MEM8(o + 0xD4) == 98) break;
        }
        int lo[2] = { hx - hy, hx + hy }, hi[2] = { hx - hy, hx + hy };
        for (int i = 0; i < 9 && a->spot[i].name; i++) {
            int q[2] = { a->spot[i].x - a->spot[i].y, a->spot[i].x + a->spot[i].y };
            for (int k = 0; k < 2; k++) { if (q[k] < lo[k]) lo[k] = q[k]; if (q[k] > hi[k]) hi[k] = q[k]; }
        }
        double w = TIP_MAP_W / (double)(hi[0] - lo[0] + 44), h = 2.0 * TIP_MAP_H / (hi[1] - lo[1] + 60);
        zoom = w < h ? w : h;
        if (zoom > 1.6) zoom = 1.6;
        u0 = (lo[0] + hi[0]) / 2.0; v0 = (lo[1] + hi[1]) / 2.0;
        for (int y = 0; y < TIP_MAP_H; y++) for (int x = 0; x < TIP_MAP_W; x++) {
            int n = 0, r = 0, g = 0, b = 0;
            for (int i = 0; i < 4; i++) {
                double u = u0 + (x + (i & 1) * 0.5 - TIP_MAP_W / 2) / zoom, v = v0 + (y + (i >> 1) * 0.5 - TIP_MAP_H / 2) * 2 / zoom;
                int px = (int)((u + v) / 2), py = (int)((v - u) / 2);
                if (px < 1 || py < 1 || px > 190 || py > 190) continue;
                const uint8_t* c = cells + (py * 192 + px) * 12;
                uint8_t k = (uint8_t)((c[1] ? 0xC4 : MEM8(0x559250 + 4 * (c[0] + snow) + (i & 3))) + 1);
                n++; r += g_lut[k] >> 16 & 255; g += g_lut[k] >> 8 & 255; b += g_lut[k] & 255;
            }
            map[y * TIP_MAP_W + x] = n ? nearest(r / n, g / n, b / n) : edge;
        }
    }
    for (int y = 0; y < TIP_MAP_H; y++) memcpy(s->bits + (y0 + y) * s->pitch + x0, map + y * TIP_MAP_W, TIP_MAP_W);
    carved(x0 - 4, y0 - 4, TIP_MAP_W + 8, TIP_MAP_H + 8, 4, 0);
    int px[10], py[10];
    for (int k = 0; k < 10; k++) {                           /* home first, so that the numbers make way for it */
        const Spot* t = &a->spot[k - 1];
        if (k && !t->name) break;
        int x = k ? t->x : hx, y = k ? t->y : hy, tries = 0;
        px[k] = x0 + TIP_MAP_W / 2 + (int)((x - y - u0) * zoom); py[k] = y0 + TIP_MAP_H / 2 + (int)((x + y - v0) * zoom / 2);
        for (int i = 0; i < k && tries < 40; i++) if (abs(px[i] - px[k]) < 11 && abs(py[i] - py[k]) < 11) {      /* side by side then */
            px[k] += px[k] >= px[i] ? 2 : -2;
            i = -1; tries++;
        }
        many = k + 1;
    }
    fill(px[0] - 4, py[0] - 4, px[0] + 5, py[0] + 5, white); fill(px[0] - 3, py[0] - 3, px[0] + 4, py[0] + 4, home);
    for (int i = 1; i < many; i++) {
        char t[4];
        for (int v = -6; v <= 6; v++) for (int u = -6; u <= 6; u++) {
            int d = u * u + v * v;
            if (d <= 38) s->bits[(py[i] + v) * s->pitch + px[i] + u] = d > 27 ? white : red;
        }
        sprintf(t, "%d", i);
        small_text(s->bits + (py[i] - 3) * s->pitch + px[i] - 2, s->pitch, t, 1, white);
    }
}
static void tips_draw(void) {
    enum { SIDE = 268, STEP = 14 };
    static uint32_t was[4], left;
    const Advice* a = goals_advice(goals_mission());
    if (g_tips.on && (!a || !bb_up || MEM32(0x48443C))) dd_tips(0);
    if (!g_tips.on) { tips_hold(0); again(was, &left, NULL); return; }
    if (!g_draw.on) return;
    static int high, of;
    int W = (int)MEM32(G_WIDTH), low = (int)MEM32(PANEL + 16) - 3, x = (W - TIPS_W2) / 2, y = TIPS_Y, m = goals_mission();
    if (of != m) of = m, high = low - y;
    int h = high < low - y ? high : low - y;
    colors_now();
    uint8_t gold = nearest(226, 150, 40), white = nearest(255, 250, 235);
    const uint8_t* q = hide();
    for (int v = 0; v < h; v++) {                            /* its upper edge, and at the end its lower one */
        int from = v < h - 22 ? v : HIDE_H - (h - v);
        if (y + v < g_draw.s->h) memcpy(g_draw.s->bits + (y + v) * g_draw.s->pitch + x, q + from * HIDE_W, HIDE_W);
    }
    char t[400], *part[8];
    snprintf(t, sizeof t, "Tips for mission %d (%s)", m, a->hard);
    text(TITLE_FONT, t, x + 22, y + 27, 0);
    white_text("These are only recommendations that might help. There are other ways.", x + 24, y + 45);
    fill(x + 22, y + 52, x + TIPS_W2 - 22, y + 54, gold);
    tips_map(x + 24, y + 65, a);
    int at = y + 65 + TIP_MAP_H + 6, by = y + 60;
    uint8_t red = nearest(190, 30, 24);
    int spots = 0;
    while (spots < 9 && a->spot[spots].name) spots++;
    for (int i = 0; i <= spots; i++) {                       /* what the numbers are, down the one column and the other */
        int half = spots / 2 + 1, cx = x + 22 + i / half * (SIDE / 2 - 6), cy = at + i % half * 16;
        Surface* s = g_draw.s;
        if (!i) fill(cx + 2, cy + 10, cx + 9, cy + 17, nearest(40, 80, 200));
        else {
            fill(cx, cy + 7, cx + 11, cy + 20, red);
            sprintf(t, "%d", i);
            if (cy + 20 < low) small_text(s->bits + (cy + 10) * s->pitch + cx + 3, s->pitch, t, 1, white);
        }
        if (cy + 20 < low) white_text(i ? a->spot[i - 1].name : "You", cx + 16, cy + 17);
    }
    for (int i = 0; i < 8 && a->tip[i]; i++) {
        snprintf(t, sizeof t, "%s", a->tip[i]);
        int n = broken(LINE_FONT, t, TIPS_W2 - SIDE - 46, part, 8);
        fill(x + SIDE + 14, by + 5, x + SIDE + 18, by + 9, gold);
        for (int k = 0; k < n; k++, by += STEP) if (by + 13 < low) white_text(part[k], x + SIDE + 24, by + LINE_UP);
        by += 5;
    }
    int need = max(by - y + 20, at - y + (spots / 2 + 1) * 16 + 22);
    if (need != high) high = need;
    uint32_t now[4] = { (uint32_t)x, (uint32_t)y, (uint32_t)(x + TIPS_W2), (uint32_t)low };
    again(was, &left, now);
}
/* 1 on the objective, 2 on the advice */
static int goals_over(int x, int y) {
    if (g_tips.on && y >= LOW_H) return 2;
    return goals_shown() && g_goal.w && x >= g_goal.x && x < g_goal.x + g_goal.w && y >= g_goal.y && y < g_goal.y + g_goal.h;
}
static int goals_click(int x, int y) {
    int what = goals_over(x, y);
    if (what == 2) dd_tips(0);
    else if (what && y < g_goal.y + GOAL_HEAD) opt_goals(!g_opt.goals);
    return what;
}
