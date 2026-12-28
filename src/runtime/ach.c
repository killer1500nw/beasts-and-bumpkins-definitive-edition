/*
 * Beasts & Bumpkins - achievements, shown and kept by RecompLauncher.
 *
 * Its library (third_party/recomp-achievements) is told when something has been
 * done, by a name; docs/achievements.json is the list of what the names stand
 * for. Started without the launcher it does nothing at all.
 *
 * Nearly all of it is read from the world after each step. What has to last as
 * long as a mission does lies in the world itself, so that a saved game brings
 * it back; played together it is not kept, and those two are not to be had.
 */
#include "bb.h"
#include "net.h"
#include "battle.h"
#include "recomp_funcs.h"
#include "rl_achievements.h"
#include "present/present.h"

#define BLOCK(p)  (0x554FBCu + 0xD00u * (p))
#define LOCAL     MEM8(0x4843F0)
#define MISSION   MEM8(0x5E5CC3)
#define WON       0x450
#define GOLD      0x4A
#define PEOPLE    (0x7E + 2 * PERSON)
#define KEPT(p)   MEM32(BLOCK(p) + 0x40)  /* free in every village's block (the fifth's is easy.c's) */
#define MAGIC     0x48434100u
enum { DIED = 1, EASY = 2 };              /* somebody of the village; it was easy, if only for a while */
enum { PERSON = 103, COW = 110, WILD = 4, OBJECTS = 5000, EACH = 0x13A };
enum { MANY = 40, RICH = 50000, MISSIONS = 30 };

static uint8_t g_mine[OBJECTS], g_wild[OBJECTS];        /* people of the village, cows of nobody, at the last step */
static int g_fresh = 1, g_loaded, g_won, g_few, g_poor;

static void tell(const char* name) {
    fprintf(stderr, "[ach] %s\n", name);
    rl_ach_event(name);
}
void ach_start(void) {
    rl_ach_set_info("beasts-and-bumpkins-definitive-edition", BB_VERSION);
    rl_ach_init("", NULL, NULL);
}
void ach_other(void) { g_loaded = 1; }    /* another world has been loaded, and it is not a mission's beginning */
void ach_casual(const char* why) {        /* what is done from now on is not for the leaderboards */
    static const char* said[4];
    for (int i = 0; i < 4; i++) { if (said[i] == why) return; if (!said[i]) { said[i] = why; break; } }
    rl_ach_casual(why);
}
void bb_loaded(void) { sub_00415ED0(); ach_other(); rl_ach_save_loaded(); }      /* a game saved by the game itself */
void ach_quick(void) { if (!net_live) tell("quick_win"); }

/* An order from the mission's script, before it is done. */
void ach_script(uint32_t m) {
    if (quick_on() || battle_on()) return;
    if (MISSION == 17 && MEM16(m) == 6 && !strncmp((const char*)PTR(m + 5), "[mis17-9.txt]", 13)) tell("treasure");
    if (MISSION == 7 && MEM16(m) == 0x17 && MEM16(m + 6) == 0xCF) tell("goblets");      /* both stand where they should: the first is taken away */
}

static void won(int mission, uint32_t kept) {
    char name[16];
    if (mission < 1 || mission > MISSIONS) return;
    sprintf(name, "mission_%02d", mission);
    tell(name);
    if (net_live) return;
    if (!(kept & DIED)) tell("nobody_died");
    if (kept & EASY) return;
    uint32_t all = (1u << MISSIONS) - 1, had = (uint32_t)present_ini_int("achievements", "normal", 0), now = (had | 1u << (mission - 1)) & all;
    if (now != had) present_ini_set_int("achievements", "normal", (int)now);
    if (now == all) tell("hard_way");
}

static void bring(int n) {                /* --bring A*10000+B, for the tests: that object lies where B is; with A for B it is gone, with 9999 it is this player's */
    uint32_t a = MEM32(0x553F90) + (uint32_t)(n / 10000) * EACH;
    if (n % 10000 == 9999) { uint32_t to[2] = { LOCAL, a }; guest(sub_00435070, 0x553F90, 2, to); return; }
    uint32_t b = MEM32(0x553F90) + (uint32_t)(n % 10000) * EACH;
    fprintf(stderr, "[ach] a thing of type %u from %u,%u to %u at %u,%u\n", MEM8(a + 0xD4), MEM8(a + 0xD8), MEM8(a + 0xD9), MEM8(b + 0xD4), MEM8(b + 0xD8), MEM8(b + 0xD9));
    if (a == b) { guest(sub_004342C0, 0x553F90, 1, &a); return; }
    MEM8(a + 0xD8) = MEM8(b + 0xD8); MEM8(a + 0xD9) = MEM8(b + 0xD9);
}
static volatile LONG g_bring[256], g_nbring;             /* asked by the tests' thread, done by the game's */
void ach_bring(int n) { if (g_nbring < 256) { g_bring[g_nbring] = n; InterlockedIncrement(&g_nbring); } }

void ach_step(void) {                     /* after each step of the world */
    static uint32_t last;
    static LONG brought;
    while (brought < g_nbring) bring((int)g_bring[brought++]);
    uint32_t b = BLOCK(LOCAL), first = MEM32(0x553F90), step = MEM32(0x4842C4);
    if (g_loaded || step != last + 1) g_fresh = 1;           /* another world than the last step's: nothing in it has just happened */
    last = step;
    if (quick_on() || battle_on()) { g_loaded = 0; return; }
    if (net_live) for (uint32_t p = 0; p < 4; p++) KEPT(p) = MAGIC | DIED | EASY;      /* the same on every copy */
    else if ((KEPT(LOCAL) & ~0xFFu) != MAGIC) { KEPT(LOCAL) = MAGIC | (g_loaded ? DIED | EASY : 0); g_fresh = 1; }      /* a mission begins; or a game saved before there was this */
    g_loaded = 0;

    static uint8_t mine[OBJECTS], wild[OBJECTS];
    int died = 0, claimed = 0;
    memset(mine, 0, sizeof mine); memset(wild, 0, sizeof wild);
    for (uint32_t o = MEM32(0x554F98); o; o = MEM32(o + 4)) {
        uint32_t i = (o - first) / EACH, owner = MEM8(o + 0xF7);
        if (i >= OBJECTS) continue;
        if (MEM8(o + 0xD4) == PERSON) mine[i] = owner == LOCAL && (int16_t)MEM16(o + 0xA0) > 0;
        else if (MEM8(o + 0xD4) == COW) { wild[i] = owner == WILD; claimed |= g_wild[i] && owner == LOCAL; }
    }
    if (!g_fresh) for (int i = 0; i < OBJECTS; i++) died += g_mine[i] && !mine[i];
    memcpy(g_mine, mine, sizeof mine); memcpy(g_wild, wild, sizeof wild);

    int win = MEM8(b + WON) == 1, few = MEM16(b + PEOPLE) < MANY, poor = (int32_t)MEM32(b + GOLD) < RICH;
    if (!net_live) {
        if (died && !(KEPT(LOCAL) & DIED)) { KEPT(LOCAL) |= DIED; fprintf(stderr, "[ach] step %u: %d of the village died\n", MEM32(0x4842C4), died); }
        if (easy_on()) KEPT(LOCAL) |= EASY;
    }
    if (!g_fresh) {
        if (claimed) tell("first_cow");
        if (g_few && !few) tell("full_house");
        if (g_poor && !poor) tell("rich");
        if (win && !g_won) won(MISSION, KEPT(LOCAL));
    }
    g_fresh = 0; g_won = win; g_few = few; g_poor = poor;
}
void ach_tick(void) {                     /* once a turn of the main loop, menus too */
    char s[40] = "In the menus";
    if (MEM8(0x4843E8)) ach_casual("cheats");                 /* the game's editor: its keys are the cheats */
    if (MEM32(G_MODE) == 2) {
        if (quick_on() || battle_on()) strcpy(s, net_on ? "In a multiplayer battle" : "Quick Play");
        else sprintf(s, "Mission %d", MISSION);
    }
    rl_ach_presence(s);
    rl_ach_frame();
}
