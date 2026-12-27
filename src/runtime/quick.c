/*
 * Quick Play: one open field, a village in one corner, the computer's in the
 * opposite one, and everything may be built from the start. For one player.
 *
 * The first mission's map is a small valley in a field of 192x192 squares that
 * nobody ever sees. It is loaded as the game does it, its hills become meadow,
 * its village goes, and so does its script; then the two villages are founded.
 * MARK says that the world is one of these. It lies in the unused end of a
 * village's name (the creatures' own), so save states hold it too.
 */
#include "bb.h"
#include "net.h"
#include "recomp_funcs.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define BLOCK(p) (0x554FBCu + 0xD00u * (p))
#define MARK   (BLOCK(4) + 0x3C)
#define QPLY   0x594C5051u
#define SCRIPT 0x5E47B0u
#define SIZE   192
#define FOE    1

int quick_on(void) { return MEM32(MARK) == QPLY; }
void quick_forget(void) { MEM32(MARK) = 0; }

int g_quick_seed;
static int g_look;                         /* the view is to go to the village: the game's own start puts it elsewhere */
static uint32_t g_rnd;
static int rnd(int n) { g_rnd = g_rnd * 1103515245u + 12345u; return (int)((g_rnd >> 16) % (uint32_t)n); }

static uint8_t* obj(int i) { return (uint8_t*)PTR(MEM32(0x553F90)) + 314 * i; }
static void meadow(void) {
    uint8_t* c = (uint8_t*)PTR(0x559B60u);
    const uint8_t* ground = (const uint8_t*)PTR(0x6A9092u);
    for (int i = 0; i < SIZE * SIZE; i++, c += 12) if (!(ground[c[0] * 8] & 4) || c[0] > 6) c[0] = (uint8_t)rnd(3);
    c -= SIZE * SIZE * 12;
    for (int i = 0; i < SIZE * SIZE; i++, c += 12) {
        if (c[8] & 1) c[1] = c[4] = 0;                        /* a path */
        c[8] &= 0xF0; c[9] = (uint8_t)((c[9] & ~8) | 0x40);   /* not seen yet */
    }
}
static void clear_out(void) {               /* the valley's people and what is theirs; its trees and cows stay */
    uint8_t me = MEM8(0x4843F0);
    MEM8(0x4843F0) = 3;                      /* nobody mourns them in the message list */
    for (int i = 0; i < 5000; i++) {
        uint8_t* o = obj(i);
        if (!*(uint32_t*)o || o[0xF7] != 0 || (o[0xD4] != 98 && o[0xD4] != 103 && o[0xD4] != 143 && o[0xD4] != 144)) continue;
        uint32_t a = MEM32(0x553F90) + 314u * (uint32_t)i;
        guest(sub_004342C0, 0x553F90, 1, &a);
    }
    MEM8(0x4843F0) = me;
    guest(sub_004347E0, 0x553F90, 0, NULL);                  /* gone now, not at the next step: they are neither drawn nor counted */
}
static int g_fell = -1;
void quick_fell(int p) { g_fell = p; }
static void fell(int p) {
    for (int i = 0; i < 5000; i++) {
        const uint8_t* o = obj(i);
        uint32_t a = MEM32(0x553F90) + 314u * (uint32_t)i;
        if (*(const uint32_t*)o && o[0xF7] == p && o[0xD4] == 103) guest(sub_004342C0, 0x553F90, 1, &a);
    }
}
static int free_at(int x, int y) {
    for (int i = 0; i < 5000; i++) { const uint8_t* o = obj(i); if (*(const uint32_t*)o && abs(o[0xD8] - x) < 2 && abs(o[0xD9] - y) < 2) return 0; }
    return 1;
}
static void woods(int x1, int y1, int x2, int y2) {
    for (int k = 0; k < 26; k++) {
        int cx = 14 + rnd(SIZE - 28), cy = 14 + rnd(SIZE - 28);
        if ((abs(cx - x1) < 16 && abs(cy - y1) < 16) || (abs(cx - x2) < 16 && abs(cy - y2) < 16)) continue;
        for (int j = 3 + rnd(4); j; j--) {
            uint32_t a[5] = { 0, rnd(3) ? 0u : 6u, (uint32_t)(cx + rnd(9) - 4), (uint32_t)(cy + rnd(9) - 4), 0 };
            if (free_at((int)a[2], (int)a[3])) guest(sub_0042E4E0, 0, 5, a);
        }
    }
}

/* In place of a mission's beginning; the caller shuts the menu. */
static void quick_begin(void) {
    static const uint8_t corner[4][2] = { { 44, 44 }, { 148, 148 }, { 44, 148 }, { 148, 44 } };
    uint32_t a[2] = { 0x6033D8, 1 };
    g_rnd = GetTickCount();
    if (g_quick_seed) g_rnd = (uint32_t)abs(g_quick_seed);
    rnd(9);
    strcpy((char*)PTR(0x6033D8), "m1.mis");
    guest(sub_0042F200, 0x4EEBC8, 0, NULL);
    guest(sub_00415ED0, 0, 2, a);
    guest(sub_00423560, SCRIPT, 0, NULL);
    MEM8(0x5E5CC3) = 1; MEM8(0x5E5CC0) = 5;
    a[0] = 1; guest(sub_0042B480, 0x6A9950, 1, a);
    for (uint32_t p = 0; p < 5; p++) { a[0] = p; a[1] = 0; guest(sub_00426B20, SCRIPT, 2, a); }
    meadow();
    clear_out();
    int c = rnd(4);
    village_at(0, corner[c][0], corner[c][1], 6, "Home");
    village_at(FOE, corner[c ^ 1][0], corner[c ^ 1][1], 6, "The enemy");
    g_look = 1;
    woods(corner[c][0], corner[c][1], corner[c ^ 1][0], corner[c ^ 1][1]);
    for (uint32_t p = 0; p < 2; p++) { MEM32(BLOCK(p) + 0x4A) = 10000; MEM32(BLOCK(p) + 0xC58) = 0; MEM8(BLOCK(p) + 0x450) = 0; }
    MEM32(MARK) = QPLY;
    MEM32(0x484274) = 0; MEM32(0x484278) = 0;                 /* no letter first */
    fprintf(stderr, "[quick] the village at %d,%d, the enemy's at %d,%d\n", corner[c][0], corner[c][1], corner[c ^ 1][0], corner[c ^ 1][1]);
}
void quick_start(void) {                    /* chosen in the title's menu */
    uint32_t a[2] = { 0x5CA200, 0x6AFBE8 };
    guest(sub_00401110, 0x513458, 2, a);
    MEM32(G_MODE) = 2;
    quick_begin();
    guest(sub_00403190, 0, 0, NULL);
    a[0] = 0; guest(sub_0041FFC0, 0x5CA308, 1, a);
}

static int g_title;
void bb_again(void) {                       /* "restart" in the game's menu */
    if (!quick_on()) { sub_00414A20(); return; }
    quick_begin();
    g_esp += 4;
}
void bb_after(void) {                       /* won or lost, and the ending has been seen: there is no next mission */
    if (!quick_on()) { sub_00414A20(); return; }
    g_title = 1;
    g_esp += 4;
}
void bb_build_list(void) {
    static const uint8_t all[] = { 0x71, 0x7B, 0x6F, 0x75, 0x4E, 0x77, 0x82, 0xAA, 0x76, 0xCE, 0x7E, 0x7C, 0x5E, 0x9B, 0xE1, 0xD0, 0x92, 0x7F, 0xAF, 0x97, 0x99, 0x9E, 0x24, 0x5D };
    uint32_t b = g_ecx;
    sub_0041CED0();
    if (!quick_on() || MEM32(b + 0x44) != 1) return;
    memcpy(PTR(b + 0x27E), all, sizeof all);
    MEM8(b + 0x2BE) = sizeof all;
}

/* After each step: who is left. */
void quick_step(void) {
    static uint32_t begun;
    if (g_look) g_look++;
    if (g_fell >= 0) { fell(g_fell); g_fell = -1; }
    if (g_quick_seed < 0) return;                            /* a test: nobody wins */
    if (!quick_on() || net_live) { begun = 0; return; }
    uint32_t mine = MEM16(BLOCK(0) + 0x7E + 206), foes = MEM16(BLOCK(FOE) + 0x7E + 206);
    if (mine && foes && !begun) begun = 1;
    if (!begun || (mine && foes)) return;
    begun = 0;
    uint32_t a = mine ? 1 : 2, b = BLOCK(MEM8(0x4843F0));
    MEM8(b + 0x450) = 0;
    guest(sub_00428CE0, b, 1, &a);
}
void quick_tick(void) {                     /* between two turns: back to the title, as the game does it after its last mission */
    uint32_t a = 1;
    if (g_look > 3) { uint32_t home[2] = { 0x100, 10 }; g_look = 0; guest(sub_00419D80, 0x5D19A0, 2, home); }      /* the bar's button */
    if (!g_title) return;
    g_title = 0;
    quick_forget();
    guest(sub_0042F200, 0x4EEBC8, 0, NULL);
    guest(sub_004010F0, 0x513458, 0, NULL);
    guest(sub_004010B0, 0x513458, 0, NULL);
    MEM32(G_MODE) = 1; MEM32(0x484274) = 0;
    guest(sub_0041FFC0, 0x5CA308, 1, &a);
    guest(sub_0041F7A0, 0x5CA308, 1, &a);
}
