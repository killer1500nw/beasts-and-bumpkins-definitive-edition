/* A battle: up to four villages far apart on a large field of its own (battle.c). */
#ifndef BB_BATTLE_H
#define BB_BATTLE_H
#include <stdint.h>
enum { B_FREE, B_TEAMS, B_TOGETHER, B_WAYS };                       /* who fights whom */
enum { B_EASY, B_NORMAL, B_HARD, B_LEVELS };
enum { B_PLAIN, B_WOODS, B_RIVERS, B_ROCKS, B_LAKES, B_LANDS };
enum { B_LAST, B_TIME, B_PEOPLE, B_GOLD, B_GOALS };
enum { B_ALL, B_EARNED, B_SIMPLE, B_BUILDS };
enum { B_OPEN, B_COMPUTER, B_CLOSED, B_PERSON };                    /* who has a village; a person is in an open one */
enum { MAPNAME = 16 };
typedef struct {
    uint8_t way, level, land, goal, gold, build, sick, fog;
    uint8_t wood, water, rock, wild, near_, folk, cut, age;         /* 0 to 3 each of the first three; cut: what the makers left out can be built; age: 0 as ever, to 3 not at all */
    uint8_t who[4], team[4];
    char map[MAPNAME];                    /* A to Z and spaces: the same name and options make the same land */
    uint32_t seed;                        /* this battle's own number; makes the land too if it has no name */
    uint8_t beasts, spare[3];             /* wild beasts: 0 none, to 3 a lot */
} BattleSet;
extern const int k_battle_gold[4];
BattleSet* ui_quick_set(void);            /* ui.c: Quick Play's */
void ui_map_used(void);                   /* a battle has begun there: the next one gets another land, unless its name was typed */
BattleSet* net_set(void);                 /* net.c: the one of the next battle, before it */
extern int g_net_fall;                    /* --net-fall STEP: village 1 falls then, for the tests */

extern const char* g_battle_test;         /* --battle way,goal,land,level,gold,build,sick,fog,who2,who3,who4: instead of the last one's options */
extern int g_battle_lands;                /* --lands N: draws so many of all kinds first, and says what is wrong with them */
extern const char* g_battle_map;          /* --battle-map FILE: the land as it was made */
int  battle_ok(const BattleSet* s);       /* numbers that came from another PC */
void battle_teams(BattleSet* s);          /* the teams that follow from the way to fight */
const char* battle_fault(const BattleSet* s);                       /* why it can not begin, or NULL */
void battle_amounts(BattleSet* s);        /* how much of everything this kind of land usually has */
void battle_name(char* s);                /* what a land may be called: the rest goes */
void battle_new_name(char* s);
enum { PICTURE_W = 192, PICTURE_H = 96 };
void battle_picture(const BattleSet* s, uint32_t* out);      /* the land to come; 0 where nothing is */
extern const uint32_t k_village[4];       /* the villages' colors */
void battle_begin(const BattleSet* s, char name[4][24]);
void battle_start(const BattleSet* s, char name[4][24]);            /* from the title (quick.c) */
void battle_again(void);
int  battle_on(void);
void battle_older(void);                  /* a battle of a state from before the wild beasts */
BattleSet* battle_set(void);              /* of the battle that is on: in the world, so every copy has it */
void battle_step(void);                   /* inside the world's step: the same on every copy */
void battle_show(void);                   /* after it: this player's own ending */
int  battle_over(void);
uint32_t battle_team(uint32_t p);         /* the same for friends */
int  battle_lives(int p);
void battle_friendly(uint32_t message, uint32_t p, uint32_t (*team)(uint32_t));
uint32_t bb_team(uint32_t p);
void battle_seen_keep(void);              /* what this player has seen, over a state from the host */
void battle_seen_back(void);
void field_load(void); void field_shown(void); void quick_kill(int p);      /* quick.c */
void field_leave(void);                   /* back to the title */
#endif
