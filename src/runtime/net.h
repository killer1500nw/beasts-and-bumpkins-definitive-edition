/* Playing together: net.c (the game in step, the connection), netui.c (dialogs, the router). */
#ifndef BB_NET_H
#define BB_NET_H
#include <stdint.h>
#define NET_PORT 47621
#define NET_SEATS 4
enum { NET_OFF, NET_HOST, NET_JOIN };
enum { NET_SHARE, NET_RIVALS, NET_ALLIES };  /* one village together; a village each, against or beside each other */
extern int net_on;                        /* NET_OFF, NET_HOST, NET_JOIN */
extern int net_live;                      /* the turns are shared just now */
extern int net_speed;                     /* percent, or 0 for the player's own */
extern uint32_t net_me;                   /* the village this PC's player runs */

int  net_host(int port, int mode, const char* name, const char* password, int only_here);
int  net_join(const char* address, const char* name, const char* password);
void net_leave(void);
void net_goodbye(void);                   /* the program ends: tells the others, closes the router's port */
void net_chat(const char* text);
void net_drop(int seat);
int  net_players(char out[NET_SEATS][40]);   /* names by seat, "" for none; how many */
const char* net_status(void);             /* for the title bar, or NULL */
void net_say(const char* fmt, ...);       /* a line in the game's own message list */

void net_main_loop(void);                 /* each turn of the main loop, where states are made and put back */
void net_state_going(void);               /* before a state is saved ... */
void net_state_back(int loaded);          /* ... and after one is saved (0) or loaded (1) */

void net_ending(void);

/* netui.c */
void netui_host(void* window);
void netui_join(void* window);
void netui_chat(void);
void netui_answer(const char* s);          /* for the tests: OK in the window that is open, s its address if it has one */
void netui_note(const char* s);
void router_open(int port);               /* asks the router to let players in; says how it went with netui_note */
void router_close(void);
const char* router_address(void);         /* what to give a friend, or "" */
void local_address(char* out, int n);
#endif
