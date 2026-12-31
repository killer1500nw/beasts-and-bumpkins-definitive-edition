/* ---- the touch controls (part of ddraw.c; touch.c has what they do) ----
 * In the lower right, over the face: nearer, further and the menu, the pad that
 * moves the view, and nine buttons. Where the objectives or the spells' wheel
 * need the place, smaller, or left of those. */
enum { TB_W = 42, TB_GAP = 2, TOUCH_W = 3 * TB_W + 2 * TB_GAP };
static int tb_h, tp_h;                    /* a button, the pad: smaller under a long list of objectives */
#define TOUCH_H (4 * (tb_h + TB_GAP) + tp_h)
static const struct { uint8_t what; const char* name; } k_touch[] = {
    { T_OUT, "-" }, { T_IN, "+" }, { T_MENU, "Menu" }, { T_ARMY, "Army" }, { T_ATTACK, "Attack" }, { T_FREE, "Let go" },
    { T_MAN, "Man" }, { T_HOME, "Home" }, { T_PAUSE, "Pause" }, { T_SPEED, "Speed" }, { T_INFO, "Info" }, { T_DELETE, "Delete" } };
static int touch_box(int* x, int* y) {
    int w = (int)MEM32(G_WIDTH);
    if (!g_opt.touch || !bb_up || !map_view() || page_on() || g_tips.on || !MEM32(0x4844A8)) return 0;
    int base = 374 - (panel_right() > w - 134 - 3 * JOB ? SMALL_H : 0), top = goals_shown() && g_goal.w ? g_goal.y + g_goal.h + 2 : 0;
    *x = w - TOUCH_W - 3;
    if (MEM8(0x6B0858 + 0x20)) *x = w - 146 - TOUCH_W;
    tb_h = 28; tp_h = 96;
    if (base - TOUCH_H < top) { tb_h = 24; tp_h = 80; }
    if (base - TOUCH_H < top) { tb_h = 28; tp_h = 96; *x = g_goal.x - TOUCH_W - 4; }
    *y = base - TOUCH_H;
    return 1;
}
static void touch_place(int i, int x, int y, int* bx, int* by) {
    *bx = x + i % 3 * (TB_W + TB_GAP); *by = y + i / 3 * (tb_h + TB_GAP) + (i > 2 ? tp_h + TB_GAP : 0);
}
/* Which it is; T_NONE between them, T_NOWHERE without any. cx, cy: the pad's middle. */
int dd_touch_at(int px, int py, int* cx, int* cy) {
    int x, y, bx, by;
    if (!touch_box(&x, &y)) return T_NOWHERE;
    *cx = x + TOUCH_W / 2; *cy = y + tb_h + TB_GAP + tp_h / 2;
    if (px < x || py < y || px >= x + TOUCH_W || py >= y + TOUCH_H) return T_OUTSIDE;
    if (abs(py - *cy) <= tp_h / 2) return T_PAD;
    for (int i = 0; i < 12; i++) { touch_place(i, x, y, &bx, &by); if (px >= bx && px < bx + TB_W && py >= by && py < by + tb_h) return k_touch[i].what; }
    return T_NONE;
}
static void touch_draw(void) {
    static uint32_t was[4], left;
    int x, y, bx, by;
    if (!g_draw.on || !touch_box(&x, &y)) { again(was, &left, NULL); return; }
    Surface* s = g_draw.s;
    colors_now();
    uint8_t face = nearest(74, 78, 98), low = nearest(48, 50, 66), light = nearest(150, 150, 172), dark = nearest(22, 24, 34), gold = nearest(250, 190, 60), dim = nearest(170, 168, 180);
    for (int i = 0; i < 12; i++) {
        int down = touch_pressed() == k_touch[i].what || (k_touch[i].what == T_ATTACK && touch_attack);
        touch_place(i, x, y, &bx, &by);
        fill(bx, by, bx + TB_W, by + tb_h, dark);
        fill(bx, by, bx + TB_W - 1, by + tb_h - 1, down ? gold : light);
        fill(bx + 1, by + 1, bx + TB_W - 1, by + tb_h - 1, down ? low : face);
        if (i < 2) { fill(bx + 14, by + tb_h / 2 - 2, bx + 28, by + tb_h / 2 + 2, gold); if (i) fill(bx + 19, by + tb_h / 2 - 7, bx + 23, by + tb_h / 2 + 7, gold); }
        else white_text(k_touch[i].name, bx + (TB_W - text_w(LINE_FONT, k_touch[i].name)) / 2, by + tb_h / 2 + 5);
    }
    int cx = x + TOUCH_W / 2, cy = y + tb_h + TB_GAP + tp_h / 2, r = tp_h / 2 - 2, ways = touch_pad();
    for (int v = -r; v <= r; v++) for (int u = -r; u <= r; u++) {
        int d = u * u + v * v;
        if (d > r * r) continue;
        s->bits[(cy + v) * s->pitch + cx + u] = d > (r - 2) * (r - 2) ? u + v < 0 ? light : dark : d < 15 * 15 ? face : low;
    }
    for (int k = 0; k < 4; k++) {             /* up, left, down, right */
        uint8_t c = ways >> k & 1 ? gold : dim;
        for (int v = 0; v < 11; v++) for (int u = -v; u <= v; u++) {
            int far_ = -r + 6 + v, side = u, ax = k == 0 || k == 2 ? side : k == 1 ? far_ : -far_, ay = k == 1 || k == 3 ? side : k == 0 ? far_ : -far_;
            s->bits[(cy + ay) * s->pitch + cx + ax] = c;
        }
    }
    int kx = ((ways >> 3 & 1) - (ways >> 1 & 1)) * 12, ky = ((ways >> 2 & 1) - (ways & 1)) * 12;
    for (int v = -11; v <= 11; v++) for (int u = -11; u <= 11; u++) if (u * u + v * v <= 121) s->bits[(cy + ky + v) * s->pitch + cx + kx + u] = u * u + v * v > 81 ? u + v < 0 ? light : dark : ways ? gold : dim;
    uint32_t now[4] = { (uint32_t)x, (uint32_t)y, (uint32_t)x + TOUCH_W, (uint32_t)y + TOUCH_H };
    again(was, &left, now);
}
