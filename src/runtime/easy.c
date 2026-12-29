/*
 * Beasts & Bumpkins - the story made easy.
 *
 * DIFFICULTY in the options. Easy: what a player buys costs half, a player's
 * own people have twice the health and grow old at half the pace, and an
 * illness takes a third of what it did. The
 * computer's villages keep the rules of 1997, and so do Quick Play and the
 * battles, which have options of their own. In mission 18 wild wolves and dark
 * wolves have half their health, their dens take three times as long to send the
 * next, and half as many are about at once. The bride and the groom of mission 24
 * get a quarter more on top. It can be changed in the middle of
 * a mission; in a co-op story the host's choice counts for everybody.
 */
#include "bb.h"
#include "net.h"
#include "battle.h"
#include "recomp_funcs.h"

#define BLOCK(p)  (0x554FBCu + 0xD00u * (p))
#define EASY      (BLOCK(4) + 0x40)       /* in the world: friends and save states have it too */
#define ON        0x59534145u
#define MARK(o)   MEM8((o) + 0x132)       /* as in build.c; in the missions' files it is 0xCD */
#define DOUBLED   0x71
#define WEDDING   0x72                    /* two and a half times */
#define HEALTH(o) MEM16((o) + 0xA0)
#define MOST(o)   MEM16((o) + 0xA2)
#define PERSON    103
#define LOCAL     MEM8(0x4843F0)

int easy_on(void) { return MEM32(EASY) == ON && !quick_on() && !battle_on(); }
int easy_for(uint32_t p) { return p < 4 && easy_on() && MEM32(BLOCK(p) + 0x44) == 1; }

/* By how many halves his health has grown. */
static uint32_t halves(uint32_t o) { return MARK(o) == DOUBLED ? 4 : MARK(o) == WEDDING ? 5 : 2; }
static uint8_t due(uint32_t o) {
    enum { GROOM = 32, BRIDE = 33 };
    if (!easy_for(MEM8(o + 0xF7))) return 0;
    return MEM8(0x5E5CC3) == 24 && (MEM8(o + 0xF4) == GROOM || MEM8(o + 0xF4) == BRIDE) ? WEDDING : DOUBLED;
}

/* What costs that much costs p. */
uint32_t bb_cost(uint32_t gold, uint32_t p) { return easy_for(p & 0xFF) ? (gold + 1) / 2 : gold; }

/* The game sets health by numbers of its own when somebody takes up a trade, grows old or
 * a mission says so: back to its measure first, and raised again at the next step. */
void bb_plain(uint32_t o) {
    int n = (int)halves(o);
    if (MEM8(o + 0xD4) != PERSON || n == 2) return;
    MARK(o) = 0;
    HEALTH(o) = (uint16_t)(((int16_t)HEALTH(o) * 2 + n - 1) / n);
    MOST(o) = (uint16_t)(((int16_t)MOST(o) * 2 + n - 1) / n);
}
/* sub_00453EE0(health, most): healing is by as much more then, or "all of it", 255, would be half. */
void bb_heal(void) {
    uint32_t o = g_ecx;
    uint32_t n = halves(o);
    if (MEM8(o + 0xD4) == PERSON && n > 2) {
        if ((int32_t)ARG(0) > 0) ARG(0) = ARG(0) * n / 2;
        ARG(1) = ARG(1) * n / 2;
    }
    sub_00453EE0();
}
uint32_t bb_hurt(uint32_t o) { uint32_t h = HEALTH(o), n = halves(o); return MEM8(o + 0xD4) == PERSON && n > 2 ? (h * 2 + n - 1) / n : h; }

/* What an illness takes, every 256 steps: 5 to 9, 10 to 19 or 20 to 39 in 1997, whoever it is. A third of it. */
uint32_t bb_sick(uint32_t o, uint32_t damage) { return easy_for(MEM8(o + 0xF7)) ? (damage + 2) / 3 : damage; }

/* Mission 18: the wild wolves on the way to the healer, and the unseen dens they come out of. */
enum { BEAST = 104, DEN = 171, WILD = 4, WOLF = 23, DARK_WOLF = 29, WEAK = 0x73, SLOWER = 3 };
static int tame(void) { return easy_on() && MEM8(0x5E5CC3) == 18; }
static int wolfish(uint32_t o) { return MEM8(o + 0xF7) == WILD && (MEM8(o + 0xF4) == WOLF || MEM8(o + 0xF4) == DARK_WOLF); }
static void wolf(uint32_t o) {
    int weak = MARK(o) == WEAK, want = tame();
    if (weak == want || !wolfish(o) || (int16_t)HEALTH(o) <= 0 || (int16_t)MOST(o) <= 0 || MOST(o) >= 0x3000) return;
    MARK(o) = want ? WEAK : 0;
    HEALTH(o) = (uint16_t)(want ? (HEALTH(o) + 1) / 2 : HEALTH(o) * 2);
    MOST(o) = (uint16_t)(want ? (MOST(o) + 1) / 2 : MOST(o) * 2);
}
/* A den counts once in 255 steps: two of three counts are left out. */
int bb_den_waits(uint32_t o) { return MEM8(o + 0xD4) == DEN && wolfish(o) && tame() && MEM32(0x4842C4) / 255 % SLOWER; }
/* And sends nobody while so many of a kind are about. */
uint8_t bb_den_most(uint32_t o) { uint8_t n = MEM8(o + 0xE6); return wolfish(o) && tame() ? (uint8_t)((n + 1) / 2) : n; }

void easy_begin(void) { MEM32(EASY) = g_opt.easy ? ON : 0; }
void easy_step(void) {                    /* after each step of the world */
    if (!net_live) easy_begin();
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
        if (MEM8(o + 0xD4) == BEAST) wolf(o);
        if (MEM8(o + 0xD4) != PERSON) continue;
        uint8_t want = due(o);
        if (halves(o) > 2 && MARK(o) != want) bb_plain(o);
        if (!want || MARK(o) == want || (int16_t)HEALTH(o) <= 0 || (int16_t)MOST(o) <= 0 || MOST(o) >= 0x3000 || HEALTH(o) >= 0x3000) continue;
        MARK(o) = want;
        HEALTH(o) = (uint16_t)(HEALTH(o) * halves(o) / 2);
        MOST(o) = (uint16_t)(MOST(o) * halves(o) / 2);
    }
}
void easy_tell(void) {                    /* --easy-log */
    static uint32_t next;
    if (GetTickCount() < next) return;
    next = GetTickCount() + 1000;
    for (uint32_t p = 0; p < 4; p++) {
        int n = 0, m = 0, h = 0, most = 0, age = 0;
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == PERSON && MEM8(o + 0xF7) == p) n++, m += halves(o) > 2, h += (int16_t)HEALTH(o), most += (int16_t)MOST(o), age += MEM8(o + 0xCE);
        if (n) fprintf(stderr, "[easy] %d, step %u, village %u: person %u, %d people, %d doubled, health %d of %d, ages %d, gold %d\n", easy_on(), MEM32(0x4842C4), p, MEM32(BLOCK(p) + 0x44), n, m, h, most, age, (int)MEM32(BLOCK(p) + 0x4A));
    }
}
