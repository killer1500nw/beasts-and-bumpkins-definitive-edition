/*
 * Beasts & Bumpkins - touch controls, for a screen under the fingers.
 *
 * On the map one finger taps to choose or to give an order, stays a moment to
 * choose only, and drags a frame around people; two fingers go nearer and
 * further. Everything else is on the right, under the thumb: a pad that moves
 * the view and the buttons a keyboard has (ddraw.c draws them, touch.h). A mouse
 * works on those too, and is what a finger is on all other screens.
 *
 * The game looks at what is under its pointer once a turn, so a press comes a
 * few frames after the pointer was put there.
 */
#include "bb.h"
#include "recomp_funcs.h"
#include <math.h>
#include <stdlib.h>

enum { NOBODY, ON_PAD, ON_BUTTON, ON_LAND, AS_MOUSE, PINCHING, SPENT };
static struct { int id, role, x, y, x0, y0, what, drag; DWORD since; } g_f[2];
static struct { long due; int kind, a, b; } g_q[32];     /* what is still to be sent */
enum { Q_POINT, Q_LEFT, Q_RIGHT, Q_KEY, Q_TAP };
static int g_n, g_pad;                    /* the pad's ways held: up, left, down, right */
static double g_apart;
int touch_attack;                         /* the next tap is an attack */
int touch_pad(void) { return g_pad; }
int touch_pressed(void) { for (int i = 0; i < 2; i++) if (g_f[i].role == ON_BUTTON) return g_f[i].what; return -1; }

static long later(int turns) {            /* never before what is already waiting */
    long at = dd_frames() + turns;
    return g_n && g_q[g_n - 1].due >= at ? g_q[g_n - 1].due + 1 : at;
}
static void put(int turns, int kind, int a, int b) {
    if (g_n == 32) return;
    long due = later(turns);
    g_q[g_n].due = due; g_q[g_n].kind = kind; g_q[g_n].a = a; g_q[g_n].b = b; g_n++;
}
static void key(int vk) { put(0, Q_KEY, vk, 1); put(3, Q_KEY, vk, 0); }
static void click(int right) { put(0, right ? Q_RIGHT : Q_LEFT, 1, 0); put(2, right ? Q_RIGHT : Q_LEFT, 0, 0); }
static void attack(int on) {
    if (touch_attack == on) return;
    touch_attack = on;
    put(0, Q_KEY, VK_CONTROL, on);
}
static void pad(int ways) {
    static const uint32_t flag[4] = { 0x484520, 0x484528, 0x484524, 0x48452C };
    for (int i = 0; i < 4; i++) if ((ways ^ g_pad) >> i & 1) MEM32(flag[i]) = (uint32_t)(ways >> i & 1);
    g_pad = ways;
}
static void pad_at(int x, int y) {
    int ways = 0;
    double d = sqrt((double)x * x + (double)y * y);
    if (d > 7) ways = (y < -0.38 * d) | (x < -0.38 * d) << 1 | (y > 0.38 * d) << 2 | (x > 0.38 * d) << 3;
    pad(ways);
}
static void press(int what) {
    switch (what) {
    case T_OUT: ui_pinch(1, dd_view_w() / 2, 240); break;
    case T_IN: ui_pinch(-1, dd_view_w() / 2, 240); break;
    case T_MENU: key(VK_ESCAPE); break;
    case T_ARMY: put(0, Q_KEY, VK_CONTROL, 1); key('A'); if (!touch_attack) put(1, Q_KEY, VK_CONTROL, 0); break;
    case T_ATTACK: attack(!touch_attack); break;
    case T_FREE: attack(0); ui_free(); break;
    case T_MAN: key('M'); break;
    case T_HOME: key('V'); break;
    case T_PAUSE: key('P'); break;
    case T_SPEED: key('G'); break;
    case T_INFO: key('I'); break;
    case T_DELETE: key(VK_DELETE); break;
    }
}

int touch_on(void) { return g_opt.touch; }
/* x, y: on the picture. what: 0 put down, 1 moved, 2 taken off. */
void touch_finger(int id, int what, int x, int y) {
    int i = 0, map = wasd_ok(), cx, cy, hit;
    if (what) { while (i < 2 && !(g_f[i].role && g_f[i].id == id)) i++; if (i == 2) return; }
    else { while (i < 2 && g_f[i].role) i++; if (i == 2) return; }
    int o = !i;
    if (!what) {
        g_f[i].id = id; g_f[i].x = g_f[i].x0 = x; g_f[i].y = g_f[i].y0 = y; g_f[i].drag = 0; g_f[i].since = GetTickCount();
        hit = map ? dd_touch_at(x, y, &cx, &cy) : -1;
        if (hit == T_PAD) { g_f[i].role = ON_PAD; pad_at(x - cx, y - cy); return; }
        if (hit >= 0) { g_f[i].role = hit == T_NONE ? SPENT : ON_BUTTON; g_f[i].what = hit; return; }
        if (g_f[o].role == ON_LAND || g_f[o].role == PINCHING) {
            if (g_f[o].drag) put(0, Q_LEFT, 0, 0);
            g_f[i].role = g_f[o].role = PINCHING;
            g_apart = hypot(x - g_f[o].x, y - g_f[o].y);
            return;
        }
        if (g_f[o].role == AS_MOUSE) { g_f[i].role = SPENT; return; }
        put(0, Q_POINT, x, y);
        if (map && !dd_over(x, y)) { g_f[i].role = ON_LAND; return; }
        g_f[i].role = AS_MOUSE;
        put(2, Q_LEFT, 1, 0);
        return;
    }
    int role = g_f[i].role;
    g_f[i].x = x; g_f[i].y = y;
    if (what == 1) {
        if (role == ON_PAD && dd_touch_at(x, y, &cx, &cy) != T_NOWHERE) pad_at(x - cx, y - cy);
        if (role == AS_MOUSE || (role == ON_LAND && g_f[i].drag)) {
            if (g_n && g_q[g_n - 1].kind == Q_POINT) g_q[g_n - 1].a = x, g_q[g_n - 1].b = y; else put(0, Q_POINT, x, y);
        }
        else if (role == ON_LAND && abs(x - g_f[i].x0) + abs(y - g_f[i].y0) > 12) {
            g_f[i].drag = 1;
            put(1, Q_LEFT, 1, 0); put(2, Q_POINT, x, y);
        }
        else if (role == PINCHING && g_f[o].role == PINCHING) {
            double d = hypot(x - g_f[o].x, y - g_f[o].y);
            if (g_apart < 20) g_apart = d > 20 ? d : 20;
            if (d < 20) d = 20;
            while (d > g_apart * 1.18) { ui_pinch(-1, (x + g_f[o].x) / 2, (y + g_f[o].y) / 2); g_apart *= 1.18; }
            while (d < g_apart / 1.18) { ui_pinch(1, (x + g_f[o].x) / 2, (y + g_f[o].y) / 2); g_apart /= 1.18; }
        }
        return;
    }
    g_f[i].role = NOBODY;
    if (role == ON_PAD) pad(0);
    else if (role == ON_BUTTON) { if (map && dd_touch_at(x, y, &cx, &cy) == g_f[i].what) press(g_f[i].what); }
    else if (role == AS_MOUSE || (role == ON_LAND && g_f[i].drag)) put(1, Q_LEFT, 0, 0);
    else if (role == ON_LAND) put(2, Q_TAP, GetTickCount() - g_f[i].since > 450, 0);
    else if (role == PINCHING) g_f[o].role = g_f[o].role == PINCHING ? SPENT : g_f[o].role;
}
/* A message with a finger's or a mouse's place: 1, it is not for the game. */
int touch_mouse(const MSG* m, int x, int y) {
    enum { MOUSE = -1 };
    int cx, cy, held = (g_f[0].role && g_f[0].id == MOUSE) || (g_f[1].role && g_f[1].id == MOUSE);
    if (m->message == WM_LBUTTONDOWN || m->message == WM_LBUTTONDBLCLK || m->message == WM_RBUTTONDOWN) {
        if (held || !g_opt.touch || !wasd_ok() || dd_touch_at(x, y, &cx, &cy) < 0) return 0;
        if (m->message != WM_RBUTTONDOWN) touch_finger(MOUSE, 0, x, y);
        return 1;
    }
    if (!held) return 0;
    if (m->message == WM_MOUSEMOVE) touch_finger(MOUSE, 1, x, y);
    else if (m->message == WM_LBUTTONUP) { touch_finger(MOUSE, 2, x, y); return 1; }
    return 0;
}
/* Once a turn: what is due now. */
void touch_tick(void) {
    if (g_pad && !wasd_ok()) pad(0);
    if (touch_attack && (!g_opt.touch || !wasd_ok())) attack(0);
    while (g_n && dd_frames() >= g_q[0].due) {
        int kind = g_q[0].kind, a = g_q[0].a, b = g_q[0].b;
        g_n--;
        for (int i = 0; i < g_n; i++) g_q[i] = g_q[i + 1];
        if (kind == Q_POINT) host_point(a, b);
        else if (kind == Q_KEY) host_key(a, b);
        else if (kind == Q_TAP) { click(!a && !touch_attack && ui_tap_orders()); if (touch_attack) attack(0); }
        else host_button(kind == Q_RIGHT, a);
    }
}
