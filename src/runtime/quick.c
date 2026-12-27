/*
 * Quick Play: a battle (battle.c) for one player against the computer, set up in
 * the title's menu (ui.c); and the empty field that every battle begins with.
 *
 * The first mission's map is a small valley in a field of 192x192 squares that
 * nobody ever sees. It is loaded as the game does it, its hills become meadow,
 * its village goes, and so does its script. Until the battles came Quick Play had
 * two villages and a MARK of its own: save states from then still end as they did.
 */
#include "bb.h"
#include "net.h"
#include "battle.h"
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
static int g_fell = -1;
void quick_fell(int p) { g_fell = p; }
void quick_kill(int p) {
    for (int i = 0; i < 5000; i++) {
        const uint8_t* o = obj(i);
        uint32_t a = MEM32(0x553F90) + 314u * (uint32_t)i;
        if (*(const uint32_t*)o && o[0xF7] == p && o[0xD4] == 103) guest(sub_004342C0, 0x553F90, 1, &a);
    }
}
void field_load(void) {                     /* the empty field: a battle begins with it too (battle.c) */
    uint32_t a[2] = { 0x6033D8, 1 };
    quick_forget();
    strcpy((char*)PTR(0x6033D8), "m1.mis");
    guest(sub_0042F200, 0x4EEBC8, 0, NULL);
    guest(sub_00415ED0, 0, 2, a);
    guest(sub_00423560, SCRIPT, 0, NULL);
    MEM8(0x5E5CC3) = 1; MEM8(0x5E5CC0) = 5;
    a[0] = 1; guest(sub_0042B480, 0x6A9950, 1, a);
    for (uint32_t p = 0; p < 5; p++) { a[0] = p; a[1] = 0; guest(sub_00426B20, SCRIPT, 2, a); }
    meadow();
    MEM32(0x484274) = 0; MEM32(0x484278) = 0;                 /* no letter first */
}
void field_shown(void) { g_look = 1; }
static void enter(void) { uint32_t a[2] = { 0x5CA200, 0x6AFBE8 }; guest(sub_00401110, 0x513458, 2, a); MEM32(G_MODE) = 2; }
static void entered(void) { uint32_t a = 0; guest(sub_00403190, 0, 0, NULL); guest(sub_0041FFC0, 0x5CA308, 1, &a); }
void battle_start(const BattleSet* s, char name[4][24]) { enter(); battle_begin(s, name); entered(); }
void quick_start(void) {                    /* chosen in the title's menu */
    char name[4][24] = { "Home" };
    BattleSet s = *ui_quick_set();
    const char* no = battle_fault(&s);
    if (no) { netui_note(no); return; }
    s.seed = GetTickCount();
    if (g_quick_seed) { s.seed = (uint32_t)abs(g_quick_seed); s.map[0] = 0; }
    battle_start(&s, name);
    ui_map_used();
}

static int g_title;
void field_leave(void) { g_title = 1; }
void bb_again(void) {                       /* "restart" in the game's menu */
    if (battle_on()) { if (net_on == NET_JOIN) net_line("Only the host can begin the battle again"); else net_again(); g_esp += 4; return; }
    if (!quick_on()) { sub_00414A20(); return; }
    char name[4][24] = { "Home" };
    battle_begin(ui_quick_set(), name);                      /* a state from before the battles */
    g_esp += 4;
}
void bb_after(void) {                       /* won or lost, and the ending has been seen: there is no next mission */
    if (!quick_on() && !battle_on()) { sub_00414A20(); return; }
    g_title = 1;
    g_esp += 4;
}
static const uint8_t k_all[] = { 0x71, 0x7B, 0x6F, 0x75, 0x4E, 0x77, 0x82, 0xAA, 0x76, 0xCE, 0x7E, 0x7C, 0x5E, 0x9B, 0xE1, 0xD0, 0x92, 0x7F, 0xAF, 0x97, 0x99, 0x9E, 0x24, 0x5D };
/* Whether all is unlocked that this battle ever lets one build. */
int quick_all(uint32_t block) {
    for (size_t i = 0; i < sizeof k_all; i++)
        if (MEM8(0x663538 + 914 * k_all[i] + 0x38D) <= MEM8(0x5E5CC0) && !memchr(PTR(block + 0x27E), k_all[i], MEM8(block + 0x2BE))) return 0;
    return 1;
}
void bb_build_list(void) {
    uint32_t b = g_ecx;
    sub_0041CED0();
    if (!(quick_on() || (battle_on() && battle_set()->build == B_ALL)) || MEM32(b + 0x44) != 1) { build_list(b); return; }
    memcpy(PTR(b + 0x27E), k_all, sizeof k_all);
    MEM8(b + 0x2BE) = sizeof k_all;
    build_list(b);
}

/* After each step: who is left. */
void quick_step(void) {
    easy_step();
    static uint32_t begun;
    if (g_look) g_look++;
    if (g_fell == 99) { uint32_t won = 1, b = BLOCK(MEM8(0x4843F0)); g_fell = -1; MEM8(b + 0x450) = 0; guest(sub_00428CE0, b, 1, &won); }      /* --fell 99: the mission is won, for the tests */
    if (g_fell >= 0) { quick_kill(g_fell); g_fell = -1; }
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
    uint32_t a = 1, page;
    if (g_look > 3) { uint32_t home[2] = { 0x100, 10 }; g_look = 0; guest(sub_00419D80, 0x5D19A0, 2, home); }      /* the bar's button */
    if (!g_title) return;
    g_title = 0;
    page = ui_title_page();                                  /* friends are still there, or the last options: the next battle */
    quick_forget();
    guest(sub_0042F200, 0x4EEBC8, 0, NULL);
    guest(sub_004010F0, 0x513458, 0, NULL);
    guest(sub_004010B0, 0x513458, 0, NULL);
    MEM32(G_MODE) = 1; MEM32(0x484274) = 0;
    guest(sub_0041FFC0, 0x5CA308, 1, &a);
    guest(sub_0041F7A0, 0x5CA308, 1, &page);
}
