/* Playing together: net.c (the game in step, the connection), netui.c (dialogs, the router). */
#ifndef BB_NET_H
#define BB_NET_H
#include <stdint.h>
#define NET_PORT 47621
#define NET_SEATS 4
enum { NET_OFF, NET_HOST, NET_JOIN };
enum { NET_STORY, NET_BATTLE };           /* the missions, a village each on the same side; battles (battle.c) */
extern int net_on;                        /* NET_OFF, NET_HOST, NET_JOIN */
extern int net_live;                      /* the turns are shared just now */
extern int net_speed;                     /* percent, or 0 for the player's own */
extern uint32_t net_me;                   /* the village this PC's player runs */

int  net_host(int port, int mode, const char* name, const char* password, int only_here);
int  net_join(const char* address, const char* name, const char* password);
void net_leave(void);
void net_goodbye(void);                   /* the program ends: tells the others, closes the router's port */
void net_chat(const char* text);
int  net_asked(void);                     /* another player wrote a moment ago */
void net_answer(int which);               /* 0 yes, 1 no, 2 in words */
void net_drop(int seat);
int  net_players(char out[NET_SEATS][40]);   /* names by seat, "" for none; how many */
const char* net_status(void);             /* for the title bar, or NULL */
void net_line(const char* s);             /* the same from the game's own thread, on this PC only */
/* Before a battle: who is there and how it will be, the host's to change. */
int  net_lobby(void);                     /* 0, or 1 before a battle, or 2 a host's friends waiting for the story */
int  net_changes(void);                   /* another number when something is to be drawn again */
const char* net_seat(int s);              /* a name, or "" */
int  net_mode(void);
void net_set_changed(void);
int  net_my_seat(void);
void net_start(void);                     /* the battle, from the title */
void net_again(void);
void net_say(const char* fmt, ...);       /* a line in the game's own message list */

void net_main_loop(void);                 /* each turn of the main loop, where states are made and put back */
void net_state_going(void);               /* before a state is saved ... */
void net_state_back(int loaded);          /* ... and after one is saved (0) or loaded (1) */

/* Orders of ours beside the game's: +0 the kind, +4 whose, the rest from +5 on (build.c, and net.c for the click). */
enum { ORDER_CLICK = 200, ORDER_BUILD, ORDER_CLEAR, ORDER_REMOVE, ORDER_RATE, ORDER_TRAIN, ORDER_KILL, ORDER_SHELTER, ORDER_PATH };
void net_post(const uint8_t* order);      /* 16 bytes, to be sent */
int  build_order_ok(const uint8_t* m);
void build_order(const uint8_t* m);

void net_ending(void);
const uint8_t* flag_of(int p);

/* netui.c */
void netui_host(void* window, int mode);
void netui_join(void* window);
void netui_map(void* window);
void netui_chat(void);
void netui_answer(const char* s);          /* for the tests: OK in the window that is open, s its address if it has one */
void netui_note(const char* s);
void router_open(int port);               /* asks the router to let players in; says how it went with netui_note */
void router_close(void);
const char* router_address(void);         /* what to give a friend, or "" */
void local_address(char* out, int n);
#endif
