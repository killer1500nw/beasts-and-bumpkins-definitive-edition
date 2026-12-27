/*
 * Beasts & Bumpkins - the story made easy.
 *
 * DIFFICULTY in the options. Easy: what a player buys costs half, a player's
 * own people have twice the health and grow old at half the pace. The
 * computer's villages keep the rules of 1997, and so do Quick Play and the
 * battles, which have options of their own. It can be changed in the middle of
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
#define HEALTH(o) MEM16((o) + 0xA0)
#define MOST(o)   MEM16((o) + 0xA2)
#define PERSON    103
#define LOCAL     MEM8(0x4843F0)

int easy_on(void) { return MEM32(EASY) == ON && !quick_on() && !battle_on(); }
int easy_for(uint32_t p) { return p < 4 && easy_on() && MEM32(BLOCK(p) + 0x44) == 1; }

/* What costs that much costs p. */
uint32_t bb_cost(uint32_t gold, uint32_t p) { return easy_for(p & 0xFF) ? (gold + 1) / 2 : gold; }

/* The game sets health by numbers of its own when somebody takes up a trade, grows old or
 * a mission says so: back to its measure first, and doubled again at the next step. */
void bb_plain(uint32_t o) {
    if (MEM8(o + 0xD4) != PERSON || MARK(o) != DOUBLED) return;
    MARK(o) = 0;
    HEALTH(o) = (uint16_t)(((int16_t)HEALTH(o) + 1) / 2);
    MOST(o) = (uint16_t)((int16_t)MOST(o) / 2);
}
/* sub_00453EE0(health, most): healing is by twice as much then, or "all of it", 255, would be half. */
void bb_heal(void) {
    uint32_t o = g_ecx;
    if (MEM8(o + 0xD4) == PERSON && MARK(o) == DOUBLED) {
        if ((int32_t)ARG(0) > 0) ARG(0) *= 2;
        ARG(1) *= 2;
    }
    sub_00453EE0();
}
uint32_t bb_hurt(uint32_t o) { uint32_t h = HEALTH(o); return MEM8(o + 0xD4) == PERSON && MARK(o) == DOUBLED ? (h + 1) / 2 : h; }

void easy_begin(void) { MEM32(EASY) = g_opt.easy ? ON : 0; }
void easy_step(void) {                    /* after each step of the world */
    if (!net_live) easy_begin();
    int on = easy_on();
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
        if (MEM8(o + 0xD4) != PERSON) continue;
        int want = on && easy_for(MEM8(o + 0xF7));
        if (!want) bb_plain(o);
        else if (MARK(o) != DOUBLED && (int16_t)HEALTH(o) > 0 && (int16_t)MOST(o) > 0 && MOST(o) < 0x4000 && HEALTH(o) < 0x4000) { MARK(o) = DOUBLED; HEALTH(o) *= 2; MOST(o) *= 2; }
    }
}
void easy_tell(void) {                    /* --easy-log */
    static uint32_t next;
    if (GetTickCount() < next) return;
    next = GetTickCount() + 1000;
    for (uint32_t p = 0; p < 4; p++) {
        int n = 0, m = 0, h = 0, most = 0, age = 0;
        for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) if (MEM8(o + 0xD4) == PERSON && MEM8(o + 0xF7) == p) n++, m += MARK(o) == DOUBLED, h += (int16_t)HEALTH(o), most += (int16_t)MOST(o), age += MEM8(o + 0xCE);
        if (n) fprintf(stderr, "[easy] %d, step %u, village %u: person %u, %d people, %d doubled, health %d of %d, ages %d, gold %d\n", easy_on(), MEM32(0x4842C4), p, MEM32(BLOCK(p) + 0x44), n, m, h, most, age, (int)MEM32(BLOCK(p) + 0x4A));
    }
}
