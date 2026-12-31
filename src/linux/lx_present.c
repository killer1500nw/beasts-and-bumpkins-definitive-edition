/*
 * The window on Linux (SDL2): the picture, scaled by the graphics card, the
 * keyboard, mouse, touch and controllers, and what lies over the picture
 * (lx_ui.c). It answers pcrecomp's present.h; how the scalings are drawn is
 * present_sdl.c's (MIT).
 *
 * SDL's window belongs to one thread: the game's, which opens it with its own
 * and turns it at every PeekMessage. A picture shown from another thread is
 * kept, and drawn at the next turn.
 */
#define _GNU_SOURCE
#include "lx.h"
#include <SDL.h>
#include <math.h>
#include <unistd.h>
#include "bb.h"
#include "present/present_int.h"

#define THE_WINDOW ((HWND)0x10001)
static SDL_Window* g_win;
static SDL_Renderer* g_ren;
static pthread_t g_who;
static int g_cw = 1280, g_ch = 800, g_front, g_open;
uint8_t g_lx_keys[256];
int g_present_owns_window;

static pthread_mutex_t g_lk = PTHREAD_MUTEX_INITIALIZER;
static uint32_t* g_px;                    /* the last picture */
static size_t g_room;
static present_frame g_frame = { NULL, 640, 480, 32, 0, NULL, 0, 0 };
static int g_new, g_scale;
static double g_painted;
static const char* volatile g_shot;

void present_dpi_aware(void) {}
void* present_window(void) { return g_win; }
void present_client(int* w, int* h) { *w = g_cw; *h = g_ch; }
int lx_window_thread(void) { return g_open && pthread_equal(g_who, pthread_self()); }
void present_d3d_shot(const char* path) { g_shot = path; }

/* ---- the window ---- */

static void remember_place(void) {
    int x, y, w, h;
    if (!g_win || g_present.fullscreen || SDL_GetWindowFlags(g_win) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN)) return;
    SDL_GetWindowPosition(g_win, &x, &y);
    SDL_GetWindowSize(g_win, &w, &h);
    present_save_place(x, y, w, h);
}
/* SteamOS has no 32-bit libXi, and SDL 2.26 asks it for the pointer without
 * looking whether it is there: whatever moved the pointer ended the program.
 * With an answer of "none" it moves it the plain X11 way. */
extern int (*X11_XIGetClientPointer)(void* display, unsigned long window, int* device) __attribute__((weak));
static int no_pointer(void* display, unsigned long window, int* device) { (void)display; (void)window; *device = 0; return 0; }
static void no_xinput(void) { if (&X11_XIGetClientPointer && !X11_XIGetClientPointer) X11_XIGetClientPointer = no_pointer; }
static int on_deck(void) { const char* s = getenv("SteamDeck"); return (s && *s == '1') || getenv("GAMESCOPE_WAYLAND_DISPLAY") != NULL; }
int lx_width(void) { const char* s = getenv("SteamDeck"); return s && *s == '1' ? 768 : 856; }      /* a Deck's screen is 16:10 */
int lx_window_open(void) {
    int x, y, w, h;
    SDL_Rect a;
    if (g_open) return g_win != NULL;
    g_who = pthread_self(); g_open = 1;
    if (g_headless) return 0;
    SDL_SetHint(SDL_HINT_APP_NAME, BB_NAME);
    SDL_SetHint("SDL_VIDEO_X11_WMCLASS", "bumpkins");
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    SDL_SetHint("SDL_ENABLE_SCREEN_KEYBOARD", "0");                 /* there is one of ours */
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_STEAM, "1");                  /* a Steam Controller without Steam */
    if (SDL_InitSubSystem(SDL_INIT_VIDEO)) { fprintf(stderr, "[window] %s\n", SDL_GetError()); return 0; }
    no_xinput();
    if (SDL_GetDisplayUsableBounds(0, &a)) a = (SDL_Rect){ 0, 0, 1280, 800 };
    if (!present_saved_place(&x, &y, &w, &h)) { h = a.h * 85 / 100; w = h * 16 / 10; if (w > a.w) w = a.w, h = w * 10 / 16; x = y = SDL_WINDOWPOS_CENTERED; }
    if (on_deck()) g_present.fullscreen = 1;
    if (g_present.fullscreen && !SDL_GetDisplayBounds(0, &a)) x = a.x, y = a.y, w = a.w, h = a.h;      /* the whole screen even where nothing manages windows */
    g_win = SDL_CreateWindow(BB_NAME, x, y, w, h, SDL_WINDOW_RESIZABLE | (g_present.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (g_win) {
        SDL_SetWindowMinimumSize(g_win, 480, 300);
        g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_ACCELERATED | (g_present.vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
        if (!g_ren) g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!g_ren) { fprintf(stderr, "[window] %s\n", SDL_GetError()); return 0; }
    SDL_RendererInfo i = { 0 };
    SDL_GetRendererInfo(g_ren, &i);
    SDL_GetRendererOutputSize(g_ren, &g_cw, &g_ch);
    SDL_SetRenderDrawBlendMode(g_ren, SDL_BLENDMODE_BLEND);
    fprintf(stderr, "[window] SDL %s, %s, %dx%d, scaling %s\n", SDL_GetCurrentVideoDriver(), i.name, g_cw, g_ch, present_scale_name(g_present.scale));
    if (present_pad_on && SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)) fprintf(stderr, "[pad] %s\n", SDL_GetError());
    SDL_StartTextInput();
    SDL_RaiseWindow(g_win);
    g_front = 1;
    g_present_owns_window = 1;
    return 1;
}
SDL_Renderer* lx_renderer(void) { return g_ren; }

void present_set_fullscreen(int on) {
    g_present.fullscreen = on;
    if (!g_win) return;
    SDL_SetWindowFullscreen(g_win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    if (!on) {                             /* it may have begun as the whole screen */
        int x, y, w, h;
        SDL_Rect a;
        if (!present_saved_place(&x, &y, &w, &h) && !SDL_GetDisplayUsableBounds(0, &a)) { h = a.h * 85 / 100; w = h * 16 / 10; x = y = SDL_WINDOWPOS_CENTERED; } else if (!present_saved_place(&x, &y, &w, &h)) return;
        SDL_SetWindowSize(g_win, w, h); SDL_SetWindowPosition(g_win, x, y);
    }
}
void present_resize(int w, int h) {
    if (!g_win) return;
    if (g_present.fullscreen) present_set_fullscreen(0);
    SDL_SetWindowSize(g_win, w, h);
}

/* ---- drawing ---- */

static SDL_Texture *g_tex, *g_mid, *g_crt;
static int g_tw, g_th, g_mw, g_mh;
void lx_ui_forget(void);
/* The largest picture a window has room for: the frame's own size is a guess where there is none to ask. */
void lx_room(int* w, int* h) {
    SDL_Rect r;
    int top = 0, left = 0, low = 0, right = 0;
    *w = 1920; *h = 1080;
    if (!g_win || SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(g_win), &r)) return;
    if (SDL_GetWindowBordersSize(g_win, &top, &left, &low, &right) || !top) top = 32;
    *w = r.w - left - right; *h = r.h - top - low;
}
static void forget_textures(void) {
    if (g_tex) SDL_DestroyTexture(g_tex);
    if (g_mid) SDL_DestroyTexture(g_mid);
    if (g_crt) SDL_DestroyTexture(g_crt);
    g_tex = g_mid = g_crt = NULL; g_tw = g_mw = 0;
    lx_ui_forget();
}
static SDL_Texture* sized(SDL_Texture** t, int* w0, int* h0, int w, int h, int access) {
    if (!*t || *w0 != w || *h0 != h) {
        if (*t) SDL_DestroyTexture(*t);
        *t = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_RGB888, access, w, h);
        SDL_SetTextureBlendMode(*t, SDL_BLENDMODE_NONE);
        *w0 = w; *h0 = h;
    }
    return *t;
}
static void vivid(uint32_t* p, int n) {   /* 1.3 times the saturation, a little contrast */
    for (int i = 0; i < n; i++) {
        float c[3] = { (p[i] >> 16 & 255) / 255.0f, (p[i] >> 8 & 255) / 255.0f, (p[i] & 255) / 255.0f };
        float l = c[0] * 0.299f + c[1] * 0.587f + c[2] * 0.114f;
        uint32_t o = 0;
        for (int k = 0; k < 3; k++) {
            float v = ((l + (c[k] - l) * 1.3f) - 0.5f) * 1.08f + 0.5f;
            o |= (uint32_t)(v < 0 ? 0 : v > 1 ? 255 : v * 255.0f + 0.5f) << (16 - 8 * k);
        }
        p[i] = o;
    }
}
static void crt_overlay(const SDL_Rect* d, int src_h) {
    static SDL_Rect was; static int was_h;
    if (!g_crt || memcmp(&was, d, sizeof was) || was_h != src_h) {
        if (g_crt) SDL_DestroyTexture(g_crt);
        g_crt = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STATIC, d->w, d->h);
        was = *d; was_h = src_h;
        SDL_BlendMode twice = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_DST_COLOR, SDL_BLENDFACTOR_SRC_COLOR, SDL_BLENDOPERATION_ADD, SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
        float scale = SDL_SetTextureBlendMode(g_crt, twice) == 0 ? 0.5f : 1.0f;
        if (scale == 1.0f) SDL_SetTextureBlendMode(g_crt, SDL_BLENDMODE_MOD);
        float k = ((float)d->h / src_h - 1.5f) / 1.5f;
        k = k < 0 ? 0 : k > 1 ? 1 : k;
        uint32_t* px = (uint32_t*)malloc((size_t)d->w * d->h * 4);
        for (int y = 0; px && y < d->h; y++) {
            float sy = (y + 0.5f) * src_h / d->h, dd = sy - floorf(sy) - 0.5f;
            float beam = 1.0f + (expf(-dd * dd * 8.0f) * 1.6f - 1.0f) * k;
            for (int x = 0; x < d->w; x++) {
                uint32_t o = 0xFF000000u;
                for (int c = 0; c < 3; c++) { float v = beam * (1.0f + ((x + d->x) % 3 == c ? 0.25f : -0.13f) * k) * scale; o |= (uint32_t)(v > 1 ? 255 : v * 255.0f + 0.5f) << (16 - 8 * c); }
                px[(size_t)y * d->w + x] = o;
            }
        }
        if (px) SDL_UpdateTexture(g_crt, NULL, px, d->w * 4);
        free(px);
    }
    SDL_RenderCopy(g_ren, g_crt, NULL, d);
}
static void caption(void) {
    static char shown[256];
    char t[256];
    present_caption(t, sizeof t, SDL_GetTicks());
    if (!strcmp(t, shown)) return;
    strcpy(shown, t);
    SDL_SetWindowTitle(g_win, t);
    const char* s = strstr(t, " - ");      /* fullscreen has no title bar: a note over the picture */
    if (s) lx_note(s + 3);
}
static void shoot(const char* path) {
    uint32_t* p = (uint32_t*)malloc((size_t)g_cw * g_ch * 4);
    int ok = p && !SDL_RenderReadPixels(g_ren, NULL, SDL_PIXELFORMAT_RGB888, p, g_cw * 4) && !present_write_bmp(path, p, g_cw, g_ch, g_cw * 4);
    fprintf(stderr, "[shot] %s%s\n", path, ok ? "" : ": failed");
    free(p);
}
static void paint(void) {
    present_rect r;
    int fresh;
    if (!g_ren || !lx_window_thread()) return;
    SDL_GetRendererOutputSize(g_ren, &g_cw, &g_ch);
    SDL_RenderSetViewport(g_ren, NULL);            /* the whole of it, whatever size it has become */
    caption();
    pthread_mutex_lock(&g_lk);
    int fw = g_frame.w, fh = g_frame.h, mode = g_scale;
    fresh = g_new; g_new = 0;
    if (g_px && (fresh || !g_tex || g_tw != fw || g_th != fh)) {
        sized(&g_tex, &g_tw, &g_th, fw, fh, SDL_TEXTUREACCESS_STREAMING);
        SDL_UpdateTexture(g_tex, NULL, g_px, fw * 4);
    }
    present_fit(g_cw, g_ch, &g_frame, mode, &r);
    pthread_mutex_unlock(&g_lk);
    SDL_Rect d = { r.left, r.top, r.right - r.left, r.bottom - r.top };
    SDL_Texture* t = g_tex;
    if (t && d.w > 0 && d.h > 0) {
        if (mode == PRESENT_SHARP || mode == PRESENT_CRT) {            /* a whole multiple, then smoothly the rest of the way */
            int kx = d.w / fw > 1 ? d.w / fw : 1, ky = d.h / fh > 1 ? d.h / fh : 1;
            SDL_Texture* m = sized(&g_mid, &g_mw, &g_mh, fw * kx, fh * ky, SDL_TEXTUREACCESS_TARGET);
            if (m) {
                SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
                SDL_SetRenderTarget(g_ren, m);
                SDL_RenderCopy(g_ren, t, NULL, NULL);
                SDL_SetRenderTarget(g_ren, NULL);
                SDL_SetTextureScaleMode(m, SDL_ScaleModeLinear);
                t = m;
            }
        } else SDL_SetTextureScaleMode(t, mode == PRESENT_SMOOTH ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
    }
    SDL_SetRenderDrawColor(g_ren, 0, 0, 0, 255);
    SDL_RenderClear(g_ren);
    if (t && d.w > 0 && d.h > 0) { SDL_RenderCopy(g_ren, t, NULL, &d); if (mode == PRESENT_CRT) crt_overlay(&d, fh); }
    lx_ui_draw(g_cw, g_ch);
    const char* s = g_shot;
    if (s) { shoot(s); g_shot = NULL; }
    SDL_RenderPresent(g_ren);
    g_painted = lx_ms();
}
int present_show(void* hwnd, const present_frame* f) {
    (void)hwnd;
    if (!f || !f->px || g_headless) return 0;
    if (!g_open && !lx_window_open()) return 0;
    pthread_mutex_lock(&g_lk);
    size_t n = (size_t)f->w * f->h;
    if (g_room < n) { free(g_px); g_px = (uint32_t*)malloc(n * 4); g_room = n; }
    memcpy(g_px, present_xrgb(f), n * 4);
    if (g_present.look) vivid(g_px, (int)n);
    g_frame = *f; g_frame.px = NULL; g_frame.pal = NULL;
    g_new = 1; g_scale = g_present.scale;
    pthread_mutex_unlock(&g_lk);
    if (lx_window_thread()) paint();
    return 1;
}

/* ---- the presenter's own keys, and the settings ---- */

enum { ID_SCALE = 0x7F00, ID_VIVID = 0x7F10, ID_FULL, ID_MUTE, ID_PAD, ID_TYPE };
void lx_keyboard(void);
static void changed(void) { present_save_settings(); present_changed_at = SDL_GetTicks(); g_scale = g_present.scale; }
static void command(int id) {
    if (id >= ID_SCALE && id < ID_SCALE + PRESENT_SCALES) { g_present.scale = id - ID_SCALE; changed(); }
    else if (id == ID_VIVID) { g_present.look ^= 1; changed(); }
    else if (id == ID_FULL) { present_set_fullscreen(!g_present.fullscreen); changed(); }
    else if (id == ID_MUTE) { present_toggle_mute(); changed(); }
    else if (id == ID_TYPE) lx_keyboard();
    else if (id == ID_PAD) {
        present_pad_on ^= 1;
        present_ini_set_int("present", "controller", present_pad_on);
        if (present_pad_on) SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER); else SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
    } else if (id && present_title.command) present_title.command(id);
}
static void settings(void) {
    static int in;
    if (in || lx_ui_open() || g_headless) return;
    in = 1;
    HMENU m = CreatePopupMenu(), s = CreatePopupMenu();
    for (int i = 0; i < PRESENT_SCALES; i++) AppendMenuA(s, MF_STRING | (g_present.scale == i ? MF_CHECKED : 0), ID_SCALE + i, present_scale_labels[i]);
    AppendMenuA(s, MF_SEPARATOR, 0, NULL);
    AppendMenuA(s, MF_STRING | (g_present.look ? MF_CHECKED : 0), ID_VIVID, "Vivid color\tF9");
    AppendMenuA(s, MF_STRING | (g_present.fullscreen ? MF_CHECKED : 0), ID_FULL, "Fullscreen\tF11");
    AppendMenuA(m, MF_POPUP, (UINT_PTR)s, "Picture");
    AppendMenuA(m, MF_STRING | (g_present.muted ? MF_CHECKED : 0), ID_MUTE, "Mute");
    AppendMenuA(m, MF_STRING | (present_pad_on ? MF_CHECKED : 0), ID_PAD, "Controller");
    AppendMenuA(m, MF_STRING, ID_TYPE, "On-screen keyboard");
    AppendMenuA(m, MF_SEPARATOR, 0, NULL);
    if (present_title.menu) present_title.menu(m);
    int id = lx_menu(m, 0, 0);
    in = 0;
    command(id);
}
static int own_key(const MSG* m) {        /* which of the presenter's keys it is */
    int gk = present_title.game_keys, k = (int)m->wParam;
    if (m->message != WM_KEYDOWN && m->message != WM_KEYUP && m->message != WM_SYSKEYDOWN && m->message != WM_SYSKEYUP) return 0;
    if (k == VK_RETURN && (g_lx_keys[VK_MENU] || m->lParam & (1 << 29))) return VK_RETURN;
    return k == VK_F10 || (k == VK_F9 && !(gk & PRESENT_KEY_F9)) || (k == VK_F11 && !(gk & PRESENT_KEY_F11)) || (k == VK_F12 && !(gk & PRESENT_KEY_F12)) ? k : 0;
}
static int menu_click(const MSG* m) {     /* a right click where the game has no use for one */
    static int pressed;
    if (m->message == WM_RBUTTONDOWN) {
        present_rect r;
        int x = (short)LOWORD(m->lParam), y = (short)HIWORD(m->lParam);
        present_fit(g_cw, g_ch, &g_frame, g_present.scale, &r);
        return pressed = present_title.menu_anywhere || x < r.left || y < r.top || x >= r.right || y >= r.bottom;
    }
    return m->message == WM_RBUTTONUP && pressed;
}
int present_takes_message(const void* msg) { const MSG* m = (const MSG*)msg; return m->hwnd == THE_WINDOW && (own_key(m) || menu_click(m)); }

/* What the presenter does on Windows between a message and the game's window:
 * its own are done here, and the mouse is turned to the picture's pixels. */
int lx_window_message(UINT m, WPARAM w, LPARAM* l) {
    MSG g = { THE_WINDOW, m, w, *l, 0, { 0, 0 } };
    if (g_headless) return 0;
    int k = own_key(&g);
    if (k) {
        if ((m != WM_KEYDOWN && m != WM_SYSKEYDOWN) || *l & (1 << 30)) return 1;
        if (k == VK_F10) settings();
        else command(k == VK_F9 ? ID_VIVID : k == VK_F12 ? ID_SCALE + (g_present.scale + 1) % PRESENT_SCALES : ID_FULL);
        return 1;
    }
    if (menu_click(&g)) { if (m == WM_RBUTTONUP) settings(); return 1; }
    if (m >= WM_MOUSEFIRST && m <= WM_MBUTTONDBLCLK && m != WM_MOUSEWHEEL) {
        present_rect r;
        present_fit(g_cw, g_ch, &g_frame, g_present.scale, &r);
        int x = (short)LOWORD(*l), y = (short)HIWORD(*l), dw = r.right - r.left, dh = r.bottom - r.top;
        x = dw > 0 ? (int)((long long)(x - r.left) * g_frame.w / dw) : 0; y = dh > 0 ? (int)((long long)(y - r.top) * g_frame.h / dh) : 0;
        x = x < 0 ? 0 : x >= g_frame.w ? g_frame.w - 1 : x; y = y < 0 ? 0 : y >= g_frame.h ? g_frame.h - 1 : y;
        *l = MAKELPARAM(x, y);
    }
    return 0;
}

/* ---- the pointer ---- */

static RECT g_clip; static int g_clipped;
BOOL WINAPI ClipCursor(const RECT* r) { g_clipped = r != NULL; if (r) g_clip = *r; return TRUE; }      /* held at the next turn */
BOOL WINAPI GetClipCursor(LPRECT r) { if (g_clipped) *r = g_clip; else *r = (RECT){ 0, 0, 0, 0 }; return TRUE; }
static int g_warp_x = -1, g_warp_y;         /* where the pointer is, also before the window hears of it */
BOOL WINAPI SetCursorPos(int x, int y) {
    g_warp_x = x; g_warp_y = y;
    lx_touch_put(x, y);
    if (g_win && lx_window_thread()) SDL_WarpMouseInWindow(g_win, x, y);
    lx_post(THE_WINDOW, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
    return TRUE;
}
HWND WINAPI GetForegroundWindow(void) { return g_front && !lx_ui_open() ? THE_WINDOW : NULL; }
BOOL WINAPI SetForegroundWindow(HWND h) { (void)h; return TRUE; }

/* ---- controllers ---- */

static SDL_GameController* g_pad;
static SDL_JoystickID g_pad_id = -1;
static int g_pad_used;                    /* the last thing touched was one */
int lx_pad_used(void) { return g_pad_used; }
static void pad_find(void) {
    if (g_pad && SDL_GameControllerGetAttached(g_pad)) return;
    if (g_pad) SDL_GameControllerClose(g_pad);
    g_pad = NULL; g_pad_id = -1;
    for (int i = 0; i < SDL_NumJoysticks() && !g_pad; i++) if (SDL_IsGameController(i) && (g_pad = SDL_GameControllerOpen(i)) != NULL) {
        g_pad_id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_pad));
        fprintf(stderr, "[pad] %s\n", SDL_GameControllerName(g_pad));
    }
}
static int g_wait_up;                     /* what closed a menu is not also a click in the game */
static unsigned g_tapped;                 /* pressed since the last look: a short press between two slow frames counts too */
int present_pad_read(present_pad* p) {
    static const struct { int b; unsigned bit; } k[] = { { SDL_CONTROLLER_BUTTON_DPAD_UP, PRESENT_PAD_UP }, { SDL_CONTROLLER_BUTTON_DPAD_DOWN, PRESENT_PAD_DOWN },
        { SDL_CONTROLLER_BUTTON_DPAD_LEFT, PRESENT_PAD_LEFT }, { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, PRESENT_PAD_RIGHT }, { SDL_CONTROLLER_BUTTON_START, PRESENT_PAD_START },
        { SDL_CONTROLLER_BUTTON_BACK, PRESENT_PAD_BACK }, { SDL_CONTROLLER_BUTTON_LEFTSTICK, PRESENT_PAD_LSTICK }, { SDL_CONTROLLER_BUTTON_RIGHTSTICK, PRESENT_PAD_RSTICK },
        { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, PRESENT_PAD_LB }, { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, PRESENT_PAD_RB }, { SDL_CONTROLLER_BUTTON_A, PRESENT_PAD_A },
        { SDL_CONTROLLER_BUTTON_B, PRESENT_PAD_B }, { SDL_CONTROLLER_BUTTON_X, PRESENT_PAD_X }, { SDL_CONTROLLER_BUTTON_Y, PRESENT_PAD_Y },
        { SDL_CONTROLLER_BUTTON_PADDLE1, 1u << 16 }, { SDL_CONTROLLER_BUTTON_PADDLE2, 1u << 17 }, { SDL_CONTROLLER_BUTTON_PADDLE3, 1u << 18 }, { SDL_CONTROLLER_BUTTON_PADDLE4, 1u << 19 } };
    memset(p, 0, sizeof *p);
    unsigned tapped = g_tapped;
    g_tapped = 0;
    if (!g_pad || !present_pad_on || !g_front || lx_ui_open()) return 0;
#define AXIS(a) (SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_##a) / 32767.0f)
    p->lx = AXIS(LEFTX); p->ly = AXIS(LEFTY); p->rx = AXIS(RIGHTX); p->ry = AXIS(RIGHTY); p->lt = AXIS(TRIGGERLEFT); p->rt = AXIS(TRIGGERRIGHT);
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) if (tapped >> k[i].b & 1 || SDL_GameControllerGetButton(g_pad, (SDL_GameControllerButton)k[i].b)) p->buttons |= k[i].bit;
    if (lx_touch_not_stick()) { p->rx = p->ry = 0; p->buttons &= ~PRESENT_PAD_RSTICK; }
    if (g_wait_up) { if (p->buttons || p->lt > 0.3f || p->rt > 0.3f) { p->buttons = 0; p->lt = p->rt = 0; } else g_wait_up = 0; }
    return 1;
}
static void pad_nav(int b) {
    int n = b == SDL_CONTROLLER_BUTTON_DPAD_UP ? UI_UP : b == SDL_CONTROLLER_BUTTON_DPAD_DOWN ? UI_DOWN : b == SDL_CONTROLLER_BUTTON_DPAD_LEFT ? UI_LEFT : b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT ? UI_RIGHT :
            b == SDL_CONTROLLER_BUTTON_A ? UI_OK : b == SDL_CONTROLLER_BUTTON_B || b == SDL_CONTROLLER_BUTTON_BACK ? UI_BACK : b == SDL_CONTROLLER_BUTTON_X ? UI_ERASE : b == SDL_CONTROLLER_BUTTON_Y ? UI_ALT :
            b == SDL_CONTROLLER_BUTTON_START ? UI_ALT2 : b == SDL_CONTROLLER_BUTTON_LEFTSHOULDER ? UI_PGUP : b == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER ? UI_PGDN : 0;
    if (n) lx_ui_nav(n, 1);
}
/* In a menu a direction held goes on by itself, the sticks' too. */
static void pad_repeat(void) {
    static int held; static double next;
    int n = 0;
    if (!g_pad || !lx_ui_open()) { held = 0; return; }
    float x = AXIS(LEFTX), y = AXIS(LEFTY), rx = AXIS(RIGHTX), ry = AXIS(RIGHTY);
    if (lx_touch_not_stick()) rx = ry = 0;
    if (fabsf(rx) + fabsf(ry) > fabsf(x) + fabsf(y)) x = rx, y = ry;
    int stick = fabsf(x) > 0.55f || fabsf(y) > 0.55f;
    if (stick) n = fabsf(y) >= fabsf(x) ? y < 0 ? UI_UP : UI_DOWN : x < 0 ? UI_LEFT : UI_RIGHT;
    else for (int b = SDL_CONTROLLER_BUTTON_DPAD_UP; b <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT; b++)
        if (SDL_GameControllerGetButton(g_pad, (SDL_GameControllerButton)b)) n = b == SDL_CONTROLLER_BUTTON_DPAD_UP ? UI_UP : b == SDL_CONTROLLER_BUTTON_DPAD_DOWN ? UI_DOWN : b == SDL_CONTROLLER_BUTTON_DPAD_LEFT ? UI_LEFT : UI_RIGHT;
    double t = lx_ms();
    if (n != held) { held = n; next = t + 380; if (n && stick) lx_ui_nav(n, 1); }
    else if (n && t >= next) { next = t + 90; lx_ui_nav(n, 1); }
}

/* ---- events ---- */

static int vk_of(SDL_Scancode s) {        /* by the key's place, as the scan codes in lx_user.c are */
    if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) {
        SDL_Keycode k = SDL_GetKeyFromScancode(s);                    /* but a letter is the layout's */
        return k >= 'a' && k <= 'z' ? k - 32 : 'A' + (s - SDL_SCANCODE_A);
    }
    if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_9) return '1' + (s - SDL_SCANCODE_1);
    if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F12) return VK_F1 + (s - SDL_SCANCODE_F1);
    if (s >= SDL_SCANCODE_KP_1 && s <= SDL_SCANCODE_KP_9) return '1' + (s - SDL_SCANCODE_KP_1);
    switch (s) {
    case SDL_SCANCODE_0: case SDL_SCANCODE_KP_0: return '0';
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return VK_RETURN;
    case SDL_SCANCODE_ESCAPE: return VK_ESCAPE; case SDL_SCANCODE_BACKSPACE: return VK_BACK; case SDL_SCANCODE_TAB: return VK_TAB; case SDL_SCANCODE_SPACE: return VK_SPACE;
    case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL: return VK_CONTROL; case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: return VK_SHIFT; case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT: return VK_MENU;
    case SDL_SCANCODE_UP: return VK_UP; case SDL_SCANCODE_DOWN: return VK_DOWN; case SDL_SCANCODE_LEFT: return VK_LEFT; case SDL_SCANCODE_RIGHT: return VK_RIGHT;
    case SDL_SCANCODE_INSERT: return VK_INSERT; case SDL_SCANCODE_DELETE: return VK_DELETE; case SDL_SCANCODE_HOME: return VK_HOME; case SDL_SCANCODE_END: return VK_END;
    case SDL_SCANCODE_PAGEUP: return VK_PRIOR; case SDL_SCANCODE_PAGEDOWN: return VK_NEXT; case SDL_SCANCODE_KP_PLUS: return VK_ADD; case SDL_SCANCODE_KP_MINUS: return VK_SUBTRACT;
    case SDL_SCANCODE_MINUS: return VK_OEM_MINUS; case SDL_SCANCODE_EQUALS: return VK_OEM_PLUS; case SDL_SCANCODE_COMMA: return VK_OEM_COMMA; case SDL_SCANCODE_PERIOD: return VK_OEM_PERIOD;
    case SDL_SCANCODE_SLASH: return VK_OEM_2; case SDL_SCANCODE_SEMICOLON: return VK_OEM_1; case SDL_SCANCODE_APOSTROPHE: return VK_OEM_7; case SDL_SCANCODE_GRAVE: return VK_OEM_3;
    case SDL_SCANCODE_LEFTBRACKET: return VK_OEM_4; case SDL_SCANCODE_RIGHTBRACKET: return VK_OEM_6; case SDL_SCANCODE_BACKSLASH: return VK_OEM_5; case SDL_SCANCODE_NONUSBACKSLASH: return VK_OEM_102;
    default: return 0;
    }
}
static int place_of(SDL_Scancode s, int vk) {     /* a letter's place is the key's, whatever is printed on it */
    return (int)MapVirtualKeyA(s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z ? (UINT)('A' + (s - SDL_SCANCODE_A)) : (UINT)vk, MAPVK_VK_TO_VSC);
}
static void key(const SDL_KeyboardEvent* e) {
    int vk = vk_of(e->keysym.scancode), down = e->type == SDL_KEYDOWN;
    if (!vk) return;
    int was = g_lx_keys[vk];
    if (lx_ui_open()) {
        int n = vk == VK_UP ? UI_UP : vk == VK_DOWN ? UI_DOWN : vk == VK_LEFT ? UI_LEFT : vk == VK_RIGHT ? UI_RIGHT : vk == VK_RETURN ? UI_OK : vk == VK_ESCAPE || vk == VK_F10 ? UI_BACK :
                vk == VK_PRIOR ? UI_PGUP : vk == VK_NEXT ? UI_PGDN : vk == VK_HOME ? UI_HOME : vk == VK_END ? UI_END : vk == VK_DELETE ? UI_DEL : vk == VK_BACK ? UI_ERASE : vk == VK_TAB ? UI_TAB : 0;
        g_lx_keys[vk] = 0;
        g_pad_used = 0;
        if (down && n) lx_ui_nav(n, 0);
        return;
    }
    if (!down && !was) return;             /* it was pressed for something else */
    g_lx_keys[vk] = (uint8_t)down;
    int alt = (e->keysym.mod & KMOD_ALT) != 0, ext = vk >= VK_PRIOR && vk <= VK_DELETE;
    LPARAM l = 1 | place_of(e->keysym.scancode, vk) << 16 | (ext ? 1 << 24 : 0) | LX_TYPED | (alt ? 1 << 29 : 0) | (down ? was ? 1 << 30 : 0 : 0xC0000000);
    if (vk == 'V' && e->keysym.mod & KMOD_CTRL) l &= ~LX_TYPED;
    if (down && vk == VK_F4 && alt) { lx_post(THE_WINDOW, WM_CLOSE, 0, 0); return; }
    lx_post(THE_WINDOW, alt && vk != VK_CONTROL ? down ? WM_SYSKEYDOWN : WM_SYSKEYUP : down ? WM_KEYDOWN : WM_KEYUP, (WPARAM)vk, l);
}
static void all_up(void) {
    for (int i = 0; i < 256; i++) if (g_lx_keys[i]) { g_lx_keys[i] = 0; lx_post(THE_WINDOW, WM_KEYUP, (WPARAM)i, 1 | (LPARAM)MapVirtualKeyA((UINT)i, 0) << 16 | 0xC0000000); }
}
static int latin(const char** s) {        /* the next character of UTF-8, 0 if the game has none such */
    const uint8_t* p = (const uint8_t*)*s;
    int n = *p < 0x80 ? 1 : *p < 0xE0 ? 2 : *p < 0xF0 ? 3 : 4, c = n == 1 ? *p : n == 2 ? (*p & 31) << 6 | (p[1] & 63) : 0;
    while (n--) if (**s) ++*s;
    return c < 256 ? c : 0;
}
static void event(const SDL_Event* e) {
    static int buttons;
    switch (e->type) {
    case SDL_QUIT: lx_post(THE_WINDOW, WM_CLOSE, 0, 0); g_lx_quitting |= 2; break;
    case SDL_WINDOWEVENT:
        if (e->window.event == SDL_WINDOWEVENT_FOCUS_GAINED || e->window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            int in = e->window.event == SDL_WINDOWEVENT_FOCUS_GAINED;
            if (in == g_front) break;
            g_front = in;
            if (in) lx_touch_awake(); else all_up();
            lx_post(THE_WINDOW, WM_ACTIVATEAPP, (WPARAM)in, 0);
        } else if (e->window.event == SDL_WINDOWEVENT_SIZE_CHANGED) { SDL_GetRendererOutputSize(g_ren, &g_cw, &g_ch); remember_place(); g_painted = 0; }
        else if (e->window.event == SDL_WINDOWEVENT_MOVED) remember_place();
        else if (e->window.event == SDL_WINDOWEVENT_EXPOSED) g_painted = 0;
        break;
    case SDL_RENDER_DEVICE_RESET: case SDL_RENDER_TARGETS_RESET: forget_textures(); g_painted = 0; break;
    case SDL_KEYDOWN: case SDL_KEYUP: key(&e->key); break;
    case SDL_TEXTINPUT:
        if (lx_ui_open()) { lx_ui_text(e->text.text); break; }
        for (const char* s = e->text.text; *s; ) { int c = latin(&s); if (c) lx_post(THE_WINDOW, WM_CHAR, (WPARAM)c, 1); }
        break;
    /* With the touch controls on, fingers are not a mouse: the game has them all (touch.c). */
    case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP: {
        static SDL_FingerID is[4];
        static int used[4], ww, wh;
        int what = e->type == SDL_FINGERDOWN ? 0 : e->type == SDL_FINGERMOTION ? 1 : 2, i = 0;
        while (i < 4 && !(used[i] && is[i] == e->tfinger.fingerId)) i++;
        if (what && i == 4) break;
        if (!what) {
            if (!touch_on() || lx_ui_open()) break;
            for (i = 0; i < 4 && used[i]; i++) ;
            if (i == 4) break;
            used[i] = 1; is[i] = e->tfinger.fingerId;
        }
        if (what == 2) used[i] = 0;
        SDL_GetWindowSize(g_win, &ww, &wh);
        lx_post(THE_WINDOW, WM_FINGER, (WPARAM)(i << 2 | what), MAKELPARAM((int)(e->tfinger.x * ww), (int)(e->tfinger.y * wh)));
        break; }
    case SDL_MOUSEMOTION:
        if (e->motion.which == SDL_TOUCH_MOUSEID && touch_on() && !lx_ui_open()) break;
        if (e->motion.xrel || e->motion.yrel) g_pad_used = 0;
        if (lx_ui_open()) lx_ui_mouse(e->motion.x, e->motion.y, 0, 0, 0);
        else lx_post(THE_WINDOW, WM_MOUSEMOVE, (WPARAM)buttons, MAKELPARAM(e->motion.x, e->motion.y));
        break;
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: {
        if (e->button.which == SDL_TOUCH_MOUSEID && touch_on() && !lx_ui_open() && !buttons) break;
        int b = e->button.button, down = e->type == SDL_MOUSEBUTTONDOWN, bit = b == SDL_BUTTON_LEFT ? MK_LBUTTON : b == SDL_BUTTON_RIGHT ? MK_RBUTTON : b == SDL_BUTTON_MIDDLE ? 16 : 0;
        if (lx_ui_open()) { g_pad_used = 0; if (down || buttons & bit) lx_ui_mouse(e->button.x, e->button.y, b, down, 0); if (down) buttons |= bit; else buttons &= ~bit; break; }
        if (!bit || (!down && !(buttons & bit))) break;
        if (down) buttons |= bit; else buttons &= ~bit;
        lx_post(THE_WINDOW, bit == MK_LBUTTON ? down ? WM_LBUTTONDOWN : WM_LBUTTONUP : bit == MK_RBUTTON ? down ? WM_RBUTTONDOWN : WM_RBUTTONUP : down ? WM_MBUTTONDOWN : WM_MBUTTONUP, (WPARAM)buttons, MAKELPARAM(e->button.x, e->button.y));
        break; }
    case SDL_MOUSEWHEEL:
        if (lx_ui_open()) lx_ui_mouse(0, 0, 0, 0, e->wheel.y);
        else if (e->wheel.y) lx_post(THE_WINDOW, WM_MOUSEWHEEL, MAKEWPARAM(buttons, e->wheel.y * WHEEL_DELTA), 0);
        break;
    case SDL_CONTROLLERDEVICEADDED: case SDL_CONTROLLERDEVICEREMOVED: pad_find(); break;
    case SDL_CONTROLLERAXISMOTION: if (abs(e->caxis.value) > 12000) lx_touch_awake(); break;
    case SDL_CONTROLLERBUTTONDOWN:
        lx_touch_awake();
        if (!lx_ui_open()) g_tapped |= 1u << (e->cbutton.button & 31);
        if (e->cbutton.which != g_pad_id) {                            /* the one in the hand */
            if (g_pad) SDL_GameControllerClose(g_pad);
            g_pad = NULL;
            for (int i = 0; i < SDL_NumJoysticks(); i++) if (SDL_JoystickGetDeviceInstanceID(i) == e->cbutton.which) { g_pad = SDL_GameControllerOpen(i); g_pad_id = e->cbutton.which; }
        }
        g_pad_used = 1;
        if (lx_ui_open()) pad_nav(e->cbutton.button);
        break;
    case SDL_DROPFILE: SDL_free(e->drop.file); break;
    }
}
/* The touchpad, as if it were a mouse. Slow is fine, fast goes far. */
static void touch(void) {
    static double x, y, last;
    double dx, dy, now = lx_ms(), dt = now - last;
    int b = present_pad_on ? lx_touch(&dx, &dy) : 0, mx, my;
    last = now;
    if (!present_pad_on || (!b && !dx && !dy) || (!g_front && b != 2)) return;
    SDL_Event e = { 0 };
    int ww, wh;
    SDL_GetWindowSize(g_win, &ww, &wh);
    SDL_GetMouseState(&mx, &my);
    if (g_warp_x >= 0) mx = g_warp_x, my = g_warp_y;
    if ((int)x != mx || (int)y != my) x = mx + 0.5, y = my + 0.5;
    if (dx || dy) {
        double v = sqrt(dx * dx + dy * dy) / (dt < 4 ? 4 : dt > 100 ? 100 : dt) * 1000, k = 0.45 + v * 0.35;      /* v: pads in a second */
        if (k > 1.4) k = 1.4;
        x += dx * k * ww; y += dy * k * ww;
        x = x < 0 ? 0 : x > ww - 1 ? ww - 1 : x;
        y = y < 0 ? 0 : y > wh - 1 ? wh - 1 : y;
        lx_touch_put((int)x, (int)y);
        SDL_WarpMouseInWindow(g_win, g_warp_x = (int)x, g_warp_y = (int)y);
        e.type = SDL_MOUSEMOTION; e.motion.x = (int)x; e.motion.y = (int)y; e.motion.xrel = 1;
        event(&e);
    }
    if (b) { memset(&e, 0, sizeof e); e.type = b == 1 ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP; e.button.button = SDL_BUTTON_LEFT; e.button.x = (int)x; e.button.y = (int)y; event(&e); }
}
void lx_pump(void) {
    SDL_Event e;
    static int grabbed, shown = -1;
    if (!g_win) return;
    int up = lx_ui_open();
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_MOUSEMOTION) { lx_touch_seen(e.motion.x, e.motion.y, 0); g_warp_x = e.motion.x; g_warp_y = e.motion.y; }
        else if (e.type == SDL_MOUSEBUTTONDOWN) lx_touch_seen(0, 0, 1);
        event(&e);
    }
    touch();
    pad_repeat();
    if (up && !lx_ui_open()) g_wait_up = 1;
    if (!up && lx_ui_open()) all_up();
    int grab = g_clipped && g_front && !lx_ui_open();
    if (grab != grabbed) SDL_SetWindowMouseGrab(g_win, (grabbed = grab) ? SDL_TRUE : SDL_FALSE);
    int cursor = lx_ui_open() && !g_pad_used;
    if (cursor != shown) SDL_ShowCursor((shown = cursor) ? SDL_ENABLE : SDL_DISABLE);
    double t = lx_ms();
    if (g_new || g_shot || g_painted == 0 || t - g_painted > (lx_ui_open() ? 14 : 100)) paint();
}
void lx_modal_turn(void) {
    if (!g_headless && !g_open) lx_window_open();
    if (!g_win) { Sleep(5); return; }
    if (lx_window_thread()) lx_pump();
    Sleep(4);
}
/* The setup's window is the first thread's; the game's own opens another. */
void lx_window_close(void) {
    if (!g_open) return;
    forget_textures();
    lx_touch_close();
    if (g_pad) SDL_GameControllerClose(g_pad);
    g_pad = NULL; g_pad_id = -1;
    if (g_ren) SDL_DestroyRenderer(g_ren);
    if (g_win) SDL_DestroyWindow(g_win);
    g_ren = NULL; g_win = NULL; g_open = 0;
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER);
}
/* A key's name, for the tests' --key (pad.c's on Windows). */
int present_pad_key_vk(const char* v) {
    static const struct { const char* n; int vk; } k[] = { { "SPACE", VK_SPACE }, { "CTRL", VK_CONTROL }, { "SHIFT", VK_SHIFT }, { "ALT", VK_MENU }, { "TAB", VK_TAB }, { "ENTER", VK_RETURN },
        { "ESCAPE", VK_ESCAPE }, { "BACKSPACE", VK_BACK }, { "UPARROW", VK_UP }, { "DOWNARROW", VK_DOWN }, { "LEFTARROW", VK_LEFT }, { "RIGHTARROW", VK_RIGHT }, { "INS", VK_INSERT }, { "DEL", VK_DELETE },
        { "HOME", VK_HOME }, { "END", VK_END }, { "PGUP", VK_PRIOR }, { "PGDN", VK_NEXT }, { "-", VK_OEM_MINUS }, { "=", VK_OEM_PLUS }, { ",", VK_OEM_COMMA }, { ".", VK_OEM_PERIOD } };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) if (!strcasecmp(v, k[i].n)) return k[i].vk;
    if (((*v | 32) >= 'a' && (*v | 32) <= 'z' && !v[1])) return *v & ~32;
    if (*v >= '0' && *v <= '9' && !v[1]) return *v;
    if ((*v | 32) == 'f' && atoi(v + 1) >= 1 && atoi(v + 1) <= 12) return VK_F1 + atoi(v + 1) - 1;
    return -1;
}
