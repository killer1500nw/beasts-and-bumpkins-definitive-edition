/*
 * Playing together.
 *
 * The game was made for four players: every order is a 256-byte message, posted
 * to an outbox, sent, and carried out by all at the same turn (sub_004012F0).
 * What shipped only has the ends of it: "send" puts the message in one's own
 * inbox, and "is everybody's here" says yes. This file is what was between
 * them. Every copy runs the whole world and only the orders travel, so all
 * copies must do exactly the same: what belongs to the picture and the player
 * (the selection, random numbers for sounds, whose gold is shown) is kept out
 * of the world's own steps by world_in / world_out.
 *
 * One player hosts and passes the others' orders on. Whoever joins is sent the
 * host's save state (state.c), so all start from the same bytes. That one step
 * also begins the next mission, brings back a player who was cut off, and puts
 * right a copy that has drifted (all compare a sum of the world as they go).
 *
 * What the game's functions and variables are was found by Quiggle44 for
 * github.com/Quiggle44/beasts-and-bumpkins-multiplayer (MIT); see README.md.
 */
#define _WIN32_WINNT 0x0A00
#include <winsock2.h>
#include <ws2tcpip.h>
#include "bb.h"
#include "net.h"
#include "battle.h"
#include "build_id.h"                     /* made by tools/build_id.py */
#include <bcrypt.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")

void bb_build_list(void); void sub_0040CD60(void); void sub_004347E0(void); void sub_004012F0(void); void sub_004012B0(void); void sub_004012E0(void);
void sub_00449C50(void); void sub_004013D0(void); void sub_00420CC0(void), sub_0042E4E0(void); void sub_0046BE20(void); void sub_00415740(void); void sub_0041E310(void); void sub_00415860(void); void sub_004202C0(void); void sub_00428CE0(void); void sub_00455AE0(void); void sub_00441600(void);

#define NETOBJ    0x513458u
#define NPLAYERS  (NETOBJ + 0x20028)
#define OUTBOX    0x4DE758u
#define OUTCOUNT  0x48E754u
#define INBOX     0x48E758u
#define INCOUNT   0x48E740u
#define STEPSLEFT 0x4842C8u
#define PAUSED    0x4843DCu
#define SEED      0x48CBA4u
#define LOCAL     0x4843F0u
#define HOME      0x4844A4u
#define UIBLOCK   0x4844A8u
#define BLOCK(p)  (0x554FBCu + (p) * 0xD00u)
#define OBJECTS   0x553F90u
#define NOBJ      5000
#define OBJSIZE   0x13Au
#define SELECT    0x451
#define SELBYTES  129                     /* a count and 32 numbers */
#define MAPSIZE   192

int net_on, net_live, net_speed;
uint32_t net_me;
static int g_mode, g_nseats, g_me;        /* the seat of this PC; the host's is 0 */
static uint8_t g_village[NET_SEATS];      /* which village each seat runs */
static uint8_t g_person[5];               /* villages run by people */
static uint8_t g_has[NET_SEATS];          /* its village is settled for this mission */
static CRITICAL_SECTION g_lk;             /* everything the network thread and the game share */

/* ---------------------------------------------------------- orders and turns */

#define RING 256
typedef struct {
    uint32_t turn;                        /* + 1, so 0 is none */
    uint8_t  cmd[16];                     /* the game's message, type 0 for nothing */
    uint8_t  has_sel, sel[SELBYTES];
} Order;
static Order g_ring[NET_SEATS][RING];
static uint32_t g_epoch, g_turn, g_sent;  /* since the last shared state: the next turn to do, the first not yet sent */
static int g_delay = 4;
static uint32_t g_gone[NET_SEATS];        /* the first turn a seat that left has no orders for, or ~0 */
#define SUMS 64
#define SUM_EVERY 8
static struct { uint32_t turn, sum; } g_sums[NET_SEATS][SUMS];
static uint32_t g_sum_turn, g_sum;
static int g_step_known, g_new_world;     /* see bb_net_step */
static uint32_t g_over_at;
static int g_over;                        /* it is decided, and each copy shows its own ending */
static int g_free;                        /* ... and the others have gone: nobody waits any more */
static int g_drifted, g_want_state, g_resyncs;
static double g_waited; static int g_waits;
int g_net_log;                            /* --net-log: every sum, for the tests */

static uint8_t* sel_of(uint32_t p) { return (uint8_t*)PTR(BLOCK(p) + SELECT); }
static uint8_t* objects(void) { return (uint8_t*)PTR(MEM32(OBJECTS)); }
static uint32_t fnv(uint32_t h, const void* p, size_t n) { const uint8_t* b = (const uint8_t*)p; while (n--) h = (h ^ *b++) * 16777619u; return h; }

static uint32_t g_world_seed, g_ui_seed = 12345;
static int g_in_world;
#define RATES 14                          /* a village's prices and taxes: rates_in */
static uint16_t g_rate_world[RATES];
static uint16_t* rates_of(uint32_t p) { return (uint16_t*)PTR(BLOCK(p) + 0x4E); }
static uint32_t world_sum(void) {
    uint32_t h = fnv(2166136261u, &g_world_seed, 4);
    const uint8_t* o = objects();
    if (o) for (uint32_t i = 0; i < NOBJ; i++, o += OBJSIZE) {
        if (!*(const uint32_t*)o) continue;
        h = fnv(h, &i, 4); h = fnv(h, o + 0xD4, 1); h = fnv(h, o + 0xD8, 2); h = fnv(h, o + 0xF7, 1); h = fnv(h, o + 0x62, 8);
    }
    for (uint32_t p = 0; p < 5; p++) {
        h = fnv(h, PTR(BLOCK(p) + 0x4A), 4);
        h = fnv(h, net_live && p == (uint32_t)net_me ? g_rate_world : rates_of(p), sizeof g_rate_world);
    }
    const uint8_t* c = (const uint8_t*)PTR(0x559B60u);     /* the ground and what is laid on it */
    for (int i = 0; i < MAPSIZE * MAPSIZE; i++) h = (h ^ (c[i * 12] | c[i * 12 + 1] << 8)) * 16777619u;
    return h;
}

/* The player's own selection is in the game's memory where the world's steps
 * read it too (a chosen villager stands and waits). So the world has one of its
 * own for every seat, changed only by orders, and the player's is put aside
 * while it moves. */
static uint8_t g_sel[NET_SEATS][SELBYTES];   /* the world's */
static uint8_t g_mine[SELBYTES], g_shown[SELBYTES];
static int g_changed;                     /* the player's differs from the world's: it is to be sent, or on its way */
static uint32_t g_sel_turn;               /* the turn it was sent for */
static int g_sel_sent;

static void sel_clean(uint8_t* s) {
    const uint8_t* o = objects();
    int n = 0, count = s[0] > 32 ? 32 : s[0];
    uint32_t* id = (uint32_t*)(s + 1);
    for (int i = 0; i < count; i++) if (id[i] < NOBJ && *(const uint32_t*)(o + id[i] * OBJSIZE)) id[n++] = id[i];
    s[0] = (uint8_t)n;
    memset(id + n, 0, (32 - n) * 4);
}
static void bits_clear(uint8_t mask) { uint8_t* o = objects() + 0x12D; for (int i = 0; i < NOBJ; i++, o += OBJSIZE) *o &= ~mask; }
static void bits_set(const uint8_t* s, uint32_t p) {
    const uint32_t* id = (const uint32_t*)(s + 1);
    for (int i = 0; i < s[0] && i < 32; i++) if (id[i] < NOBJ) objects()[id[i] * OBJSIZE + 0x12D] |= (uint8_t)(1u << p);
}
static uint8_t person_mask(void) { uint8_t m = 0; for (int p = 0; p < 5; p++) if (g_person[p]) m |= 1 << p; return m; }
static int seat_on(int s) { return g_person[g_village[s]]; }
static void set_local(uint32_t p) { MEM8(LOCAL) = (uint8_t)p; MEM32(UIBLOCK) = BLOCK(p); }

static uint32_t g_out_before;

/* The outline of a building being placed is in the map's cells, a bit for each
 * player, and the paths the world lays go round it. So it is lifted off while
 * the world moves. */
static uint8_t g_outline[MAPSIZE * MAPSIZE];
static int g_outlined;
static void outline_lift(void) {
    uint8_t m = person_mask(), *c = (uint8_t*)PTR(0x559B63u);
    g_outlined = 0;
    for (int i = 0; i < MAPSIZE * MAPSIZE; i++, c += 12) { g_outline[i] = *c & m; if (*c & m) { g_outlined = 1; *c &= ~m; } }
}
static void outline_back(void) {
    uint8_t* c = (uint8_t*)PTR(0x559B63u);
    if (g_outlined) for (int i = 0; i < MAPSIZE * MAPSIZE; i++, c += 12) *c |= g_outline[i];
}
/* The prices and taxes of the cash page's sliders. They are the game's own, in
 * the village, and it told nobody: the villagers paid one price here and another
 * there. So a slider moved is an order too, one at a time for each, and until it
 * has come round the page shows where it was put. */
static uint16_t g_rate[RATES];            /* what was left for the page to show */
static uint8_t g_rate_moved[RATES], g_rate_sent[RATES];
static void rates_begin(void) {
    memcpy(g_rate, rates_of(net_me), sizeof g_rate); memcpy(g_rate_world, g_rate, sizeof g_rate);
    memset(g_rate_moved, 0, RATES); memset(g_rate_sent, 0, RATES);
}
static void rates_in(void) {
    uint16_t* now = rates_of(net_me);
    for (int i = 0; i < RATES; i++) {
        if (now[i] != g_rate[i]) g_rate[i] = now[i], g_rate_moved[i] = 1;
        if (g_rate_moved[i] && !g_rate_sent[i] && MEM32(OUTCOUNT) < 200) {
            uint8_t m[16] = { ORDER_RATE, 0, 12, 0, (uint8_t)net_me, (uint8_t)i, (uint8_t)g_rate[i], (uint8_t)(g_rate[i] >> 8) };
            net_post(m);
            g_rate_moved[i] = 0; g_rate_sent[i] = 1;
        }
    }
    memcpy(now, g_rate_world, sizeof g_rate_world);
}
static void rates_out(void) {
    uint16_t* now = rates_of(net_me);
    memcpy(g_rate_world, now, sizeof g_rate_world);
    for (int i = 0; i < RATES; i++) if (!g_rate_moved[i] && !g_rate_sent[i]) g_rate[i] = now[i];
    memcpy(now, g_rate, sizeof g_rate);
}
static void rate_do(const uint8_t* m, int mine) {
    rates_of(m[4])[m[5]] = (uint16_t)(m[6] | m[7] << 8);
    if (mine) g_rate_sent[m[5]] = 0;
}
static void world_in(void) {
    if (!net_live || g_in_world++) return;
    rates_in();
    uint8_t* cur = sel_of(net_me);
    if (memcmp(cur, g_shown, SELBYTES)) { memcpy(g_mine, cur, SELBYTES); g_changed = 1; g_sel_sent = 0; }
    bits_clear(person_mask());
    for (int s = 0; s < g_nseats; s++) if (seat_on(s)) { memcpy(sel_of(g_village[s]), g_sel[s], SELBYTES); bits_set(g_sel[s], g_village[s]); }
    outline_lift();
    g_ui_seed = MEM32(SEED);
    MEM32(SEED) = g_world_seed;
    g_out_before = MEM32(OUTCOUNT);
    set_local(g_village[0]);
}
static void world_out(void) {
    if (!net_live || --g_in_world) return;
    outline_back();
    rates_out();
    g_world_seed = MEM32(SEED);
    MEM32(SEED) = g_ui_seed;
    MEM32(OUTCOUNT) = g_out_before;       /* what the world itself posts (its own sync check) every copy would post */
    for (int s = 0; s < g_nseats; s++) {  /* with a village each, the world may have changed the block's */
        int alone = 1;
        if (!seat_on(s)) continue;
        for (int t = 0; t < g_nseats; t++) if (t != s && g_village[t] == g_village[s]) alone = 0;
        if (alone) memcpy(g_sel[s], sel_of(g_village[s]), SELBYTES);
        else sel_clean(g_sel[s]);
    }
    if (g_changed) sel_clean(g_mine); else memcpy(g_mine, g_sel[g_me], SELBYTES);
    bits_clear(person_mask());
    bits_set(g_mine, net_me);
    memcpy(sel_of(net_me), g_mine, SELBYTES);
    memcpy(g_shown, g_mine, SELBYTES);
    set_local(net_me);
}

/* ------------------------------------------------- the wire (shared part) */

enum { W_NONCE = 1, W_HELLO, W_NO, W_WAIT, W_STATE, W_DATA, W_END, W_ORDER, W_GONE, W_CHAT, W_PING, W_PONG, W_DELAY, W_SPEED, W_BYE, W_RESYNC, W_LOBBY };
#define MAXCONN 8
#define CHUNK 65536
typedef struct {
    SOCKET   s;
    int      used, in, seat, said_bye, slow;   /* in: let in, so a player; seat -1 until the next shared state */
    uint8_t *out, *rx;
    size_t   out_n, out_at, out_cap, rx_n, rx_cap;
    uint8_t  nonce[16];
    DWORD    since, heard, pinged;
    int      ping;                        /* ms there and back */
    char     name[24], from[64];
} Conn;
static Conn g_c[MAXCONN];                 /* joined: only [0], the host */
static SOCKET g_listen = INVALID_SOCKET;
static HANDLE g_thread;
static volatile LONG g_stop;
static char g_name[24], g_password[40], g_address[128], g_seat_name[NET_SEATS][24];
static uint32_t g_build;                  /* both must run the same program */
static char g_status[120];
static int g_retry;                       /* the connection was lost: trying again */
static uint8_t* g_state; static size_t g_state_n, g_state_size;   /* a state coming in */
static struct { uint32_t epoch, sum; int ready, nseats, mode, me, people; uint8_t village[NET_SEATS]; char name[NET_SEATS][24]; int speed; } g_in;
/* Before a battle. The host's is the one that counts; the others are told. */
typedef struct { uint8_t mode, running, me, pad; BattleSet set; char name[NET_SEATS][24]; } Lobby;
static Lobby g_lobby;
static volatile LONG g_changes, g_running, g_told;     /* running: the host is in a mission or a battle; told: this copy has heard of a lobby */
static int g_people = 1;                  /* the seats with somebody in them, as bits */
static void heard(const char* s);
static char g_lines[16][120]; static int g_nlines;   /* to show in the game */

static void line_add(const char* s) { if (g_nlines < 16) { strncpy(g_lines[g_nlines], s, 119); g_lines[g_nlines++][119] = 0; } }
void net_say(const char* fmt, ...) {
    char s[120];
    va_list a;
    va_start(a, fmt); _vsnprintf(s, sizeof s - 1, fmt, a); va_end(a);
    s[sizeof s - 1] = 0;
    fprintf(stderr, "[net] %s\n", s);
    EnterCriticalSection(&g_lk); line_add(s); LeaveCriticalSection(&g_lk);
}
static void clean_text(char* s, int max) {
    s[max - 1] = 0;
    for (char* p = s; *p; p++) if (*p < 32 || *p > 126) *p = ' ';
}
static void conn_push(Conn* c) {          /* as much as the system takes now; the rest when it is ready */
    while (c->out_at < c->out_n) {
        int n = send(c->s, (char*)c->out + c->out_at, (int)min(c->out_n - c->out_at, 1u << 18), 0);
        if (n <= 0) break;
        c->out_at += n;
    }
    if (c->out_at == c->out_n) c->out_at = c->out_n = 0;
}
static void conn_send2(Conn* c, int type, const void* a, uint32_t na, const void* b, uint32_t nb) {
    if (!c->used) return;
    size_t need = c->out_n + 5 + na + nb;
    if (need > c->out_cap) {
        if (c->out_at) { memmove(c->out, c->out + c->out_at, c->out_n - c->out_at); c->out_n -= c->out_at; c->out_at = 0; need = c->out_n + 5 + na + nb; }
        if (need > c->out_cap) {
            uint8_t* p = need < (128u << 20) ? (uint8_t*)realloc(c->out, need * 3 / 2 + 4096) : NULL;
            if (!p) { c->heard = GetTickCount() - 1000000; return; }
            c->out = p; c->out_cap = need * 3 / 2 + 4096;
        }
    }
    uint32_t len = na + nb;
    memcpy(c->out + c->out_n, &len, 4); c->out[c->out_n + 4] = (uint8_t)type;
    if (na) memcpy(c->out + c->out_n + 5, a, na);
    if (nb) memcpy(c->out + c->out_n + 5 + na, b, nb);
    c->out_n += 5 + na + nb;
}
static void conn_send(Conn* c, int type, const void* a, uint32_t n) { conn_send2(c, type, a, n, NULL, 0); conn_push(c); }
static void to_all(int type, const void* a, uint32_t n, const Conn* but) {
    for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in && &g_c[i] != but) conn_send(&g_c[i], type, a, n);
}

static void lobby_send(void) {            /* the host's, with the lock */
    if (net_on != NET_HOST) return;
    g_lobby.mode = (uint8_t)g_mode; g_lobby.running = (uint8_t)g_running;
    battle_teams(&g_lobby.set);
    memcpy(g_lobby.name, g_seat_name, sizeof g_lobby.name);
    strcpy(g_lobby.name[0], g_name);
    for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in) { g_lobby.me = (uint8_t)(g_c[i].seat > 0 ? g_c[i].seat : 0); conn_send(&g_c[i], W_LOBBY, &g_lobby, sizeof g_lobby); }
    InterlockedIncrement(&g_changes);
}

/* An order as it travels: epoch, turn, seat, the message, the selection if it
 * changed, and now and then the sum of the world at a turn. */
typedef struct { uint32_t epoch, turn, sum_turn, sum; uint8_t seat, has_sel, count, pad; uint8_t cmd[16]; uint32_t id[32]; } WireOrder;
#define ORDER_BASE offsetof(WireOrder, id)

/* Orders come from other people's PCs: only the kinds the game's own controls
 * make, only with numbers that lie inside the game's tables. */
static int order_ok(const WireOrder* w, uint32_t len) {
    const uint8_t* m = w->cmd;
    uint32_t id;
    if (len < ORDER_BASE || w->count > 32 || len != ORDER_BASE + w->count * 4u || w->seat >= NET_SEATS || w->has_sel > 1) return 0;
    for (int i = 0; i < w->count; i++) if (w->id[i] >= NOBJ) return 0;
    if (m[1]) return 0;
    switch (m[0]) {
    case 0: return 1;
    case 1: memcpy(&id, m + 8, 4); return id < NOBJ && m[5] < MAPSIZE && m[6] < MAPSIZE;
    case 2: return m[5] < MAPSIZE && m[6] < MAPSIZE;
    case 3: case 17: memcpy(&id, m + 6, 4); return id < NOBJ;
    case 4: return m[6] < MAPSIZE && m[7] < MAPSIZE;
    case 5: return m[6] < MAPSIZE && m[7] < MAPSIZE;
    case 12: return m[5] < MAPSIZE && m[6] < MAPSIZE;
    case 200: memcpy(&id, m + 6, 4); return id < NOBJ && m[10] < 2;
    case ORDER_BUILD: case ORDER_CLEAR: case ORDER_REMOVE: case ORDER_TRAIN: case ORDER_KILL: case ORDER_SHELTER: return build_order_ok(m);
    case ORDER_RATE: return m[5] < RATES && m[7] < 0x80;
    case 18: return 1;
    case 19: return !memcmp(m + 6, "\0\0\0\0", 4) && m[10] == 2 && !m[13] && !m[14] && !m[15];
    }
    return 0;
}
static void sum_check(uint32_t turn) {    /* the host's, against everybody's of the same turn */
    int k = turn / SUM_EVERY % SUMS;
    if (g_over && turn < g_over_at + 100) return;   /* not for ever: if the ending does not come, they are put back in step */
    if (g_sums[0][k].turn != turn + 1) return;
    for (int s = 1; s < g_nseats; s++)
        if (g_sums[s][k].turn == turn + 1 && g_sums[s][k].sum != g_sums[0][k].sum && !g_drifted) {
            g_drifted = 1;
            fprintf(stderr, "[net] out of step: seat %d at turn %u (%08X, here %08X)\n", s, turn, g_sums[s][k].sum, g_sums[0][k].sum);
        }
}
static void order_in(const WireOrder* w) {
    if (w->epoch != g_epoch) return;
    if (w->turn < g_turn || w->turn - g_turn >= RING) return;
    Order* o = &g_ring[w->seat][w->turn % RING];
    o->turn = w->turn + 1;
    memcpy(o->cmd, w->cmd, 16);
    o->has_sel = w->has_sel;
    memset(o->sel, 0, SELBYTES);
    o->sel[0] = w->count;
    memcpy(o->sel + 1, w->id, w->count * 4u);
    if (w->sum_turn) {
        int k = (w->sum_turn - 1) / SUM_EVERY % SUMS;
        g_sums[w->seat][k].turn = w->sum_turn; g_sums[w->seat][k].sum = w->sum;
        if (net_on == NET_HOST) sum_check(w->sum_turn - 1);
    }
}

/* --------------------------------------------------- the game's five calls */

static int have(uint32_t turn) {          /* -1 all, or the seat that is missing */
    for (int s = 0; s < g_nseats; s++) if (turn < g_gone[s] && g_ring[s][turn % RING].turn != turn + 1) return s;
    return -1;
}
static int g_hold;                        /* the world stands still: the connection is gone, or a new state is coming */
static int g_missing = -1; static DWORD g_missing_since;

static void send_turns(void) {
    while (!g_hold && !g_free && g_sent <= g_turn + g_delay) {
        WireOrder w;
        memset(&w, 0, sizeof w);
        w.epoch = g_epoch; w.turn = g_sent; w.seat = (uint8_t)g_me;
        while (MEM32(OUTCOUNT) && !w.cmd[0]) {     /* the next that is an order */
            const uint8_t* m = (const uint8_t*)PTR(OUTBOX);
            uint32_t n = MEM32(OUTCOUNT) - 1;
            memcpy(w.cmd, m, 16);
            if (n > 255) n = 255;
            memmove(PTR(OUTBOX), PTR(OUTBOX + 256), n * 256);
            MEM32(OUTCOUNT) = n;
            w.cmd[4] = (uint8_t)net_me;
            if (!order_ok(&w, ORDER_BASE)) memset(w.cmd, 0, 16);
        }
        uint8_t* cur = sel_of(net_me);
        if (memcmp(cur, g_shown, SELBYTES)) { memcpy(g_mine, cur, SELBYTES); memcpy(g_shown, cur, SELBYTES); g_changed = 1; g_sel_sent = 0; }
        if (g_changed && !g_sel_sent) {
            sel_clean(g_mine);
            w.has_sel = 1; w.count = g_mine[0];
            memcpy(w.id, g_mine + 1, w.count * 4u);
            g_sel_sent = 1; g_sel_turn = g_sent;
        }
        if (g_sum_turn) { w.sum_turn = g_sum_turn; w.sum = g_sum; g_sum_turn = 0; }
        g_sent++;
        order_in(&w);
        uint32_t len = ORDER_BASE + w.count * 4u;
        if (net_on == NET_HOST) to_all(W_ORDER, &w, len, NULL); else conn_send(&g_c[0], W_ORDER, &w, len);
    }
}

void bb_net_send(void) {
    if (!net_live) { if (!net_on || net_on == NET_HOST) { sub_004012B0(); return; } RET(0, 0); return; }
    EnterCriticalSection(&g_lk); send_turns(); LeaveCriticalSection(&g_lk);
    RET(0, 0);
}
void bb_net_ready(void) {
    if (!net_live) { if (net_on == NET_JOIN) { RET(0, 0); return; } sub_004012E0(); return; }
    EnterCriticalSection(&g_lk);
    int m = g_hold || (g_want_state && net_on == NET_HOST) ? 0 : have(g_turn);
    if (m < 0) {
        if (g_missing >= 0 && GetTickCount() - g_missing_since > 60) { g_waits++; g_waited += GetTickCount() - g_missing_since; }
        g_missing = -1;
    }
    else if (g_missing != m) { g_missing = m; g_missing_since = GetTickCount(); }
    else if (g_over && !g_hold && GetTickCount() - g_missing_since > 700) g_free = 1;      /* the ending needs nobody else */
    if (g_free) m = -1;
    LeaveCriticalSection(&g_lk);
    RET(m < 0, 0);
}
FILE* g_net_dump;                         /* --net-dump FILE: the world at every sum, for tools/netdiff.py */
static void dump_world(void) {
    uint32_t h[4] = { g_epoch, g_turn, g_world_seed, 0 };
    const uint8_t* o = objects();
    for (int i = 0; i < NOBJ; i++) if (*(const uint32_t*)(o + i * OBJSIZE)) h[3]++;
    fwrite(h, 16, 1, g_net_dump);
    fwrite(PTR(BLOCK(0)), 0xD00, 5, g_net_dump);
    for (uint32_t i = 0; i < NOBJ; i++) if (*(const uint32_t*)(o + i * OBJSIZE)) { fwrite(&i, 4, 1, g_net_dump); fwrite(o + i * OBJSIZE, OBJSIZE, 1, g_net_dump); }
    static uint8_t m[MAPSIZE * MAPSIZE][12];
    for (int i = 0; i < MAPSIZE * MAPSIZE; i++) memcpy(m[i], PTR(0x559B60u + i * 12), 12);
    fwrite(m, sizeof m, 1, g_net_dump);
}
void bb_net_exec(void) {
    if (!net_live) { sub_004012F0(); return; }
    EnterCriticalSection(&g_lk);
    if (g_turn % SUM_EVERY == 0) {
        g_sum_turn = g_turn + 1; g_sum = world_sum();
        int k = g_turn / SUM_EVERY % SUMS;
        g_sums[g_me][k].turn = g_sum_turn; g_sums[g_me][k].sum = g_sum;
        if (net_on == NET_HOST) sum_check(g_turn);
        if (g_net_log && g_turn % 104 == 0) { fprintf(stderr, "[wait] turn %u: %d waits, %.0f ms; %d turns ahead\n", g_turn, g_waits, g_waited, g_delay); g_waits = 0; g_waited = 0; }
        if (g_net_dump) dump_world();
        if (g_net_log) fprintf(stderr, "[sum] %u %u %08X\n", g_epoch, g_turn, g_sum);
    }
    for (int s = 0; s < g_nseats; s++) {
        uint8_t* m = (uint8_t*)PTR(INBOX + s * 0x10000u);
        Order* o = &g_ring[s][g_turn % RING];
        memset(m, 0, 256);
        MEM32(INCOUNT + s * 4) = 1;
        if (g_turn >= g_gone[s] || o->turn != g_turn + 1) continue;
        memcpy(m, o->cmd, 16);
        if (o->has_sel) { memcpy(g_sel[s], o->sel, SELBYTES); sel_clean(g_sel[s]); }
        if (g_net_log && m[0]) fprintf(stderr, "[order] %u %u seat %d: %u %u %u %u, %u chosen\n", g_epoch, g_turn, s, m[0], m[5], m[6], m[7], g_sel[s][0]);
    }
    if (g_changed && g_sel_sent && g_turn >= g_sel_turn) g_changed = 0;
    MEM32(NPLAYERS) = g_nseats;           /* run by a person; in a battle the computer looks after the village of one who left */
    for (int s = 0; s < g_nseats; s++) if (seat_on(s)) MEM32(BLOCK(g_village[s]) + 0x44) = g_mode == NET_STORY || g_turn < g_gone[s];
    g_turn++;
    LeaveCriticalSection(&g_lk);
    world_in();
    sub_004012F0();
    world_out();
}
/* One seat's order, carried out as that seat's player. */
static void click_do(const uint8_t* m);
void bb_net_order(void) {
    uint32_t m = ARG(0), s = (m - INBOX) >> 16;
    if (!net_live || s >= (uint32_t)g_nseats) { sub_004013D0(); return; }
    set_local(g_village[s]);
    memcpy(sel_of(g_village[s]), g_sel[s], SELBYTES);
    if (MEM8(m) == ORDER_CLICK) { click_do((const uint8_t*)PTR(m)); RET(0, 1); }
    else if (MEM8(m) == ORDER_RATE) { rate_do((const uint8_t*)PTR(m), (int)s == g_me); RET(0, 1); if (g_net_log) fprintf(stderr, "[rate] seat %u: %u is %u\n", s, MEM8(m + 5), MEM16(m + 6)); }
    else if (MEM8(m) > ORDER_CLICK) { build_order((const uint8_t*)PTR(m)); RET(0, 1); }
    else { battle_friendly(m, g_village[s], bb_team); sub_004013D0(); }
    memcpy(g_sel[s], sel_of(g_village[s]), SELBYTES);
    set_local(g_village[0]);
}
/* The game counts its steps, and every map it loads sets the count anew. So a
 * count that is not the one the last step left means another world: nobody's
 * village has fallen in it, it only is not there yet. */
#define STEPS 0x4842C4u
static uint32_t g_step_left;
void bb_net_step(void) {
    if (net_live && g_step_known && MEM32(STEPS) != g_step_left + 1) {
        if (g_net_log) fprintf(stderr, "[net] steps %u, were %u\n", MEM32(STEPS), g_step_left);
        g_new_world = 1;
    }
    uint32_t count = MEM32(STEPS);
    world_in(); sub_0040CD60();
    if (net_live && MEM32(STEPS) != count) g_new_world = 1;      /* some maps bring their own count, a higher one */
    if (!net_live || !g_new_world) battle_step();
    world_out();
    g_step_left = MEM32(STEPS); g_step_known = 1;
    if (!g_in_world) battle_show();
    quick_step();
    ach_step();
}
void bb_net_objects(void) { world_in(); sub_004347E0(); world_out(); }
/* An object moves as its owner's; the game asks "is it the local player's" on the way. */
void bb_net_object(void) {
    if (!net_live) { sub_00449C50(); return; }
    uint8_t p = MEM8(g_ecx + 0xF7);
    set_local(p < 5 && g_person[p] ? p : g_village[0]);
    sub_00449C50();
    set_local(g_village[0]);
}
/* A click on a gate (it opens or shuts) or on a sign (it turns) changes the map
 * at once, where every other click posts an order. So these are orders of ours:
 * the click is kept, and done by everybody on its turn. */
static int click_kind(uint8_t cursor, uint32_t o) {      /* 1 gate, 2 sign: what the game's sub_00420CC0 would do */
    if (cursor < 1 || cursor > 0x30 || !o) return 0;
    uint32_t to = MEM32(0x421474 + MEM8(0x4214BC + cursor - 1) * 4);
    if (to == 0x42107E) return 1;
    return to == 0x420D6A && MEM8(o + 0xD4) == 0x46 && !MEM8(0x4843E8) && !MEM32(0x66359A + 0x46 * 914) ? 2 : 0;
}
void bb_net_click(void) {
    uint32_t o = MEM32(0x48448C), n = MEM32(OUTCOUNT);
    if (!net_live || g_in_world || !click_kind(MEM8(0x5F746C), o)) { sub_00420CC0(); return; }
    uint32_t id = (o - MEM32(OBJECTS)) / OBJSIZE;
    if (n < 255 && id < NOBJ) {
        uint8_t* m = (uint8_t*)PTR(OUTBOX + n * 256);
        memset(m, 0, 256);
        m[0] = ORDER_CLICK; m[2] = 12; m[4] = MEM8(LOCAL); m[5] = MEM8(0x5F746C); memcpy(m + 6, &id, 4); m[10] = MEM32(0x484738) != 0;
        MEM32(OUTCOUNT) = n + 1;
    }
    RET(0, 0);
}
static void click_do(const uint8_t* m) {
    uint32_t id, was = MEM32(0x48448C), flag = MEM32(0x484738);
    uint8_t cursor = MEM8(0x5F746C);
    memcpy(&id, m + 6, 4);
    uint32_t o = MEM32(OBJECTS) + id * OBJSIZE;
    if (id >= NOBJ || !MEM32(o) || !click_kind(m[5], o)) return;
    if (click_kind(m[5], o) == 1 && MEM8(o + 0xD4) != 169) return;
    MEM32(0x48448C) = o; MEM32(0x484738) = m[10]; MEM8(0x5F746C) = m[5];
    guest(sub_00420CC0, 0, 0, NULL);
    MEM32(0x48448C) = was; MEM32(0x484738) = flag; MEM8(0x5F746C) = cursor;
}
/* A mission's script says it is won or lost; of a battle that is ours to say. */
void bb_net_script(void) {
    if (battle_on() && MEM16(ARG(0)) == 20) { RET(0, 1); return; }
    ach_script(ARG(0));
    sub_004013D0();
}
/* The game starts a building at once; that and what else build.c does to the world goes the orders' way. */
void net_post(const uint8_t* order) {
    uint32_t n = MEM32(OUTCOUNT);
    if (n >= 255) return;
    memset(PTR(OUTBOX + n * 256), 0, 256);
    memcpy(PTR(OUTBOX + n * 256), order, 16);
    MEM32(OUTCOUNT) = n + 1;
}
/* Sounds play only near what a player looks at: their random numbers are not the world's. */
void bb_net_sound_rand(void) {
    if (!net_live) { sub_0046BE20(); return; }
    static uint32_t own = 777;
    uint32_t was = MEM32(SEED);
    MEM32(SEED) = own;
    sub_0046BE20();
    own = MEM32(SEED);
    MEM32(SEED) = was;
}
/* Every minute or so something may go wrong near the local player's flag: a person's village in turn. */
void bb_net_events(void) {
    if (!net_live) { sub_004202C0(); return; }
    int s = (int)((MEM32(0x4842C4) >> 11) % (uint32_t)g_nseats);
    set_local(g_village[seat_on(s) ? s : 0]);
    sub_004202C0();
    set_local(g_village[0]);
}

/* ---------------------------------------------- one state for everybody */

static void sums_clear(void) { memset(g_sums, 0, sizeof g_sums); g_sum_turn = 0; g_drifted = g_over = g_free = 0; }
/* The same on every copy, from the same bytes. */
static void begin(uint32_t epoch) {
    g_epoch = epoch; g_turn = g_sent = 0; g_missing = -1;
    g_step_known = g_new_world = 0;
    memset(g_ring, 0, sizeof g_ring);
    for (int s = 0; s < NET_SEATS; s++) g_gone[s] = ~0u;
    sums_clear();
    memset(g_person, 0, sizeof g_person);
    for (int s = 0; s < g_nseats; s++) if (g_people >> s & 1) g_person[g_village[s]] = 1;
    net_me = g_village[g_me];
    bits_clear(0xFF);
    for (int p = 0; p < 5; p++) memset(sel_of(p), 0, SELBYTES);
    memset(g_sel, 0, sizeof g_sel); memset(g_mine, 0, SELBYTES); memset(g_shown, 0, SELBYTES);
    g_changed = g_sel_sent = 0;
    rates_begin();
    MEM32(OUTCOUNT) = 0;
    for (int s = 0; s < 5; s++) MEM32(INCOUNT + s * 4) = 0;
    MEM8(PAUSED) = 0;
    MEM32(G_CHEATS) = 0; MEM8(0x4843E8) = 0;
    g_world_seed = MEM32(SEED); MEM32(SEED) = g_ui_seed;
    g_in_world = 0;
    MEM8(HOME) = (uint8_t)net_me; set_local(net_me);
    net_live = 1;
    send_turns();
}
/* The view: the map's place on the screen, three times over. */
static const uint32_t k_view[6] = { 0x6024B8, 0x602484, 0x5FE288, 0x5FE290, 0x6A8F28, 0x6A8F24 };
static void look_home(int p) {
    const uint8_t* f = flag_of(p);
    if (!f) return;
    int x = f[0xD8], y = f[0xD9];
    for (int i = 0; i < 6; i++) MEM32(k_view[i]) = (uint32_t)(i & 1 ? (x + y) * 19 : (x - y) * 38);
}
/* Back to a game of one's own, from where it is. */
static void alone(void) {
    if (net_live) { net_live = 0; MEM32(SEED) = g_world_seed; }
    net_speed = 0;
    MEM32(NPLAYERS) = 1;
    if (battle_on()) for (uint32_t p = 0; p < 4; p++) MEM32(BLOCK(p) + 0x44) = p == MEM8(HOME);      /* the computer has the others */
    uint32_t me = MEM32(NETOBJ + 0xC);
    if (me < 5 && !MEM32(INCOUNT + me * 4)) { memset(PTR(INBOX + me * 0x10000u), 0, 256); MEM32(INCOUNT + me * 4) = 1; }
}
void net_ending(void) { g_over = 1; g_over_at = g_turn; }     /* the host goes to another mission: the copies part here */
void net_state_going(void) { if (net_live) { g_ui_seed = MEM32(SEED); MEM32(SEED) = g_world_seed; } }
void net_state_back(int loaded) {
    if (!loaded) { if (net_live) MEM32(SEED) = g_ui_seed; return; }
    net_live = 0;
    MEM8(HOME) = 0; set_local(0);
    alone();
    memset(g_has, 0, sizeof g_has);
    if (net_on == NET_HOST) { EnterCriticalSection(&g_lk); g_want_state = 1; LeaveCriticalSection(&g_lk); }
}
/* A mission has begun (0x0040B3E8, its first send): nothing before it counts. */
void bb_net_mission(void) {
    ui_groups_clean();
    if (net_on) {
        int was = net_live;
        EnterCriticalSection(&g_lk);
        net_live = 0; g_in_world = 0;
        if (net_on == NET_HOST) g_want_state = 1;
        LeaveCriticalSection(&g_lk);
        MEM32(NPLAYERS) = 1;
        for (int s = 0; s < 5; s++) MEM32(INCOUNT + s * 4) = 0;
        MEM8(HOME) = 0; set_local(0);
        fprintf(stderr, "[net] a mission begins%s\n", was ? ", from one played together" : "");
    }
    sub_004012B0();
}

static char g_tmp[MAX_PATH];
static const char* tmp_path(void) {
    if (!g_tmp[0]) { char d[MAX_PATH]; GetTempPathA(MAX_PATH, d); _snprintf(g_tmp, sizeof g_tmp - 1, "%sbumpkins-%lu.net", d, GetCurrentProcessId()); }
    return g_tmp;
}
static uint8_t* read_all(const char* path, uint32_t* n) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = (uint32_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* p = (uint8_t*)malloc(*n + 1);
    if (p && fread(p, 1, *n, f) != *n) { free(p); p = NULL; }
    fclose(f);
    return p;
}

/* ---------------------------------------------------- a village for each */

void guest(recomp_func_t fn, uint32_t ecx, int n, const uint32_t* a) {     /* one of the game's functions, from between its turns */
    uint32_t r[8] = { g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi };
    while (n--) { g_esp -= 4; MEM32(g_esp) = a[n]; }
    g_esp -= 4; MEM32(g_esp) = 0;
    g_ecx = ecx;
    fn();
    g_eax = r[0]; g_ecx = r[1]; g_edx = r[2]; g_ebx = r[3]; g_esp = r[4]; g_ebp = r[5]; g_esi = r[6]; g_edi = r[7];
}
const uint8_t* flag_of(int p) {
    const uint8_t* o = objects();
    for (int i = 0; i < NOBJ; i++, o += OBJSIZE) if (*(const uint32_t*)o && o[0xD4] == 98 && o[0xF7] == p && !(o[0x9D] & 0x10)) return o;      /* not one about to go */
    return NULL;
}
static uint32_t villagers(uint32_t p) { return MEM16(BLOCK(p) + 0x7E + 103 * 2); }
/* A flag, a fire, a pit and six villagers, as the first mission begins with (the
 * game itself puts a hut and four people beside a new flag): on
 * free ground the host's people can walk to, as far from every village as may
 * be (32 squares do) and out of the creatures' way. */
void village_at(int p, int bx, int by, int people, const char* sign) {
    static const signed char at[6][2] = { { -2, 2 }, { -5, 2 }, { -4, 1 }, { -1, 4 }, { -4, 4 }, { -5, 4 } };
    uint32_t a[5] = { (uint32_t)p, 98, (uint32_t)bx, (uint32_t)by, 0 };
    guest(sub_0042E4E0, 0, 5, a);
    a[1] = 143; a[2] = bx - 2; a[3] = by + 3; guest(sub_0042E4E0, 0, 5, a);
    a[1] = 144; a[2] = bx - 3; a[3] = by + 5; guest(sub_0042E4E0, 0, 5, a);
    a[1] = 103;
    for (int i = 0; i < people && i < 6; i++) { a[2] = bx + at[i][0]; a[3] = by + at[i][1]; guest(sub_0042E4E0, 0, 5, a); }
    const uint8_t* f = flag_of(p);
    if (!f) return;
    MEM32(BLOCK(p)) = *(const uint32_t*)(f + 0x8E);
    char* s = (char*)PTR(*(const uint32_t*)(f + 0x3C));      /* 32 bytes */
    if (s) { strncpy(s, sign, 24); s[24] = 0; }
}
static int found(int p, const char* whose) {
    static uint8_t way[MAPSIZE * MAPSIZE], full[MAPSIZE * MAPSIZE];
    static uint16_t q[MAPSIZE * MAPSIZE];
    const uint8_t *cell = (const uint8_t*)PTR(0x559B60u), *ground = (const uint8_t*)PTR(0x6A9092u), *o = objects();
    uint8_t may = 4;                      /* dry land */
    int n = 0, best = -1, bx = 0, by = 0, enough = 32, to_home = 0;
    memset(way, 0, sizeof way); memset(full, 0, sizeof full);
    for (int i = 0; i < NOBJ; i++) {
        const uint8_t* t = o + i * OBJSIZE;
        if (!*(const uint32_t*)t || t[0xD8] >= MAPSIZE || t[0xD9] >= MAPSIZE) continue;
        full[t[0xD9] * MAPSIZE + t[0xD8]] = 1;
        if (t[0xF7] == 0 && (t[0xD4] == 103 || t[0xD4] == 98)) {      /* from every one of them: some stand in doorways */
            int c = t[0xD9] * MAPSIZE + t[0xD8];
            if (!way[c]) { way[c] = 1; q[n++] = (uint16_t)c; }
            if (t[0xD4] == 103) may |= t[0xD5];
        }
    }
    for (int i = 0; i < n; i++) {
        int x = q[i] % MAPSIZE, y = q[i] / MAPSIZE;
        static const int d[4] = { -1, 1, -MAPSIZE, MAPSIZE };
        if (x < 1 || y < 1 || x > MAPSIZE - 2 || y > MAPSIZE - 2) continue;
        for (int k = 0; k < 4; k++) {
            int c = q[i] + d[k];
            if (way[c] || !(ground[cell[c * 12] * 8] & may)) continue;
            way[c] = 1; q[n++] = (uint16_t)c;
        }
    }
    for (int i = 0; i < n; i++) {
        int x = q[i] % MAPSIZE, y = q[i] / MAPSIZE, ok = 1, near_ = enough, home = 0;
        if (x < 14 || y < 14 || x > MAPSIZE - 14 || y > MAPSIZE - 14) continue;
        for (int v = -2; v <= 6 && ok; v++) for (int u = -6; u <= 2 && ok; u++) if (!way[(y + v) * MAPSIZE + x + u] || full[(y + v) * MAPSIZE + x + u]) ok = 0;
        if (!ok) continue;
        for (int k = 0; k < NOBJ; k++) {
            const uint8_t* t = o + k * OBJSIZE;
            if (!*(const uint32_t*)t || (t[0xD4] != 98 && t[0xD4] != 103 && t[0xD4] != 104) || t[0xF7] == p) continue;
            int dx = abs(t[0xD8] - x), dy = abs(t[0xD9] - y), far_ = dx > dy ? dx : dy;
            if (t[0xF7] == 4) { if (far_ < 12) { ok = 0; break; } continue; }
            if (far_ < near_) near_ = far_;
            if (t[0xF7] == 0 && far_ > home) home = far_;
        }
        if (ok && (near_ > best || (near_ == best && home < to_home))) { best = near_; to_home = home; bx = x; by = y; }
    }
    if (best < 9) { fprintf(stderr, "[net] no room for village %d (%d squares to walk on)\n", p, n); return 0; }
    char sign[32];
    _snprintf(sign, sizeof sign, "%.12s's village", *whose ? whose : "Somebody");
    village_at(p, bx, by, 2, sign);
    int gold = (int)MEM32(BLOCK(0) + 0x4A) - 300;      /* the hut's price */
    MEM32(BLOCK(p) + 0x4A) = gold > 0 ? gold : 0;
    fprintf(stderr, "[net] village %d founded at %d,%d, %d from the nearest\n", p, bx, by, best);
    return 1;
}
/* Who runs what: a seat keeps its village for the mission; then one that a
 * person ran before (a saved game together), one of the computer's with people
 * and a flag, and at last a new one. */

static void villages(void) {
    g_village[0] = 0; g_has[0] = 1;
    if (battle_on()) { for (int s = 0; s < NET_SEATS; s++) g_village[s] = (uint8_t)s; return; }
    for (int s = 1; s < g_nseats; s++) {
        for (int pass = 0; pass < 4 && !g_has[s]; pass++)
            for (int p = 1; p < 4 && !g_has[s]; p++) {
                int taken = 0, kept = MEM32(BLOCK(p) + 0x44) == 1, lives = flag_of(p) && villagers(p) >= 3;
                for (int t = 0; t < NET_SEATS; t++) if (t != s && g_has[t] && g_village[t] == p) taken = 1;
                if (taken) continue;
                if (pass == 0 ? kept && villagers(p) : pass == 1 ? lives : pass == 2 ? !villagers(p) && !flag_of(p) && found(p, g_seat_name[s]) : villagers(p) > 0) { g_village[s] = (uint8_t)p; g_has[s] = 1; }
            }
        if (!g_has[s]) { g_village[s] = 0; fprintf(stderr, "[net] no village for seat %d: with the host\n", s); }
    }
    for (int s = g_nseats; s < NET_SEATS; s++) g_village[s] = 0;
}
/* What the picture shows of "the local player" while the world moves, when that
 * is whoever's turn it is: this PC's player. */
uint32_t bb_lines_up(void) { return MEM32(G_MODE) == 2 ? 58 : 0; }      /* the game's messages go above the small build panel */
uint32_t bb_me(void) { return net_live ? net_me : MEM8(LOCAL); }
uint32_t bb_my_block(void) { return net_live ? BLOCK(net_me) : MEM32(UIBLOCK); }
uint32_t bb_team(uint32_t p) { return battle_on() ? battle_team(p) : net_live && p < 5 && g_person[p] ? g_village[0] : p; }
static int mine(void) { uint32_t p = MEM8(g_esi + 0xF7); return !net_live || p >= 5 || !g_person[p] || p == net_me; }
void bb_net_voice(void) { if (mine()) sub_00415740(); else RET(0, 0); }     /* only one's own people talk */
/* How long one is busy talking: as long as the sound, which is 0 where it was
 * never loaded, out of earshot. Who is still talking draws no random numbers, so
 * that went into the world, and the copies came apart now and then. What they say to
 * this PC's pointer or click only is not in the world at all. */
uint32_t bb_talk(uint32_t who, uint32_t length) { return !net_live ? length : g_in_world ? 40 : MEM8(who + 0x104); }
uint32_t bb_answer(uint32_t length) { return net_live ? 40 : length; }     /* and the other answers when it is over */
/* The pointer resting on a villager has them chat, and somebody near come over:
 * on one PC only, so not while playing together. */
void bb_net_hover(void) { if (!net_live) sub_00455AE0(); else g_esp += 4; }
void bb_net_hover1(void) { if (!net_live) sub_00441600(); else RET(0, 1); }
void bb_net_line(void) { if (mine()) sub_0041E310(); else RET(0, 2); }
void bb_net_noise(void) { if (mine()) sub_00415860(); else RET(0, 0); }


static void refuse(Conn* c, const char* why);
typedef struct { uint32_t epoch, size, sum; uint8_t nseats, me, mode, speed4, people, pad[3]; uint8_t village[NET_SEATS]; char name[NET_SEATS][24]; } WireState;
static void share_state(void) {
    int players = 0;
    uint32_t n = 0;
    DWORD t0 = GetTickCount();
    EnterCriticalSection(&g_lk);
    g_want_state = 0;
    /* seats: whoever has one keeps it, whoever comes back gets theirs, the rest take what is free */
    for (int s = 1; s < NET_SEATS; s++) { int held = 0; for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in && g_c[i].seat == s) held = 1; g_gone[s] = held ? ~0u : 0; }
    int battle = battle_on();
    for (int pass = 0; pass < 3; pass++)
        for (int i = 0; i < MAXCONN; i++) {
            Conn* c = &g_c[i];
            if (!c->used || !c->in || c->seat > 0) continue;
            for (int s = 1; s < NET_SEATS; s++)
                if (g_gone[s] != ~0u && (!battle || battle_lives(s)) && (pass == 2 || (pass == 0 ? !strcmp(g_seat_name[s], c->name) : !g_seat_name[s][0]))) {
                    c->seat = s; g_gone[s] = ~0u; strcpy(g_seat_name[s], c->name);
                    break;
                }
        }
    int people = 1;
    for (int i = 0; i < MAXCONN; i++) {
        Conn* c = &g_c[i];
        if (!c->used || !c->in) continue;
        if (c->seat <= 0) { c->in = 0; refuse(c, "The battle has begun, and no village is free."); continue; }
        players++; people |= 1 << c->seat;
        if (battle) battle_set()->who[c->seat] = B_PERSON;
    }
    LeaveCriticalSection(&g_lk);
    if (!players) { alone(); return; }
    int last = 0;
    uint32_t left[NET_SEATS] = { 0 };
    for (int s = 1; s < NET_SEATS; s++) if (battle ? people >> s & 1 : g_seat_name[s][0] != 0) last = s;
    g_nseats = last + 1; g_me = 0; g_mode = battle ? NET_BATTLE : NET_STORY;
    g_people = battle ? people : (1 << g_nseats) - 1;
    net_state_going();
    net_live = 0;
    set_local(0);
    villages();
    if (!g_ui_seed) g_ui_seed = 12345;
    MEM8(PAUSED) = 0;
    easy_begin();                         /* the host's choice goes with it */
    int ok = state_save(tmp_path());
    uint8_t* p = ok ? read_all(tmp_path(), &n) : NULL;
    DeleteFileA(tmp_path());
    if (!p) { net_say("The game could not be sent."); alone(); return; }
    EnterCriticalSection(&g_lk);
    WireState w;
    memset(&w, 0, sizeof w);
    w.epoch = g_epoch + 1; w.size = n; w.sum = fnv(2166136261u, p, n);
    w.nseats = (uint8_t)g_nseats; w.mode = (uint8_t)g_mode; w.people = (uint8_t)g_people; w.speed4 = (uint8_t)(g_opt.speed / 4);
    memcpy(w.village, g_village, sizeof w.village);
    strcpy(g_seat_name[0], g_name);
    memcpy(w.name, g_seat_name, sizeof w.name);
    for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in && g_c[i].seat > 0) left[g_c[i].seat] = ~0u;
    g_hold = 0;
    begin(w.epoch);                       /* first: the orders after the state are for it */
    for (int i = 0; i < MAXCONN; i++) {
        Conn* c = &g_c[i];
        if (!c->used || !c->in || c->seat <= 0) continue;
        w.me = (uint8_t)c->seat;
        conn_send2(c, W_STATE, &w, sizeof w, NULL, 0);
        for (uint32_t at = 0; at < n; at += CHUNK) conn_send2(c, W_DATA, p + at, min(CHUNK, n - at), NULL, 0);
        conn_send2(c, W_END, NULL, 0, NULL, 0);
        for (uint32_t t = 0; t < g_sent; t++) {      /* this seat's, sent by begin() before the state */
            WireOrder o;
            memset(&o, 0, sizeof o);
            o.epoch = g_epoch; o.turn = t;
            conn_send2(c, W_ORDER, &o, ORDER_BASE, NULL, 0);
        }
        for (int s = 1; s < g_nseats; s++) if (left[s] != ~0u) { uint32_t g[3] = { g_epoch, s, 0 }; conn_send2(c, W_GONE, g, 12, NULL, 0); }
        conn_push(c);
    }
    for (int s = 1; s < g_nseats; s++) if (left[s] != ~0u) g_gone[s] = 0;
    LeaveCriticalSection(&g_lk);
    free(p);
    fprintf(stderr, "[net] state %u: %u bytes to %d, %lu ms\n", g_epoch, n, players, GetTickCount() - t0);
}
static void mission_seen(void);
static void take_state(void) {
    static uint32_t seen = ~0u, village;   /* the mission, and whose, that this player was looking at */
    uint32_t view[6];
    int was = net_live;
    FILE* f;
    int ok = 0;
    EnterCriticalSection(&g_lk);
    uint8_t* p = g_state; size_t n = g_state_n;
    int nseats = g_in.nseats, mode = g_in.mode, me = g_in.me, speed = g_in.speed;
    uint32_t epoch = g_in.epoch;
    g_state = NULL; g_in.ready = 0;
    LeaveCriticalSection(&g_lk);
    if (p && (f = fopen(tmp_path(), "wb"))) { ok = fwrite(p, 1, n, f) == n; ok &= !fclose(f); }
    free(p);
    if (!g_ui_seed) g_ui_seed = 12345;
    for (int i = 0; i < 6; i++) view[i] = MEM32(k_view[i]);
    net_live = 0;
    battle_seen_keep();
    ok = ok && state_load(tmp_path());
    DeleteFileA(tmp_path());
    if (!ok) { net_say("The host's game could not be opened."); net_leave(); return; }
    EnterCriticalSection(&g_lk);
    if (g_epoch != epoch) { LeaveCriticalSection(&g_lk); return; }     /* another one is on its way already */
    g_hold = 0;
    g_nseats = nseats; g_mode = mode; g_me = me; net_speed = speed; g_people = g_in.people;
    memcpy(g_village, g_in.village, sizeof g_village);
    /* what came in after the state is already in the ring: keep it */
    static Order keep[NET_SEATS][RING];
    uint32_t gone[NET_SEATS];
    memcpy(keep, g_ring, sizeof keep); memcpy(gone, g_gone, sizeof gone);
    begin(epoch);
    outline_lift();                       /* the host's */
    for (int s = 0; s < NET_SEATS; s++) { if (s != g_me) memcpy(g_ring[s], keep[s], sizeof keep[s]); g_gone[s] = gone[s]; }
    LeaveCriticalSection(&g_lk);
    if (was && seen == MEM8(0x5E5CC3) && village == net_me) for (int i = 0; i < 6; i++) MEM32(k_view[i]) = view[i];
    else look_home((int)net_me);
    if (battle_on() && !(was && seen == MEM8(0x5E5CC3) && village == net_me)) field_shown();
    battle_seen_back();
    if (battle_on()) { MEM32(BLOCK(net_me) + 0x44) = 1; guest(bb_build_list, BLOCK(net_me), 0, NULL); }      /* it was the computer's till now */
    seen = MEM8(0x5E5CC3); village = net_me;
    mission_seen();
    fprintf(stderr, "[net] in the game: seat %d of %d, village %u\n", g_me, g_nseats, net_me);
}

/* The game's own list of messages at the top of the map (sub_0041DE40). */
void net_line(const char* s) {
    uint32_t o = 0x662C98u, i = MEM32(o + 0x824) & 7;
    char* to = (char*)PTR(o + i * 0x104);
    strncpy(to, s, 90); to[90] = 0;
    MEM32(o + i * 0x104 + 0x100) = MEM32(0x484740);
    MEM32(o + 0x824) = i = (i + 1) & 7;
    if (MEM32(o + 0x820) == i) MEM32(o + 0x820) = (i + 1) & 7;
}

static int found(int p, const char* whose);
static uint32_t villagers(uint32_t p);
static uint32_t g_steps;       /* the next mission is loaded inside the same loop: the count of steps begins again */

static void mission_seen(void) { g_steps = MEM32(0x4842C4); }
static void survey(void) {
    static uint32_t m;
    static DWORD at;
    if (MEM32(G_MODE) != 2) return;
    if (m != MEM8(0x5E5CC3)) { m = MEM8(0x5E5CC3); at = GetTickCount(); }
    if (!at || GetTickCount() - at < 3000) return;
    at = 0;
    if (g_net_log > 1) for (int p = 1; p < 4; p++) if (!villagers(p) && !flag_of(p)) found(p, "Test");
    const uint8_t* o = objects();
    for (int p = 0; p < 5; p++) {
        int all = 0, fx = -1, fy = -1;
        for (int i = 0; i < NOBJ; i++) { const uint8_t* q = o + i * OBJSIZE; if (*(uint32_t*)q && q[0xF7] == p) { all++; if (q[0xD4] == 98) { fx = q[0xD8]; fy = q[0xD9]; } } }
        fprintf(stderr, "[survey] %u village %d: person %u, %u villagers, %u creatures, %d things, flag %d,%d, gold %d\n", m, p, MEM32(BLOCK(p) + 0x44), MEM16(BLOCK(p) + 0x7E + 206), MEM16(BLOCK(p) + 0x7E + 208), all, fx, fy, (int)MEM32(BLOCK(p) + 0x4A));
    }
}
void net_main_loop(void) {
    static DWORD told;
    if (g_net_log) survey();
    if (!net_on) return;
    if (g_stop == 2) { net_say("You are playing on alone."); net_leave(); return; }
    int mission = MEM32(G_MODE) == 2;
    int going = MEM32(G_MODE) == 2 ? 1 : MEM32(G_MODE) == 1 ? 0 : g_running;
    if (net_on == NET_HOST && going != g_running) {      /* the host has begun something, or is back at the title: so are all */
        g_running = going;
        if (!going && net_live) alone();
        EnterCriticalSection(&g_lk);
        if (!going) {
            g_want_state = 0;
            for (int s = 1; s < NET_SEATS; s++) { int held = 0; for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in && g_c[i].seat == s) held = 1; if (!held) g_seat_name[s][0] = 0; }
        }
        lobby_send();
        LeaveCriticalSection(&g_lk);
    }
    if (net_on == NET_JOIN && net_live && g_told && !g_lobby.running) {
        if (!going) { alone(); g_over = 0; }
        else if (!g_over) { net_line("The host is back at the title"); net_ending(); field_leave(); }
    }
    EnterCriticalSection(&g_lk);
    int join = net_on == NET_JOIN, in = join && g_in.ready, want = !join && mission && (g_want_state || g_drifted);
    int drifted = g_drifted, anyone = 0;
    for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in) anyone = 1;
    if (mission && (g_new_world || MEM32(0x4842C4) < g_steps)) {
        g_new_world = 0;
        if (net_live) fprintf(stderr, "[net] another mission: %u\n", MEM8(0x5E5CC3));
        memset(g_has, 0, sizeof g_has);
        if (!join) want = g_want_state = 1;
        else if (net_live && !g_hold) { g_hold = 1; strcpy(g_status, "Waiting for the host to begin the mission"); }
    }
    if (mission) mission_seen();
    if (mission && g_nlines) { for (int i = 0; i < g_nlines; i++) net_line(g_lines[i]); g_nlines = 0; }
    if (!join && !anyone) g_want_state = g_drifted = 0;
    LeaveCriticalSection(&g_lk);
    if (!join && drifted && anyone) { g_resyncs++; net_say("Putting everybody back in step."); }
    if (want && anyone) share_state();
    else if (!join && !anyone && net_live) { alone(); net_say("You are playing on alone."); }
    if (in) take_state();
    if (net_on == NET_JOIN && net_live && MEM32(G_MODE) == 1 && g_over) alone();
    if (net_on == NET_JOIN && net_live && MEM32(G_MODE) == 1) { net_say("You left the game."); net_leave(); return; }
    if (net_live && MEM32(0x4843E4)) { MEM32(0x4843E4) = 0; net_line("There is no pause while others play"); }      /* the label only */
    if (net_live) { MEM32(G_CHEATS) = 0; MEM8(0x4843E8) = 0; MEM8(HOME) = (uint8_t)net_me; }
    if (net_live && g_missing >= 0 && GetTickCount() - g_missing_since > 1500 && GetTickCount() - told > 8000) {
        told = GetTickCount();
        if (g_missing != g_me) net_line(net_status());
    }
}

/* ------------------------------------------------------ the network thread */

static void set_status(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    EnterCriticalSection(&g_lk);
    _vsnprintf(g_status, sizeof g_status - 1, fmt, a);
    LeaveCriticalSection(&g_lk);
    va_end(a);
}
const char* net_status(void) {
    static char s[160];
    if (!net_on) return NULL;
    EnterCriticalSection(&g_lk);
    int n = 0, up = -1;
    const char* who = NULL;
    for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in) {
        n++;
        if (net_on == NET_HOST && g_c[i].out_n - g_c[i].out_at > 200000) { up = (int)((g_c[i].out_n - g_c[i].out_at) >> 10); who = g_c[i].name; }
    }
    if (net_on == NET_JOIN && g_state && g_state_size) sprintf(s, "Receiving the game: %d%%", (int)(g_state_n * 100.0 / g_state_size));
    else if (up >= 0) sprintf(s, "Sending the game to %s: %d.%d MB to go", who, up / 1024, up % 1024 * 10 / 1024);
    else if (net_live && !g_hold && g_missing >= 0 && g_missing != g_me && GetTickCount() - g_missing_since > 700) sprintf(s, "Waiting for %s", g_seat_name[g_missing][0] ? g_seat_name[g_missing] : "a player");
    else if (net_live && !g_hold) sprintf(s, "Playing together: %d players", 1 + (net_on == NET_HOST ? n : g_nseats - 1));
    else if (net_on == NET_HOST && !n) strcpy(s, "Hosting: nobody has joined yet");
    else strcpy(s, g_status);
    LeaveCriticalSection(&g_lk);
    return s;
}
int net_players(char out[NET_SEATS][40]) {
    int n = 0;
    memset(out, 0, NET_SEATS * 40);
    if (!net_on) return 0;
    EnterCriticalSection(&g_lk);
    if (net_on == NET_HOST) {
        sprintf(out[0], "%s (you)", g_name); n = 1;
        for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in && g_c[i].seat > 0) { sprintf(out[g_c[i].seat], "%s, %d ms", g_c[i].name, g_c[i].ping); n++; }
    } else if (net_live) for (int s = 0; s < g_nseats; s++) if (g_turn < g_gone[s]) { sprintf(out[s], "%s%s", g_seat_name[s], s == g_me ? " (you)" : ""); n++; }
    LeaveCriticalSection(&g_lk);
    return n;
}

static void key_of(const uint8_t* nonce, const char* password, uint8_t out[32]) {
    uint8_t in[16 + 40] = { 0 };
    memcpy(in, nonce, 16);
    strncpy((char*)in + 16, password, 39);
    memset(out, 0, 32);
    BCryptHash(BCRYPT_SHA256_ALG_HANDLE, NULL, 0, in, sizeof in, out, 32);
}
typedef struct { char magic[4]; uint32_t build; uint8_t key[32]; char name[24]; } Hello;

static void tune(SOCKET s) {
    BOOL on = TRUE;
    u_long nb = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char*)&on, sizeof on);
    ioctlsocket(s, FIONBIO, &nb);
}
static void conn_close(Conn* c) {
    if (!c->used) return;
    closesocket(c->s);
    free(c->out); free(c->rx);
    memset(c, 0, sizeof *c);
}
static void player_left(Conn* c, const char* how) {     /* the host's: its orders end where they end, for all alike */
    int s = c->seat, was_in = c->in;
    char name[24];
    strcpy(name, c->name);
    conn_close(c);
    if (!was_in) return;
    if (!g_running && s > 0) g_seat_name[s][0] = 0;
    lobby_send();
    if (net_live && s > 0) {
        uint32_t t = g_turn;
        while (g_ring[s][t % RING].turn == t + 1) t++;
        g_gone[s] = t;
        uint32_t g[3] = { g_epoch, (uint32_t)s, t };
        to_all(W_GONE, g, 12, NULL);
    }
    net_say("%s %s", name, how);
    char line[80];
    _snprintf(line, sizeof line - 1, "%s %s", name, how); line[79] = 0;
    to_all(W_CHAT, line, (uint32_t)strlen(line), NULL);
}
static void refuse(Conn* c, const char* why) {
    conn_send(c, W_NO, why, (uint32_t)strlen(why));
    fprintf(stderr, "[net] %s refused: %s\n", c->from, why);
    c->said_bye = 1; c->since = GetTickCount();
}
/* How far ahead orders are sent: long enough for the slowest pair's way through
 * the host. Each copy may use its own; the host sets one for all. */
static void set_delay(void) {
    int a = 0, b = 0;
    for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in) { int p = g_c[i].ping; if (p > a) { b = a; a = p; } else if (p > b) b = p; }
    int ms = (a + b) / 2 + 25, turn = 56 * 100 / (g_opt.speed ? g_opt.speed : 100), d = ms / (turn > 0 ? turn : 1) + 2;
    d = d < 2 ? 2 : d > 40 ? 40 : d;
    if (d > g_delay || d < g_delay - 1) { uint8_t v = (uint8_t)d; g_delay = d; to_all(W_DELAY, &v, 1, NULL); }
}
static void host_got(Conn* c, int type, const uint8_t* p, uint32_t n) {
    if (!c->in) {
        Hello h;
        uint8_t key[32];
        if (type != W_HELLO || n != sizeof h) { player_left(c, ""); return; }
        memcpy(&h, p, sizeof h);
        clean_text(h.name, sizeof h.name);
        key_of(c->nonce, g_password, key);
        for (int i = 0; i < MAXCONN; i++)     /* the same player, back before the old connection was given up */
            if (g_c[i].used && g_c[i].in && !memcmp(key, h.key, 32) && !strcmp(g_c[i].name, h.name) && GetTickCount() - g_c[i].heard > 3000) player_left(&g_c[i], "lost the connection");
        int players = 1;
        for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in) players++;
        if (memcmp(h.magic, "BBN1", 4) || h.build != g_build) { refuse(c, "The host has another version of this program."); return; }
        if (memcmp(key, h.key, 32)) { refuse(c, "The password is not right."); return; }
        if (players >= NET_SEATS) { refuse(c, "The game is full."); return; }
        strcpy(c->name, h.name[0] ? h.name : "Player");
        int seat = -1;
        if (g_mode == NET_BATTLE && !g_running) {
            for (int s = NET_SEATS - 1; s > 0; s--) if (g_lobby.set.who[s] == B_OPEN && !g_seat_name[s][0]) seat = s;
            if (seat < 0) { refuse(c, "No village is open for you."); return; }
            strcpy(g_seat_name[seat], c->name);
        } else if (g_running && battle_on()) {
            int free_ = 0;
            for (int s = 1; s < NET_SEATS; s++) {
                int held = 0;
                for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in && g_c[i].seat == s) held = 1;
                if (!held && battle_lives(s)) free_++;
            }
            for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in && g_c[i].seat < 0) free_--;
            if (free_ <= 0) { refuse(c, "The battle has begun, and no village is free."); return; }
        }
        c->in = 1; c->seat = seat; g_want_state = 1;
        conn_send(c, W_WAIT, NULL, 0);
        lobby_send();
        net_say("%s is joining", c->name);
        return;
    }
    if (type == W_ORDER) {
        WireOrder w;
        if (n > sizeof w || c->seat <= 0) return;
        memset(&w, 0, sizeof w);
        memcpy(&w, p, n);
        if (!order_ok(&w, n)) { fprintf(stderr, "[net] a wrong order from %s (type %u)\n", c->name, w.cmd[0]); player_left(c, "was cut off"); return; }
        if (w.epoch != g_epoch) return;
        if (w.turn >= g_turn + RING - 8) { player_left(c, "was cut off"); return; }
        w.seat = (uint8_t)c->seat;
        w.cmd[4] = g_village[c->seat];
        order_in(&w);
        to_all(W_ORDER, &w, n, c);
    } else if (type == W_CHAT && n && n < 90) {
        char s[120], t[90] = { 0 };
        memcpy(t, p, n);
        clean_text(t, sizeof t);
        _snprintf(s, sizeof s - 1, "%s: %s", c->name, t); s[119] = 0;
        net_say("%s", s);
        heard(s);
        to_all(W_CHAT, s, (uint32_t)min(strlen(s), 100), NULL);
    } else if (type == W_RESYNC) g_want_state = 1;
    else if (type == W_BYE) player_left(c, "has left");
}
static void join_got(Conn* c, int type, const uint8_t* p, uint32_t n) {
    if (type == W_NONCE && n == 16) {
        Hello h;
        memset(&h, 0, sizeof h);
        memcpy(h.magic, "BBN1", 4); h.build = g_build;
        key_of(p, g_password, h.key);
        strcpy(h.name, g_name);
        conn_send(c, W_HELLO, &h, sizeof h);
    } else if (type == W_NO) {
        char s[100] = { 0 };
        memcpy(s, p, min(n, 99));
        clean_text(s, sizeof s);
        fprintf(stderr, "[net] refused: %s\n", s);
        netui_note(s);
        g_retry = 0; c->said_bye = 2;
    } else if (type == W_WAIT) { c->in = 1; g_retry = 1; set_status("Joined. Waiting for the host to be in a mission"); }
    else if (type == W_STATE && n == sizeof(WireState)) {
        WireState w;
        memcpy(&w, p, sizeof w);
        free(g_state);
        g_state = NULL; g_state_n = 0; g_state_size = 0; g_in.ready = 0;
        if (w.size > (64u << 20) || !w.nseats || w.nseats > NET_SEATS || w.me >= w.nseats || w.mode > NET_BATTLE || !w.speed4) return;
        for (int s = 0; s < NET_SEATS; s++) if (w.village[s] > 3) return;
        g_state = (uint8_t*)malloc(w.size);
        if (!g_state) return;
        g_state_size = w.size;
        g_in.epoch = w.epoch; g_in.sum = w.sum; g_in.nseats = w.nseats; g_in.mode = w.mode; g_in.me = w.me; g_in.people = w.people | 1; g_in.speed = w.speed4 * 4;
        memcpy(g_in.village, w.village, sizeof w.village);
        for (int s = 0; s < NET_SEATS; s++) { memcpy(g_seat_name[s], w.name[s], 24); clean_text(g_seat_name[s], 24); }
        /* from here on orders are for the new state; the game stops where it is until that is in */
        g_hold = 1;
        g_epoch = w.epoch; g_turn = 0;
        memset(g_ring, 0, sizeof g_ring);
        for (int s = 0; s < NET_SEATS; s++) g_gone[s] = ~0u;
    } else if (type == W_DATA && g_state && n <= g_state_size - g_state_n) { memcpy(g_state + g_state_n, p, n); g_state_n += n; }
    else if (type == W_END && g_state) {
        if (g_state_n == g_state_size && fnv(2166136261u, g_state, g_state_n) == g_in.sum) g_in.ready = 1;
        else { free(g_state); g_state = NULL; conn_send(c, W_RESYNC, NULL, 0); }
    } else if (type == W_ORDER) {
        WireOrder w;
        if (n > sizeof w) return;
        memset(&w, 0, sizeof w);
        memcpy(&w, p, n);
        if (order_ok(&w, n) && w.seat != (net_live ? g_me : g_in.me)) order_in(&w);
    } else if (type == W_GONE && n == 12) {
        uint32_t g[3];
        memcpy(g, p, 12);
        if (g[0] == g_epoch && g[1] < NET_SEATS) g_gone[g[1]] = g[2];
    } else if (type == W_LOBBY && n == sizeof(Lobby)) {
        Lobby l;
        memcpy(&l, p, sizeof l);
        if (l.mode > NET_BATTLE || l.me >= NET_SEATS || !battle_ok(&l.set)) return;
        for (int s = 0; s < NET_SEATS; s++) clean_text(l.name[s], 24);
        g_lobby = l;
        InterlockedExchange(&g_told, 1);
        InterlockedIncrement(&g_changes);
    } else if (type == W_CHAT && n && n < 119) {
        char s[120] = { 0 };
        memcpy(s, p, n);
        clean_text(s, sizeof s);
        net_say("%s", s);
        heard(s);
    } else if (type == W_DELAY && n == 1) g_delay = p[0] < 2 ? 2 : p[0] > 60 ? 60 : p[0];
    else if (type == W_SPEED && n == 1 && p[0]) net_speed = p[0] * 4;
    else if (type == W_BYE) { g_retry = 0; c->said_bye = 2; netui_note("The host has ended the game together."); }
}
static void conn_read(Conn* c) {
    uint32_t cap = net_on == NET_HOST ? 1024 : CHUNK + 1024;
    for (int turns = 0; turns < 64 && c->used; turns++) {
        if (c->rx_cap < cap * 2) { c->rx = (uint8_t*)realloc(c->rx, cap * 2); c->rx_cap = cap * 2; if (!c->rx) { c->heard = GetTickCount() - 1000000; return; } }
        int n = recv(c->s, (char*)c->rx + c->rx_n, (int)(c->rx_cap - c->rx_n), 0);
        if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK) return;
        if (n <= 0) { c->heard = GetTickCount() - 1000000; return; }
        c->rx_n += n; c->heard = GetTickCount();
        size_t at = 0;
        while (c->used && c->rx_n - at >= 5) {
            uint32_t len;
            memcpy(&len, c->rx + at, 4);
            int type = c->rx[at + 4];
            if (len > cap) { c->heard = GetTickCount() - 1000000; return; }
            if (c->rx_n - at < 5 + len) break;
            const uint8_t* p = c->rx + at + 5;
            at += 5 + len;
            if (c->said_bye) continue;
            if (type == W_PING && len == 4) conn_send(c, W_PONG, p, 4);
            else if (type == W_PONG && len == 4) { DWORD t; memcpy(&t, p, 4); int ms = (int)(GetTickCount() - t); if (ms >= 0 && ms < 60000) c->ping = c->ping ? (c->ping * 3 + ms) / 4 : ms + 1; }
            else if (net_on == NET_HOST) host_got(c, type, p, len);
            else join_got(c, type, p, len);
        }
        if (!c->used) return;
        memmove(c->rx, c->rx + at, c->rx_n - at);
        c->rx_n -= at;
    }
}
static SOCKET dial(void) {                /* "name", "name:port", "1.2.3.4:port" or "[v6]:port" */
    char host[128], port[16];
    strcpy(host, g_address);
    sprintf(port, "%d", NET_PORT);
    char *b = strchr(host, ']'), *colon = b ? strchr(b, ':') : strchr(host, ':');
    if (!b && colon && strchr(colon + 1, ':')) colon = NULL;          /* a bare v6 address */
    if (colon) { strncpy(port, colon + 1, 15); port[15] = 0; *colon = 0; }
    char* h = host;
    if (*h == '[') { h++; h[strcspn(h, "]")] = 0; }
    struct addrinfo hint = { 0 }, *list = NULL;
    hint.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(h, port, &hint, &list)) return INVALID_SOCKET;
    SOCKET s = INVALID_SOCKET;
    for (struct addrinfo* a = list; a && s == INVALID_SOCKET && !g_stop; a = a->ai_next) {
        SOCKET t = socket(a->ai_family, SOCK_STREAM, 0);
        if (t == INVALID_SOCKET) continue;
        tune(t);
        connect(t, a->ai_addr, (int)a->ai_addrlen);
        for (int i = 0; i < 40 && !g_stop; i++) {
            fd_set w, e;
            struct timeval tv = { 0, 200000 };
            FD_ZERO(&w); FD_SET(t, &w); FD_ZERO(&e); FD_SET(t, &e);
            int r = select(0, NULL, &w, &e, &tv);
            if (r > 0) { if (FD_ISSET(t, &w)) s = t; break; }
        }
        if (s != t) closesocket(t);
    }
    freeaddrinfo(list);
    return s;
}
static void conn_new(Conn* c, SOCKET s) {
    memset(c, 0, sizeof *c);
    c->s = s; c->used = 1; c->seat = -1;
    c->since = c->heard = GetTickCount();
    tune(s);
}
static DWORD WINAPI net_thread(LPVOID unused) {
    DWORD lost = 0;
    (void)unused;
    while (!g_stop) {
        if (net_on == NET_JOIN && !g_c[0].used) {
            if (g_retry == 2) Sleep(1000);
            SOCKET s = dial();
            if (g_stop) { if (s != INVALID_SOCKET) closesocket(s); break; }
            if (s == INVALID_SOCKET) {
                if (!g_retry || (lost && GetTickCount() - lost > 90000)) {
                    netui_note(g_retry ? "The connection was lost." : "No game was found at that address.");
                    fprintf(stderr, "[net] no connection to %s\n", g_address);
                    InterlockedExchange(&g_stop, 2);
                    break;
                }
                Sleep(1000);
                continue;
            }
            EnterCriticalSection(&g_lk); conn_new(&g_c[0], s); LeaveCriticalSection(&g_lk);
            set_status("Joining");
        }
        fd_set r, w;
        struct timeval tv = { 0, 15000 };
        int nw = 0, nr = 0;
        FD_ZERO(&r); FD_ZERO(&w);
        EnterCriticalSection(&g_lk);
        if (g_listen != INVALID_SOCKET) { FD_SET(g_listen, &r); nr++; }
        for (int i = 0; i < MAXCONN; i++) if (g_c[i].used) { FD_SET(g_c[i].s, &r); nr++; if (g_c[i].out_n > g_c[i].out_at) { FD_SET(g_c[i].s, &w); nw++; } }
        LeaveCriticalSection(&g_lk);
        if (!nr) { Sleep(15); continue; }
        if (select(0, &r, nw ? &w : NULL, NULL, &tv) < 0) Sleep(5);
        EnterCriticalSection(&g_lk);
        DWORD now = GetTickCount();
        if (g_listen != INVALID_SOCKET && FD_ISSET(g_listen, &r)) {
            struct sockaddr_storage a;
            int n = sizeof a, k = 0;
            SOCKET s = accept(g_listen, (struct sockaddr*)&a, &n);
            while (k < MAXCONN && g_c[k].used) k++;
            if (s != INVALID_SOCKET && k == MAXCONN) closesocket(s);
            else if (s != INVALID_SOCKET) {
                conn_new(&g_c[k], s);
                getnameinfo((struct sockaddr*)&a, n, g_c[k].from, sizeof g_c[k].from, NULL, 0, NI_NUMERICHOST);
                BCryptGenRandom(NULL, g_c[k].nonce, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
                conn_send(&g_c[k], W_NONCE, g_c[k].nonce, 16);
            }
        }
        for (int i = 0; i < MAXCONN; i++) {
            Conn* c = &g_c[i];
            if (!c->used) continue;
            conn_push(c);
            if (FD_ISSET(c->s, &r)) conn_read(c);
            if (!c->used) continue;
            if (now - c->pinged > 1000 && !c->said_bye) { c->pinged = now; conn_send(c, W_PING, &now, 4); }
            int dead = now - c->heard > 20000 && (int)(now - c->heard) > 0, bye = c->said_bye == 2 || (c->said_bye && now - c->since > 1000);
            if (net_on == NET_HOST) {
                if (!c->in && now - c->since > 10000) dead = 1;
                if (bye || (dead && !c->in)) conn_close(c);
                else if (dead) player_left(c, "lost the connection");
            } else if (dead || bye) {
                conn_close(c);
                g_hold = 1;               /* the main loop gives the game back if this is the end */
                if (!g_retry || bye) InterlockedExchange(&g_stop, 2);
                else if (g_retry == 1) { lost = now; g_retry = 2; strcpy(g_status, "The connection was lost: trying again"); line_add("The connection was lost. Trying again."); }
            }
        }
        if (net_on == NET_JOIN && g_c[0].in) lost = 0;
        if (net_on == NET_HOST) { static DWORD d; if (now - d > 2000) { d = now; set_delay(); static int sp; if (sp != g_opt.speed) { uint8_t v = (uint8_t)((sp = g_opt.speed) / 4); to_all(W_SPEED, &v, 1, NULL); } } }
        LeaveCriticalSection(&g_lk);
    }
    return 0;
}

/* ------------------------------------------------------------- from the menu */

static void init_once(void) {
    static int done;
    if (done) return;
    done = 1;
    WSADATA d;
    InitializeCriticalSection(&g_lk);
    WSAStartup(MAKEWORD(2, 2), &d);
    g_build = fnv(2166136261u, (const uint8_t*)BB_BUILD, sizeof BB_BUILD - 1);
}
static void start(int on, const char* name, const char* password) {
    memset(g_seat_name, 0, sizeof g_seat_name);
    strncpy(g_name, name && *name ? name : "Player", sizeof g_name - 1); clean_text(g_name, sizeof g_name);
    memset(g_password, 0, sizeof g_password); strncpy(g_password, password ? password : "", sizeof g_password - 1);
    g_stop = 0; g_retry = 0; g_want_state = 0; g_drifted = 0; g_hold = 0; g_in.ready = 0; g_delay = 4;
    g_status[0] = 0; g_running = 0; g_told = 0; g_people = 1;
    InterlockedIncrement(&g_changes);
    net_on = on;
    g_thread = CreateThread(NULL, 0, net_thread, NULL, 0, NULL);
}
int net_host(int port, int mode, const char* name, const char* password, int only_here) {
    init_once();
    net_leave();
    struct sockaddr_in6 a = { 0 };
    DWORD off = 0;
    a.sin6_family = AF_INET6; a.sin6_port = htons((u_short)port); a.sin6_addr = in6addr_any;
    SOCKET s = socket(AF_INET6, SOCK_STREAM, 0);
    if (s != INVALID_SOCKET) setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, (char*)&off, sizeof off);
    if (s == INVALID_SOCKET || only_here || bind(s, (struct sockaddr*)&a, sizeof a)) {      /* no v6 on this PC */
        struct sockaddr_in b = { 0 };
        if (s != INVALID_SOCKET) closesocket(s);
        b.sin_family = AF_INET; b.sin_port = htons((u_short)port); b.sin_addr.s_addr = htonl(only_here ? INADDR_LOOPBACK : INADDR_ANY);
        s = socket(AF_INET, SOCK_STREAM, 0);
        if (s == INVALID_SOCKET || bind(s, (struct sockaddr*)&b, sizeof b)) { if (s != INVALID_SOCKET) closesocket(s); fprintf(stderr, "[net] port %d is taken\n", port); return 0; }
    }
    if (listen(s, 4)) { closesocket(s); return 0; }
    g_listen = s; g_mode = mode; g_me = 0; g_nseats = 1;
    start(NET_HOST, name, password);
    fprintf(stderr, "[net] hosting on port %d\n", port);
    return 1;
}
int net_join(const char* address, const char* name, const char* password) {
    init_once();
    net_leave();
    strncpy(g_address, address, sizeof g_address - 1);
    start(NET_JOIN, name, password);
    set_status("Looking for %s", g_address);
    return 1;
}
void net_leave(void) {                    /* on the game's thread */
    if (!net_on) return;
    EnterCriticalSection(&g_lk);
    for (int i = 0; i < MAXCONN; i++) if (g_c[i].used) conn_send(&g_c[i], W_BYE, NULL, 0);
    LeaveCriticalSection(&g_lk);
    InterlockedExchange(&g_stop, 1);
    if (g_thread) { WaitForSingleObject(g_thread, INFINITE); CloseHandle(g_thread); g_thread = NULL; }
    if (g_listen != INVALID_SOCKET) { closesocket(g_listen); g_listen = INVALID_SOCKET; }
    for (int i = 0; i < MAXCONN; i++) conn_close(&g_c[i]);
    free(g_state); g_state = NULL; g_in.ready = 0;
    net_on = NET_OFF;
    alone();
    router_close();
}
void net_goodbye(void) {
    if (!net_on) return;
    EnterCriticalSection(&g_lk);
    for (int i = 0; i < MAXCONN; i++) if (g_c[i].used) { conn_send(&g_c[i], W_BYE, NULL, 0); shutdown(g_c[i].s, SD_SEND); }
    LeaveCriticalSection(&g_lk);
    router_close();
}
/* ------------------------------------------------------ before a battle */

BattleSet* net_set(void) { return &g_lobby.set; }
void net_set_changed(void) { if (net_on != NET_HOST) return; EnterCriticalSection(&g_lk); lobby_send(); LeaveCriticalSection(&g_lk); }
int net_lobby(void) { return !net_on ? 0 : net_on == NET_HOST ? (g_mode == NET_BATTLE ? 1 : 2) : g_told ? (g_lobby.mode == NET_BATTLE ? 1 : 2) : 3; }
int net_changes(void) { return (int)g_changes; }
int net_mode(void) { return g_mode; }
int net_my_seat(void) { return net_on == NET_HOST ? 0 : g_lobby.me; }
const char* net_seat(int s) { return net_on == NET_HOST ? (s ? g_seat_name[s] : g_name) : g_lobby.name[s]; }
static const char* as_it_is(BattleSet* s, char name[4][24]) {     /* the set with the people who are there now */
    EnterCriticalSection(&g_lk);
    *s = g_lobby.set;
    battle_teams(s);
    memset(name, 0, 96);
    for (int p = 0; p < NET_SEATS; p++) {
        int here = !p;
        for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in && p && g_c[i].seat == p) here = 1;
        if (here) { s->who[p] = B_PERSON; strcpy(name[p], net_seat(p)); } else if (s->who[p] == B_PERSON) s->who[p] = B_OPEN;
    }
    LeaveCriticalSection(&g_lk);
    return battle_fault(s);
}
void net_start(void) {
    BattleSet s;
    char name[4][24];
    const char* no = as_it_is(&s, name);
    if (no) { netui_note(no); return; }
    s.seed = g_quick_seed ? (uint32_t)abs(g_quick_seed) : GetTickCount();
    if (g_quick_seed) s.map[0] = 0;
    battle_start(&s, name);
    ui_map_used();
    EnterCriticalSection(&g_lk); g_want_state = 0; g_steps = 0; g_new_world = 0; memset(g_has, 0, sizeof g_has); LeaveCriticalSection(&g_lk);      /* once it has begun (bb_net_mission) */
}
void net_again(void) {
    BattleSet s;
    char name[4][24];
    if (net_on != NET_HOST || as_it_is(&s, name)) { battle_again(); return; }
    s.seed = GetTickCount();
    strcpy(s.map, battle_set()->map);     /* the same land once more */
    battle_begin(&s, name);
}

/* For a while after another player wrote, there are buttons to answer with. */
static volatile DWORD g_heard;
static void heard(const char* s) {        /* one's own words come back from the host */
    size_t n = strlen(g_name);
    if (strncmp(s, g_name, n) || s[n] != ':') g_heard = GetTickCount() | 1;
}
int net_asked(void) { return net_live && g_heard && GetTickCount() - g_heard < 20000; }
void net_answer(int which) {
    g_heard = 0;
    if (which == 2) netui_chat();
    else net_chat(which ? "No" : "Yes");
}
void net_chat(const char* text) {
    if (!net_on || !*text) return;
    char s[120];
    EnterCriticalSection(&g_lk);
    if (net_on == NET_HOST) { _snprintf(s, 100, "%s: %.80s", g_name, text); s[99] = 0; clean_text(s, 100); line_add(s); to_all(W_CHAT, s, (uint32_t)strlen(s), NULL); }
    else { strncpy(s, text, 80); s[80] = 0; conn_send(&g_c[0], W_CHAT, s, (uint32_t)strlen(s)); }
    LeaveCriticalSection(&g_lk);
}
void net_drop(int seat) {
    if (net_on != NET_HOST) return;
    EnterCriticalSection(&g_lk);
    for (int i = 0; i < MAXCONN; i++) if (g_c[i].used && g_c[i].in && g_c[i].seat == seat) { conn_send(&g_c[i], W_BYE, NULL, 0); player_left(&g_c[i], "was removed"); }
    LeaveCriticalSection(&g_lk);
}
