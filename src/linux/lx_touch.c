/* A Steam Deck's right touchpad as the mouse: a finger moves the pointer, and
 * pressing the pad is the left button.
 *
 * Steam shows a game a controller without touchpads; what they do is up to the
 * layout the player chose, and in most it is not the mouse. So the Deck's own
 * reports are read, beside Steam (/dev/hidraw, which its user may open). Where
 * the layout does make a mouse of the pad, that one is used and this keeps still.
 * The report's bytes are as in Linux's drivers/hid/hid-steam.c. */
#include "lx.h"
#include <SDL.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { FDS = 4, REPORT = 64, DECK_STATE = 9 };
static int g_fd[FDS], g_fds;
static int g_down, g_touched, g_stick;         /* our button; a finger on it; the right stick itself is in use */
static int g_steam, g_foreign, g_asleep;       /* Steam moves the mouse; its moves in this touch; Steam's menu may be up: no presses */
static double g_lifted, g_look, g_travel;
static struct { int x, y; } g_ours[32];        /* where we have put the pointer: those moves are not Steam's */
static unsigned g_our;

/* Without Steam the kernel makes the controller work, and stops as soon as somebody reads it here. */
static int steam_runs(void) {
    char p[512];
    const char* home = getenv("HOME");
    int pid = 0;
    snprintf(p, sizeof p, "%s/.steam/steam.pid", home ? home : "");
    FILE* f = fopen(p, "r");
    if (f) { if (fscanf(f, "%d", &pid) != 1) pid = 0; fclose(f); }
    return pid > 1 && !kill(pid, 0);
}
static void find(void) {
    const char* test = getenv("BUMPKINS_TOUCH");                /* the tests' own reports */
    if (test) { if ((g_fd[0] = open(test, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) >= 0) g_fds = 1; return; }
    if (!steam_runs()) return;
    DIR* d = opendir("/sys/class/hidraw");
    if (!d) return;
    for (struct dirent* e; (e = readdir(d)) != NULL && g_fds < FDS; ) {
        char p[600], line[256];
        int deck = 0;
        if (e->d_name[0] == '.') continue;
        snprintf(p, sizeof p, "/sys/class/hidraw/%.200s/device/uevent", e->d_name);
        FILE* f = fopen(p, "r");
        while (f && fgets(line, sizeof line, f)) if (!strncmp(line, "HID_ID=", 7) && strstr(line, "28DE:00001205")) deck = 1;
        if (f) fclose(f);
        if (!deck) continue;
        snprintf(p, sizeof p, "/dev/%.200s", e->d_name);
        int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd >= 0) g_fd[g_fds++] = fd;
        else fprintf(stderr, "[touchpad] %s: %s\n", p, strerror(errno));
    }
    closedir(d);
    if (g_fds) fprintf(stderr, "[touchpad] the Steam Deck's own\n");
}
void lx_touch_close(void) {
    while (g_fds) close(g_fd[--g_fds]);
    g_down = g_touched = g_steam = g_asleep = 0; g_look = 0;
}
void lx_touch_put(int x, int y) { g_ours[g_our % 32].x = x; g_ours[g_our++ % 32].y = y; }
/* A real mouse event: Steam's, if a finger is on the pad and it is not from a move of our own. */
void lx_touch_seen(int x, int y, int button) {
    if (!g_touched) return;
    if (!button) for (int i = 0; i < 32; i++) if (abs(g_ours[i].x - x) < 2 && abs(g_ours[i].y - y) < 2) return;
    if (button || ++g_foreign >= 3) { if (!g_steam) fprintf(stderr, "[touchpad] Steam has it as the mouse\n"); g_steam = 1; }
}
/* Steam gives the game input again: its menu is gone. */
void lx_touch_awake(void) { g_asleep = 0; }
/* Many layouts make the right stick of this pad too, which would scroll the map. */
int lx_touch_not_stick(void) { return g_fds && !g_stick && (g_touched || lx_ms() - g_lifted < 600); }

static int s16(const uint8_t* p) { return (int16_t)(p[0] | p[1] << 8); }
/* What has come since the last look. dx, dy: how far to move, in parts of the pad's width. Gives the button's changes: 1 down, 2 up. */
int lx_touch(double* dx, double* dy) {
    static int x, y, fresh, still, was_menu;
    static double px, py;
    uint8_t r[REPORT];
    int press = g_down;
    *dx = *dy = 0;
    if (!g_fds) {
        double t = lx_ms();
        if (g_look && t < g_look) return 0;
        g_look = t + 5000;
        find();
    }
    for (int i = 0; i < g_fds; i++) for (int n = 0; n < 500; n++) {
        ssize_t got = read(g_fd[i], r, sizeof r);
        if (got < 0 && errno != EAGAIN && errno != EINTR) { lx_touch_close(); return press ? 2 : 0; }      /* gone, as after sleep */
        if (got <= 0) break;
        if (got < 60 || r[0] != 1 || r[1] || r[2] != DECK_STATE) continue;
        int touch = r[10] >> 4 & 1, click = r[10] >> 2 & 1, menu = (r[9] >> 5 & 1) | (r[14] >> 2 & 1), nx = s16(r + 20), ny = s16(r + 22);
        g_stick = abs(s16(r + 52)) > 5000 || abs(s16(r + 54)) > 5000;
        if (menu && !was_menu) g_asleep = !g_asleep;
        was_menu = menu;
        if (touch && !g_touched) { fresh = 1; g_foreign = 0; g_travel = 0; }
        if (!touch && g_touched) { g_lifted = lx_ms(); if (g_steam && !g_foreign && g_travel > 0.1) g_steam = 0; }
        g_touched = touch;
        if (touch) {
            if (fresh) { x = nx; y = ny; px = py = 0; fresh = 0; still = 1; }
            if (click && !press) { still = 1; px = py = 0; }          /* the thumb rolls as it presses: that is no move */
            px += (nx - x) / 65536.0; py += (y - ny) / 65536.0;
            x = nx; y = ny;
            double far = sqrt(px * px + py * py);
            if (still && far > (click ? 0.03 : 0.004)) { still = 0; px = py = 0; }
            else if (!still) { *dx += px; *dy += py; g_travel += far; px = py = 0; }
        }
        press = touch && click && !g_asleep && !g_steam;
    }
    if (g_steam) { *dx = *dy = 0; press = 0; }
    int was = g_down;
    g_down = press;
    return press == was ? 0 : press ? 1 : 2;
}
