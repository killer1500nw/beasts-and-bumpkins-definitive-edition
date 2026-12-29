/* The Linux layer's own shared parts: see each lx_*.c. */
#ifndef LX_H
#define LX_H
#define LX_IMPL
#include <windows.h>
#include <pthread.h>

/* lx_kernel.c */
char* lx_path(const char* name, char out[4096]);      /* '\' to '/', and the file's own letter case */
double lx_ms(void);
extern int g_lx_quitting;

/* lx_native.c: the game's code called from here, and how it is recognised */
int  lx_is_guest(const void* p);
void lx_native_thread(void);                          /* a new thread's part of it */

/* lx_present.c: the window (SDL2), its picture and what lies over it */
void lx_pump(void);                                   /* the window's thread: events in, a late picture out */
int  lx_window_thread(void);
void lx_post(HWND h, UINT m, WPARAM w, LPARAM l);
extern uint8_t g_lx_keys[256];                        /* down now, by VK */
#define LX_TYPED (1l << 25)                           /* in a key message: its letter comes by itself */

/* lx_ui.c: menus, dialogs, messages, notes, drawn over the picture and used
 * with a controller, the mouse, touch or the keyboard */
enum { UI_UP = 1, UI_DOWN, UI_LEFT, UI_RIGHT, UI_OK, UI_BACK, UI_ALT, UI_ALT2, UI_PGUP, UI_PGDN, UI_HOME, UI_END, UI_DEL, UI_ERASE, UI_TAB };
int  lx_ui_open(void);                                /* something is up: it has the input */
int  lx_ui_busy(void);                                /* and the game waits for it */
void lx_ui_nav(int what, int pad);
void lx_ui_text(const char* utf8);
void lx_ui_mouse(int x, int y, int button, int down, int wheel);   /* button 0: a move */
void lx_ui_draw(int w, int h);                        /* only from the paint below */
int  lx_menu(HMENU m, int cx, int cy);                /* the item's id, 0 for none */
void lx_note(const char* s);
char* lx_ask_file(const char* title, const char* const* exts, char* out, int n);
void lx_progress(const char* title, const char* what, int percent);   /* percent < 0: done with it */
void lx_modal_turn(void);                             /* one turn of the window while something is up */

/* lx_touch.c: a Steam Deck's right touchpad */
int  lx_touch(double* dx, double* dy);
int  lx_touch_not_stick(void);
void lx_touch_put(int x, int y);
void lx_touch_seen(int x, int y, int button);         /* a real mouse event; button 0: a move */
void lx_touch_awake(void);
void lx_touch_close(void);

/* lx_audio.c */
void lx_audio_mute(int on);
/* lx_upnp.c */
int  lx_upnp_open(int port, const char* here, char* outside, int n);  /* 1 open, 0 no router, -1 refused, -2 another has it */
void lx_upnp_close(int port);
#endif
