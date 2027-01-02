/*
 * Beasts & Bumpkins - what the host's files share.
 *
 * Everything the game can hold a pointer to, or that a save state needs, lives
 * at a fixed address: the image at 0x00400000, the first guest stack just
 * below BB_ARENA, and BB_ARENA itself (the game's heap, the DirectDraw
 * surfaces, and `hs`, the host's own part of the game's state). So a save
 * state is a copy of those three plus the registers (state.c).
 */
#ifndef BB_H
#define BB_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include "native32.h"

#define BB_BASE       0x00400000u
#define BB_ARENA      0x20000000u
#define BB_ARENA_SIZE 0x06000000u        /* 96 MB */
#define BB_STACK_SIZE 0x00400000u        /* the guest stack, ending at BB_ARENA */

#define ARG(n) MEM32(g_esp + 4 + 4 * (n))
#define RET(v, nargs) do { uint32_t _v = (uint32_t)(v); g_esp += 4 + 4 * (nargs); g_eax = _v; } while (0)
#define PTR(va) ((void*)(uintptr_t)(va))
#define VA(p) ((uint32_t)(uintptr_t)(p))

/* game variables the host reads or sets (found with tools/bbdis.py) */
#define G_HWND      0x005CD7C4u          /* the window, and its copy in the display object */
#define G_HWND2     0x004EEBF4u
#define G_LANGUAGE  0x00484264u
#define G_MODE      0x0048426Cu          /* 0 loading, 1 title, 2 a mission */
#define G_CHEATS    0x004842A0u

typedef struct {                          /* a file the game has open */
    int      used;
    uint32_t access, share, pos;
    char     path[200];
} bb_file;

typedef struct {                          /* a QMixer channel */
    int      open, playing, paused;
    uint32_t data, bytes, rate, bits;     /* the sample, in guest memory */
    uint32_t loops;                       /* plays left after this one; 0xFFFF for ever */
    double   pos, freq;                   /* in samples; in Hz */
    int      volume, azimuth;             /* 0..32767; -90 left .. 90 right */
} bb_chan;
#define BB_CHANS 8

#define HS_VERSION 1                      /* bump it when bb_state changes: old states are refused */
typedef struct {
    uint32_t version, brk;                /* the arena's high-water mark */
    uint32_t freelist[256];
    struct { uint32_t at, size; int used; } vmem[64];
    double   vtime;                       /* the game's clock, ms */
    /* DirectDraw */
    void    *dd_vt[24], *surf_vt[40], *pal_vt[8];
    uint32_t primary;
    int      mode_w, mode_h, mode_bpp;
    /* sound */
    bb_chan  ch[BB_CHANS];
    uint32_t mix_options;
    int      track;                       /* CD track playing, 0 none */
    uint32_t track_pos;                   /* in 44.1 kHz frames */
    bb_file  file[32];
} bb_state;
#define hs ((bb_state*)(uintptr_t)BB_ARENA)

/* what the player set (host.c; [game] in the ini) */
typedef struct {
    int speed;                            /* percent */
    int music, sfx;                       /* volume, percent */
    int alarm;                            /* a bell when the village is attacked */
    int background;                       /* keep running when not in front */
    int confine;                          /* keep the mouse in the window */
    int cheats, language, skip_intro;
    int mouse;                            /* left chooses, right does; 0: as in 1997 */
    int touch;                            /* the touch controls are shown */
    int groups;                           /* their tabs under the bar */
    int goals;                            /* the objective is unfolded */
    int land;                             /* the small map shows all of it */
    int easy;                             /* the story (easy.c) */
    int tiles;                            /* the build panel: 0 small, 1 big, 2 biggest */
    int width;                            /* of the map; 640 is the original's (dd_view) */
} bb_options;
extern bb_options g_opt;

extern char g_game_dir[MAX_PATH], g_save_dir[MAX_PATH], g_music_dir[MAX_PATH];   /* with a trailing '\' */
extern int  g_headless, g_trace_files, g_trace_dd;
extern HWND g_wnd;

/* mem.c */
int      mem_init(void);
void*    bb_alloc(uint32_t size, int zero);
void     bb_free(void* p);
double   clock_now(void);                 /* the game's clock */
void     clock_resync(void);              /* after a pause or a load */

/* files.c */
void     files_note(void);                /* before a save: where each file is */
void     files_suspend(void);             /* before a load: close what is open */
void     files_resume(void);              /* after it: open what the state had */

/* ddraw.c */
void     dd_refresh(void);                /* the tables of functions, after a load or at start */
void     dd_present(void);
void dd_view(void);
void dd_late(void);
extern uint32_t bb_up;
enum { PACE_COLORS, PACE_SHOW, PACE_PAD, PACE_WAIT, PACE_BLIT, PACE_N };
extern int g_pace;
double pace_ms(void);
void pace_add(int what, double since);
void pace_report(void);
extern int g_check_paths;
void bb_path_report(void);
extern int g_test_tiles, g_test_wizard;
int  dd_view_w(void);
int  dd_side(void);                      /* how far the title's room goes on, on each side of the menu */
double dd_zoom(int way, int x, int y);    /* a step out or in, about this point: how far out it is now */
LPARAM dd_unscale(LPARAM l);
void pace_compose(void);
uint32_t bb_big(uint32_t v);              /* from the screen to the zoomed map */
int  dd_panel(int x, int y, int way);      /* over a build panel wider than the screen: turns it, and says so */
int  dd_day(uint32_t pic);                /* at night: as it is by day, until dd_day_end gets what this gave */
void dd_day_end(uint32_t pic, int was);
int  dd_kept(int i, uint32_t key, int x, int y);                         /* a tile's picture as it was kept; 0: there is none */
void dd_keep(int i, uint32_t key, int x, int y, void (*draw)(int i, int x, int y));      /* draws and keeps it; i < 0 forgets all */
void dd_whole(uint32_t pic, int frame, int x, int y, int w, int h);      /* all of it, made small, on a tile */
void dd_grass(int x, int y, int w, int h);   /* on a tile being drawn */
int  dd_over_land(int x, int y);          /* on the small map */
void opt_land(int whole);                 /* host.c */
void opt_keep(void);                      /* writes the settings down */
void note(const char* s);                 /* a few words in the title bar */
/* easy.c: the easy story */
int  easy_on(void);
int  easy_for(uint32_t p);               /* a person plays p, and it is on */
void easy_begin(void);
void easy_step(void);
void easy_tell(void);
uint32_t bb_cost(uint32_t gold, uint32_t p);
/* options.c: the pages behind OPTIONS */
enum { O_ROOT, O_SOUND, O_SCREEN, O_LANGUAGE, O_CONTROLS, O_DIFFICULTY, O_PAGES };
int  options_line(int page, int i, char* s, int* plain);
void options_step(int page, int i, int way, int round);
int  options_screen(void);
int  options_language(void);
int  options_language_there(int l);
int  ui_step(const MSG* m);               /* ui.c: a key, the wheel or the right button on such a page */
int  ui_options(void);                    /* one of them is up */
void ui_page_fresh(void);
int dd_told(uint8_t order);               /* ddraw.c: have all the chosen this order? */
int  dd_over(int x, int y);               /* on something that lies over the map */
void guest(recomp_func_t fn, uint32_t ecx, int n, const uint32_t* args);   /* one of the game's functions */

/* touch.c, and what it needs of the others */
enum { T_NOWHERE = -2, T_OUTSIDE, T_NONE, T_PAD, T_OUT, T_IN, T_MENU, T_ARMY, T_ATTACK, T_FREE, T_MAN, T_HOME, T_PAUSE, T_SPEED, T_INFO, T_DELETE };
#define WM_FINGER (WM_APP + 77)
extern int touch_attack;
int  touch_on(void);
int  touch_pad(void);
int  touch_pressed(void);
void touch_finger(int id, int what, int x, int y);
int  touch_mouse(const MSG* m, int x, int y);
void touch_tick(void);
int  dd_touch_at(int px, int py, int* cx, int* cy);
void host_point(int x, int y);
void host_button(int right, int down);
void host_key(int vk, int down);
void ui_pinch(int way, int x, int y);
void ui_free(void);
int  ui_tap_orders(void);

/* ui.c */
void ui_key(const MSG* m);
void ui_tick(int x, int y);
void ui_wheel(int delta);
int  ui_asked(void);
uint32_t ui_title_page(void);
const uint32_t* ui_picture(void);         /* the land to come, beside the title's menu, or NULL */
void ui_map_name(const char* s);          /* typed; empty: any */
const char* ui_map(void);
enum { GROUP_PICK, GROUP_SET, GROUP_ADD, GROUP_NEW, GROUPS = 10 };
void ui_groups_clean(void);
void ui_alarm(void);                      /* rings the bell when an attack begins */
void ui_struck(uint32_t victim, uint32_t from);
void ui_advise(void);                     /* the royal advisor's own warnings */
int  ui_group_size(int g);                /* groups of villagers: 0 to 9, as the keys */
int  ui_group_chosen(int g);              /* it is what is chosen now */
int  ui_group_new(void);                  /* several are chosen and are no group yet: the one to make, or -1 */
void ui_group(int g, int what);
int  ui_builds(int id);                   /* may the village build this now? */
void ui_needy(int drink);                 /* chooses who goes without food, or drink, and shows where they are */
void speed_step(int way, int round);      /* host.c */
int  wasd_ok(void);
void note(const char* s);
long     dd_frames(void);
void     dd_shot(const char* path);

/* build.c */
void build_button(const MSG* m);
void build_tick(int mx, int my);
int  build_right(int mx, int my);
void build_pick(uint32_t o);
void build_delete(void);
extern const char* g_test_build;          /* --build T,X,Y@MS/...: what is ordered then, to test */
const char* build_soldier(uint32_t o);     /* what the barracks made of him, or NULL */
uint32_t build_page(void);                /* the picture of the page about a villager */
void who_name(uint32_t o, char* to, int less);
void who_work(uint32_t o, char* to);
void who_where(uint32_t o, char* to, int less);
void who_ill(uint32_t o, char* to);
int  who_thinks(uint32_t o, char* to);    /* and the cloud with it */
int  who_gauge(uint32_t o, int i);
void who_tell(uint32_t o, int i, char* to);          /* what a gauge means, and for this one */
void dd_page(int on);                     /* 1 open, 0 shut, -1 the other */
int  dd_page_on(void);
void dd_tips(int on);                     /* the advice on this mission: the same */
int  dd_tips_on(void);
/* The page before a battle (setup.h, drawn by stone.h): what is on it, from the bottom up. */
enum { W_PANEL, W_TITLE, W_LEATHER, W_SUNK, W_FIELD, W_BUTTON, W_TAB, W_GEM, W_PICTURE, W_GOLD, W_TEXT, W_RIGHT, W_LIST, W_ITEM };
typedef struct { uint8_t kind, id, on, hot, lit; short x, y, w, h; char t[64]; } Wid;
int  setup_on(void);
const Wid* setup_wids(int* n);
uint32_t build_pic(const char* name);     /* one of the game's pictures, loaded if need be; or 0 */
int  state_peek(const char* path, const uint32_t* at, uint32_t* is, int n);
void state_slot(int n, char* out);        /* the file of save state n */
void state_want(int n);                   /* n: save it, -n: load it, at the main loop's next turn */
void ui_say(const char* s);               /* the advisor, or the middle of the screen */
extern char g_save_dir[];
void opt_goals(int open);                 /* host.c */
int  build_killer(void);                  /* whoever is chosen can kill an animal: a button for it */
int  build_kill_on(void);
int  build_kill_over(void);               /* under the pointer: 1 a cow, 2 a chicken of one's own */
void build_kill_button(int which);         /* 1 kill, 2 cut a tree down */
int  build_kill_click(uint32_t o);        /* 1: it was for that */
int  build_kill_end(void);
int  build_meat(uint32_t p);              /* what the village has */
int  build_man(uint32_t o);               /* may he be a father: a village man, a builder, a tax man */
enum { STORE_FARM = 51, STORE_BAKERY = 53, STORE_HOLDS = 24 };      /* what either keeps (0x453441): more is lost */
int  build_limit(uint32_t p);             /* and at how many people births stop for want of huts */
int  build_ballista(void);                /* a click on one's own: it is chosen */
void build_list(uint32_t block);
int  quick_all(uint32_t block);           /* quick.c */
void build_step(uint32_t ticks);         /* inside the world: what the cut things do by themselves */

/* quick.c */
extern int g_quick_seed;                  /* --quick N: the same field each time */
int  quick_on(void);
int  bb_safe(uint32_t o);
void build_mothers(void);                 /* build.c: who expects a child gets food and water at home, who was sent somewhere goes back to work */
void build_priests(void);                 /* build.c: a priest turns round when enemies come to the body */
void build_sent(uint32_t who, int by_hand); /* build.c: told to stand where he was sent, or by the hand button */
void squad_step(void);                    /* squad.c: soldiers fight as a group */
void squad_stand(uint32_t o);             /* the hand button, its number in ARG(1) */
void squad_leave(uint32_t who);           /* squad.c: told something else, he gives his post up */
int  squad_hand(void);                     /* what the hand would do to the chosen: 1 posts, 0 none, -1 no soldiers */
extern uint32_t bb_map_w, bb_map_h, bb_map_top;
int  squad_guards(uint32_t o);
void squad_test(int who, int how);
/* disc.c: the player's own disc, unpacked under a folder (game\, music\) */
typedef void (*disc_progress)(int percent, const char* what);
int  disc_ready(const char* root);
int  disc_import(const char* from, const char* root, disc_progress say);
const char* disc_error(void);
int  disc_ask(const char* root);
#ifndef _WIN32
int present_pad_key_vk(const char* name);  /* Windows' is present_int.h's */
void lx_keyboard(void);                   /* the one on the screen */
int lx_width(void);                       /* of the map, for this screen */
#define BB_WIDTH lx_width()
#else
#define BB_WIDTH 856
#endif
#define BB_NAME "Beasts & Bumpkins: Definitive Edition"
void quick_forget(void);                  /* what begins now is a mission */
void quick_start(void);
void quick_step(void);
void quick_tick(void);
void ach_start(void);                     /* achievements (ach.c) */
void ach_other(void);
void ach_casual(const char* why);         /* a word that stays: a literal */
void ach_quick(void);
void ach_script(uint32_t order);
void ach_step(void);
void ach_tick(void);
void ach_bring(int n);
void quick_fell(int p);                   /* for the tests: that village's people die */
void village_at(int p, int x, int y, int people, const char* sign);

/* sound.c */
void     sound_init(const char* wav);
void     sound_lock(void);
void     sound_unlock(void);
void     sound_finish(void);
void     sound_alarm(void);                /* the village is attacked */

/* state.c */
int      state_save(const char* path, int little);   /* little: needs the same game files to be loaded */
extern int state_other_files;             /* why the last load was refused */
int      state_load(const char* path);    /* only from the main loop's PeekMessage */

#define MEM_SHIMS \
    {"HeapCreate",shim_HeapCreate},{"HeapDestroy",shim_HeapDestroy},{"HeapAlloc",shim_HeapAlloc},{"HeapFree",shim_HeapFree}, \
    {"HeapReAlloc",shim_HeapReAlloc},{"HeapValidate",shim_HeapValidate},{"VirtualAlloc",shim_VirtualAlloc_}, \
    {"VirtualFree",shim_VirtualFree_},{"GlobalAlloc",shim_GlobalAlloc},{"GlobalFree",shim_GlobalFree}, \
    {"GetTickCount",shim_GetTickCount}
#define FILE_SHIMS \
    {"CreateFileA",shim_CreateFileA},{"ReadFile",shim_ReadFile},{"WriteFile",shim_WriteFile},{"CloseHandle",shim_CloseHandle}, \
    {"SetFilePointer",shim_SetFilePointer},{"GetFileType",shim_GetFileType},{"GetFileTime",shim_GetFileTime}, \
    {"SetEndOfFile",shim_SetEndOfFile},{"FlushFileBuffers",shim_FlushFileBuffers},{"_lopen",shim__lopen}, \
    {"_lread",shim__lread},{"_lclose",shim__lclose},{"mmioOpenA",shim_mmioOpenA}
#define SOUND_SHIMS \
    {"QSWaveMixConfigureInit",q_ConfigureInit},{"QSWaveMixActivate",q_ok2},{"QSWaveMixCloseSession",q_CloseSession}, \
    {"QSWaveMixOpenChannel",q_OpenChannel},{"QSWaveMixIsChannelDone",q_IsChannelDone},{"QSWaveMixFlushChannel",q_FlushChannel}, \
    {"QSWaveMixFreeWave",q_FreeWave},{"QSWaveMixOpenWave",q_OpenWave},{"QSWaveMixSetFrequency",q_SetFrequency}, \
    {"QSWaveMixPlay",q_Play},{"QSWaveMixGetDirectSound",q_GetDirectSound},{"QSWaveMixSetPosition",q_SetPosition}, \
    {"QSWaveMixSetVolume",q_SetVolume},{"QSWaveMixPauseChannel",q_Pause},{"QSWaveMixRestartChannel",q_Restart}, \
    {"QSWaveMixEnable",q_ok2},{"QSWaveMixGetOptions",q_GetOptions},{"QSWaveMixSetOptions",q_SetOptions}, \
    {"mciSendStringA",shim_mciSendStringA}
void shim_HeapCreate(void); void shim_HeapDestroy(void); void shim_HeapAlloc(void); void shim_HeapFree(void);
void shim_HeapReAlloc(void); void shim_HeapValidate(void); void shim_VirtualAlloc_(void); void shim_VirtualFree_(void);
void shim_GlobalAlloc(void); void shim_GlobalFree(void); void shim_GetTickCount(void);
void shim_CreateFileA(void); void shim_ReadFile(void); void shim_WriteFile(void); void shim_CloseHandle(void);
void shim_SetFilePointer(void); void shim_GetFileType(void); void shim_GetFileTime(void); void shim_SetEndOfFile(void);
void shim_FlushFileBuffers(void); void shim__lopen(void); void shim__lread(void); void shim__lclose(void); void shim_mmioOpenA(void);
void shim_DirectDrawCreate(void);
void q_ConfigureInit(void); void q_ok2(void); void q_CloseSession(void); void q_OpenChannel(void); void q_IsChannelDone(void);
void q_FlushChannel(void); void q_FreeWave(void); void q_OpenWave(void); void q_SetFrequency(void); void q_Play(void);
void q_GetDirectSound(void); void q_SetPosition(void); void q_SetVolume(void); void q_Pause(void); void q_Restart(void);
void q_GetOptions(void); void q_SetOptions(void); void shim_mciSendStringA(void);
#endif
