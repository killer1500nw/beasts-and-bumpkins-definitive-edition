/*
 * Menus, dialogs, messages, the disc's file and an on-screen keyboard on
 * Linux, drawn over the picture: a Steam Deck in its gaming mode shows one
 * window and has no keyboard. Everything works with a controller, the mouse,
 * a finger or the keyboard.
 *
 * The shared sources call Windows' own menu and dialog functions (host.c's
 * title_menu, netui.c's dialogs); those are answered here. One box is up at a
 * time. It is worked on the window's thread only; a box asked for by another
 * thread (chat) is waited for there, and the game goes on underneath.
 */
#define _GNU_SOURCE
#include "lx.h"
#include <SDL.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include "bb.h"
#include "lx_font.h"

SDL_Renderer* lx_renderer(void);
int lx_window_open(void);
int lx_pad_used(void);

/* ---- drawing ---- */

static SDL_Texture* g_font;
#define PAPER 0xF2E9D8u
#define DIM   0x9FA89Cu
#define GOLD  0xE0B050u
#define DARK  0x18221Cu
void lx_ui_forget(void) { if (g_font) SDL_DestroyTexture(g_font); g_font = NULL; }
static int glyph(int c) { return c >= 32 && c < 127 ? c - 32 : c >= 160 ? c - 160 + 95 : '?' - 32; }
static void font_make(void) {
    enum { W = 48 * 16, H = FONT_H * 12 };
    uint32_t* p = (uint32_t*)calloc(W * H, 4);
    for (int g = 0; g < 191; g++) {
        int w = k_adv[g] / 64 + 9, i = 0;
        if (w > 48) w = 48;
        for (const char* s = k_glyph[g]; *s; s++) {
            int n = 1, v = 0;
            if (*s >= '0' && *s <= '9') v = *s - '0'; else if (*s >= 'a' && *s <= 'f') v = *s - 'a' + 10;
            else if (*s >= 'g') n = *s - 'g' + 2; else n = *s - 'G' + 2, v = 15;
            for (; n--; i++) p[(g / 16 * FONT_H + i / w) * W + g % 16 * 48 + i % w] = (uint32_t)(v * 17) << 24 | 0xFFFFFF;
        }
    }
    g_font = SDL_CreateTexture(lx_renderer(), SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, W, H);
    SDL_UpdateTexture(g_font, NULL, p, W * 4);
    SDL_SetTextureBlendMode(g_font, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(g_font, SDL_ScaleModeLinear);
    free(p);
}
static float wide(const char* s, int n, float size) { float w = 0; for (int i = 0; s[i] && (n < 0 || i < n); i++) w += k_adv[glyph((uint8_t)s[i])] / 64.0f * size / 32; return w; }
static void text(float x, float y, float size, uint32_t c, const char* s, int n) {
    float z = size / 32;
    SDL_SetTextureColorMod(g_font, c >> 16 & 255, c >> 8 & 255, c & 255);
    for (int i = 0; s[i] && (n < 0 || i < n); i++) {
        int g = glyph((uint8_t)s[i]), w = k_adv[g] / 64 + 9;
        SDL_Rect a = { g % 16 * 48, g / 16 * FONT_H, w > 48 ? 48 : w, FONT_H };
        SDL_FRect b = { x - 4 * z, y, a.w * z, FONT_H * z };
        SDL_RenderCopyF(lx_renderer(), g_font, &a, &b);
        x += k_adv[g] / 64.0f * z;
    }
}
/* Broken at spaces to fit; without `draw` only counted. The height it takes. */
static float wrapped(float x, float y, float w, float size, uint32_t c, const char* s, int draw) {
    float y0 = y;
    while (*s) {
        int n = 0, cut = 0;
        while (s[n] && s[n] != '\n' && wide(s, n + 1, size) <= w) { if (s[n] == ' ') cut = n; n++; }
        if (s[n] && s[n] != '\n' && cut) n = cut;
        if (!n && s[n] != '\n') n = 1;
        if (draw) text(x, y, size, c, s, n);
        y += size * 1.3f;
        s += n;
        if (*s == ' ' || *s == '\n') s++;
    }
    return y - y0;
}
static void fill(float x, float y, float w, float h, uint32_t c, int a) {
    SDL_FRect r = { x, y, w, h };
    SDL_SetRenderDrawColor(lx_renderer(), c >> 16 & 255, c >> 8 & 255, c & 255, (Uint8)a);
    SDL_RenderFillRectF(lx_renderer(), &r);
}
static void frame(float x, float y, float w, float h, float t, uint32_t c) { fill(x, y, w, t, c, 255); fill(x, y + h - t, w, t, c, 255); fill(x, y, t, h, c, 255); fill(x + w - t, y, t, h, c, 255); }

/* ---- what is up ---- */

enum { NONE, LIST, DIALOG, PROGRESS };
static volatile LONG g_taken;
static volatile int g_kind, g_done;
static int g_osk;                         /* the keyboard: 1 for a field, 2 for the game */
int lx_ui_open(void) { return g_kind != NONE || g_osk; }
int lx_ui_busy(void) { return g_kind != NONE; }
static void turn(void) { if (lx_window_thread() || g_headless || !lx_renderer()) lx_modal_turn(); else Sleep(5); }
static void take(void) { while (InterlockedExchange(&g_taken, 1)) turn(); g_done = 0; g_osk = 0; }
static void drop(void) { g_kind = NONE; g_osk = 0; InterlockedExchange(&g_taken, 0); }
static void wait_done(void) {
    double t = lx_ms();
    while (!g_done && !(g_lx_quitting & 2)) {
        turn();
        /* the window's own thread may be the one that has stopped */
        if (g_headless && lx_ms() - t > 20000) break;
    }
}

static struct { float x, y, w, h; } g_at;     /* the panel, for a click beside it */
static int g_mx = -1, g_my;
static int inside(float x, float y, float w, float h) { return g_mx >= x && g_my >= y && g_mx < x + w && g_my < y + h; }

/* ---- lists: menus and files ---- */

typedef struct { char s[200], right[40]; int f, id; HMENU sub; float y, h; } row;
struct menu { row* r; int n; };
static row* g_row; static int g_rows, g_sel, g_first, g_seen;
static char g_title[200];
static struct { struct menu* m; int sel, first; char title[80]; } g_page[8];
static int g_pages, g_choice, g_files;
static char g_dir[4096];

HMENU WINAPI CreatePopupMenu(void) { return (HMENU)calloc(1, sizeof(struct menu)); }
BOOL WINAPI AppendMenuA(HMENU mv, UINT f, UINT_PTR id, LPCSTR s) {
    struct menu* m = (struct menu*)mv;
    if (!(m->n & 15)) m->r = (row*)realloc(m->r, sizeof(row) * (size_t)(m->n + 16));
    row* r = &m->r[m->n++];
    memset(r, 0, sizeof *r);
    r->f = (int)f;
    if (f & MF_POPUP) r->sub = (HMENU)id; else r->id = (int)id;
    if (s) {
        const char* t = strchr(s, '\t');
        snprintf(r->s, sizeof r->s, "%.*s", t ? (int)(t - s) : (int)strlen(s), s);
        if (t) snprintf(r->right, sizeof r->right, "%s", t + 1);
    }
    return TRUE;
}
static void menu_free(struct menu* m) { for (int i = 0; i < m->n; i++) if (m->r[i].sub) menu_free((struct menu*)m->r[i].sub); free(m->r); free(m); }
static int can(int i) { return i >= 0 && i < g_rows && !(g_row[i].f & (MF_SEPARATOR | MF_GRAYED)); }
static void step(int way) { for (int i = g_sel + way; i >= 0 && i < g_rows; i += way) if (can(i)) { g_sel = i; return; } if (way < 0) g_first = 0; }
static void page_in(void) {
    int p = g_pages - 1;
    g_row = g_page[p].m->r; g_rows = g_page[p].m->n; g_sel = g_page[p].sel; g_first = g_page[p].first;
    strcpy(g_title, g_page[p].title);
    if (!can(g_sel)) { g_sel = -1; step(1); }
}
static void page_push(struct menu* m, const char* title) {
    if (g_pages) { g_page[g_pages - 1].sel = g_sel; g_page[g_pages - 1].first = g_first; }
    if (g_pages == 8) return;
    g_page[g_pages].m = m; g_page[g_pages].sel = -1; g_page[g_pages].first = 0;
    for (int i = 0; i < m->n; i++) if (g_pages && g_page[g_pages].sel < 0 && m->r[i].f & MF_CHECKED) g_page[g_pages].sel = i;      /* where it is now */
    snprintf(g_page[g_pages].title, sizeof g_page[0].title, "%s", title);
    g_pages++;
    page_in();
}

/* the files */
static const char* const* g_exts;
static struct menu g_list;
static void shown_name(const char* u, char* o, int n) {      /* UTF-8 to what the font has */
    int k = 0;
    for (const uint8_t* p = (const uint8_t*)u; *p && k < n - 1; ) {
        int c = *p++;
        if (c >= 0xC0) { int more = c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3, v = more == 1 ? (c & 31) << 6 | (*p & 63) : '?'; while (more-- && *p) p++; c = v < 256 ? v : '?'; }
        o[k++] = (char)c;
    }
    o[k] = 0;
}
static char (*g_name)[256];
static int g_names;
static void file_row(const char* name, const char* shown, int folder) {
    char s[200];
    if (!(g_names & 63)) g_name = realloc(g_name, (size_t)(g_names + 64) * 256);
    snprintf(g_name[g_names], 256, "%s", name);
    shown_name(shown, s, sizeof s);
    AppendMenuA((HMENU)&g_list, folder ? MF_POPUP : MF_STRING, 0, s);
    g_list.r[g_list.n - 1].sub = NULL;
    g_list.r[g_list.n - 1].f = folder ? MF_POPUP : 0;
    g_list.r[g_list.n - 1].id = g_names++;
}
static int by_name(const struct dirent** a, const struct dirent** b) { return strcasecmp((*a)->d_name, (*b)->d_name); }
static void drives(const char* at) {      /* /run/media/deck/CARD, or /run/media/CARD */
    DIR* d = opendir(at);
    char p[600], q[1200];
    struct dirent *e, *f;
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        snprintf(p, sizeof p, "%s/%s", at, e->d_name);
        DIR* s = opendir(p);
        int in = 0;
        if (s && getenv("USER") && !strcmp(e->d_name, getenv("USER"))) while ((f = readdir(s))) if (f->d_name[0] != '.') { snprintf(q, sizeof q, "%s/%s", p, f->d_name); file_row(q, q, 1); in = 1; }
        if (s) { closedir(s); if (!in && (!getenv("USER") || strcmp(e->d_name, getenv("USER")))) file_row(p, p, 1); }
    }
    if (d) closedir(d);
}
static void read_dir(const char* at) {
    struct dirent** e = NULL;
    const char* home = getenv("HOME");
    struct stat st;
    char p[4400];
    snprintf(g_dir, sizeof g_dir, "%s", at);
    free(g_list.r); g_list.r = NULL; g_list.n = 0; g_names = 0;
    if (strcmp(at, "/")) file_row("..", "(one folder up)", 1);
    if (home && !strcmp(at, home)) { drives("/run/media"); drives("/media"); }
    int n = scandir(at, &e, NULL, by_name);
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < n; i++) {
        const char *nm = e[i]->d_name, *x = strrchr(nm, '.');
        if (*nm == '.' || strlen(nm) > 250) continue;
        snprintf(p, sizeof p, "%s/%s", at, nm);
        if (stat(p, &st)) continue;
        int dir = S_ISDIR(st.st_mode), ok = 0;
        for (const char* const* q = g_exts; x && *q; q++) if (!strcasecmp(x + 1, *q)) ok = 1;
        if (pass ? !dir && ok : dir) file_row(nm, nm, dir);
    }
    for (int i = 0; i < n; i++) free(e[i]);
    free(e);
    g_row = g_list.r; g_rows = g_list.n; g_sel = g_rows > 1 && *g_name[0] == '.' ? 1 : 0; g_first = 0;
}
static void go_up(void) { char* s = strrchr(g_dir, '/'); char b[4096]; if (!s || !strcmp(g_dir, "/")) return; strcpy(b, g_dir); b[s == g_dir ? 1 : s - g_dir] = 0; read_dir(b); }

static void list_ok(void) {
    if (!can(g_sel)) return;
    row* r = &g_row[g_sel];
    if (g_files) {
        char p[4400];
        const char* n = g_name[r->id];
        if (!strcmp(n, "..")) { go_up(); return; }
        snprintf(p, sizeof p, "%s%s%s", *n == '/' ? "" : g_dir, *n == '/' || !strcmp(g_dir, "/") ? "" : "/", n);
        if (*n != '/' && !strcmp(g_dir, "/")) snprintf(p, sizeof p, "/%s", n);
        if (r->f & MF_POPUP) read_dir(p); else { snprintf(g_dir, sizeof g_dir, "%s", p); g_choice = 1; g_done = 1; }
    } else if (r->sub) page_push((struct menu*)r->sub, r->s);
    else { g_choice = r->id; g_done = 1; }
}
static void list_nav(int k) {
    if (k == UI_UP) step(-1); else if (k == UI_DOWN || k == UI_TAB) step(1);
    else if (k == UI_PGUP) for (int i = 0; i < 8; i++) step(-1); else if (k == UI_PGDN) for (int i = 0; i < 8; i++) step(1);
    else if (k == UI_HOME) { g_sel = -1; step(1); g_first = 0; } else if (k == UI_END) { g_sel = g_rows; step(-1); }
    else if (k == UI_OK || (k == UI_RIGHT && can(g_sel) && g_row[g_sel].f & MF_POPUP)) list_ok();
    else if (g_files && (k == UI_LEFT || k == UI_ERASE)) go_up();
    else if (k == UI_BACK || k == UI_LEFT || k == UI_ERASE) {
        if (g_pages > 1) { g_pages--; page_in(); }
        else if (k == UI_BACK) { g_choice = 0; g_done = 1; }
    }
}
static void list_draw(int w, int h) {
    float u = h / 30.0f, rh = u * 1.55f, need = 0, pw = wide(g_title, -1, u * 1.15f) + u * 3;
    if (u < 13) u = 13, rh = u * 1.5f;
    for (int i = 0; i < g_rows; i++) {
        float n = wide(g_row[i].s, -1, u) + (*g_row[i].right ? wide(g_row[i].right, -1, u) + u * 2 : 0) + u * 5;
        if (n > pw) pw = n;
        need += g_row[i].f & MF_SEPARATOR ? rh * 0.4f : rh;
    }
    if (pw > w * 0.92f) pw = w * 0.92f;
    if (pw < w * 0.4f) pw = w * 0.4f;
    if (g_files) pw = w * 0.8f;
    float top = u * 2.2f, foot = u * 1.9f, room = h * 0.94f - top - foot, ph = need < room && !g_files ? need : room;
    float x = (w - pw) / 2, y = (h - ph - top - foot) / 2;
    g_at.x = x; g_at.y = y; g_at.w = pw; g_at.h = ph + top + foot;
    fill(0, 0, w, h, 0, 110);
    fill(x, y, pw, g_at.h, DARK, 244);
    frame(x, y, pw, g_at.h, u / 12 + 1, GOLD);
    text(x + u * 1.2f, y + u * 0.45f, u * 1.15f, GOLD, g_title, -1);
    /* the chosen one in sight */
    if (g_sel < g_first) g_first = g_sel < 0 ? 0 : g_sel;
    for (;;) { float s = 0; for (int i = g_first; i <= g_sel && i < g_rows; i++) s += g_row[i].f & MF_SEPARATOR ? rh * 0.4f : rh; if (s <= ph + 1 || g_first >= g_sel) break; g_first++; }
    float yy = y + top;
    int i = g_first;
    for (; i < g_rows; i++) {
        row* r = &g_row[i];
        r->y = yy; r->h = r->f & MF_SEPARATOR ? rh * 0.4f : rh;
        if (yy + r->h > y + top + ph + 1) break;
        if (r->f & MF_SEPARATOR) fill(x + u, yy + r->h / 2, pw - 2 * u, 1, DIM, 120);
        else {
            uint32_t c = r->f & MF_GRAYED ? DIM : PAPER;
            if (i == g_sel) { fill(x + u * 0.5f, yy, pw - u, rh, GOLD, 255); c = DARK; }
            if (r->f & MF_CHECKED) { float d = u * 0.42f; fill(x + u * 1.1f, yy + (rh - d) / 2, d, d, i == g_sel ? DARK : GOLD, 255); }
            float room_ = pw - u * 3.6f - (*r->right ? wide(r->right, -1, u) + u : 0);
            int n = (int)strlen(r->s);
            while (n > 1 && wide(r->s, n, u) > room_) n--;
            text(x + u * 2.1f, yy + (rh - u * 1.25f) / 2, u, c, r->s, n);
            if (*r->right) text(x + pw - u * (r->f & MF_POPUP ? 2.2f : 1.2f) - wide(r->right, -1, u), yy + (rh - u * 1.25f) / 2, u, i == g_sel ? DARK : DIM, r->right, -1);
            if (r->f & MF_POPUP) text(x + pw - u * 1.5f, yy + (rh - u * 1.25f) / 2, u, c, ">", 1);
        }
        yy += r->h;
    }
    g_seen = i;
    if (g_first) text(x + pw - u * 2, y + u * 0.6f, u, DIM, "^", 1);
    if (g_seen < g_rows) text(x + pw - u * 2, y + top + ph + u * 0.4f, u, DIM, "v", 1);
    const char* hint = lx_pad_used() ? g_files ? "A  open     B  cancel     X  one folder up" : "A  choose     B  back" : g_files ? "Enter  open     Esc  cancel     Backspace  one folder up" : "Enter  choose     Esc  back";
    text(x + u * 1.2f, y + top + ph + u * 0.45f, u * 0.8f, DIM, hint, -1);
}
static int list_hit(void) { if (g_mx < g_at.x || g_mx >= g_at.x + g_at.w) return -1; for (int i = g_first; i < g_seen && i < g_rows; i++) if (g_my >= g_row[i].y && g_my < g_row[i].y + g_row[i].h) return i; return -1; }

int lx_menu(HMENU m, int cx, int cy) {
    (void)cx; (void)cy;
    take();
    g_pages = 0; g_files = 0; g_choice = 0;
    page_push((struct menu*)m, BB_NAME);
    g_kind = LIST;
    wait_done();
    drop();
    menu_free((struct menu*)m);
    return g_done ? g_choice : 0;
}
char* lx_ask_file(const char* title, const char* const* exts, char* out, int n) {
    static char last[4096];
    const char* home = getenv("HOME");
    if (!*last) snprintf(last, sizeof last, "%s", home && *home ? home : "/");
    take();
    g_exts = exts; g_files = 1; g_choice = 0;
    snprintf(g_title, sizeof g_title, "%s", title);
    read_dir(last);
    g_kind = LIST;
    wait_done();
    drop();
    if (!g_done || !g_choice) return NULL;
    snprintf(out, (size_t)n, "%s", g_dir);
    snprintf(last, sizeof last, "%s", g_dir);
    if (strrchr(last, '/') > last) *strrchr(last, '/') = 0; else strcpy(last, "/");
    return out;
}

/* ---- dialogs ---- */

enum { C_LABEL, C_EDIT, C_PUSH, C_CHECK, C_RADIO, C_GROUP };
typedef struct { int type, id, on, deflt; float x, y, w, h; char s[1200]; int most, caret; float px, py, pw, ph; } ctl;
static ctl g_c[32];
static int g_n, g_focus;
static float g_dw, g_dh;
static INT_PTR g_result;
static DLGPROC g_proc;
#define THE_DIALOG ((HWND)0x20002)
static ctl* by_id(int id) { for (int i = 0; i < g_n; i++) if (g_c[i].id == id && g_c[i].type != C_LABEL && g_c[i].type != C_GROUP) return &g_c[i]; return NULL; }
static int takes(int i) { return i >= 0 && i < g_n && g_c[i].type != C_LABEL && g_c[i].type != C_GROUP; }
static ctl* ctl_of(HWND h) { ctl* c = (ctl*)h; return c >= g_c && c < g_c + 32 ? c : NULL; }
HWND WINAPI GetDlgItem(HWND h, int id) { (void)h; return (HWND)by_id(id); }
LRESULT WINAPI SendDlgItemMessageA(HWND h, int id, UINT m, WPARAM w, LPARAM l) { ctl* c = by_id(id); (void)h; (void)l; if (c && m == EM_LIMITTEXT) c->most = (int)w; return 0; }
BOOL WINAPI SetDlgItemTextA(HWND h, int id, LPCSTR s) { ctl* c = by_id(id); (void)h; if (!c) return FALSE; snprintf(c->s, sizeof c->s, "%s", s); c->caret = (int)strlen(c->s); return TRUE; }
UINT WINAPI GetDlgItemTextA(HWND h, int id, LPSTR o, int n) { ctl* c = by_id(id); (void)h; snprintf(o, (size_t)n, "%s", c ? c->s : ""); return (UINT)strlen(o); }
BOOL WINAPI CheckRadioButton(HWND h, int a, int b, int id) { (void)h; for (int i = 0; i < g_n; i++) if (g_c[i].type == C_RADIO && g_c[i].id >= a && g_c[i].id <= b) g_c[i].on = g_c[i].id == id; return TRUE; }
BOOL WINAPI CheckDlgButton(HWND h, int id, UINT on) { ctl* c = by_id(id); (void)h; if (c) c->on = on != 0; return c != NULL; }
UINT WINAPI IsDlgButtonChecked(HWND h, int id) { ctl* c = by_id(id); (void)h; return c && c->on ? BST_CHECKED : 0; }
HWND WINAPI SetFocus(HWND h) { ctl* c = ctl_of(h); if (c) g_focus = (int)(c - g_c); return NULL; }
BOOL WINAPI EndDialog(HWND h, INT_PTR r) { (void)h; g_result = r; g_done = 1; return TRUE; }
BOOL WINAPI EnumWindows(WNDENUMPROC f, LPARAM l) { if (g_kind == DIALOG && !g_done) f(THE_DIALOG, l); return TRUE; }
DWORD WINAPI GetWindowThreadProcessId(HWND h, LPDWORD p) { (void)h; if (p) *p = GetCurrentProcessId(); return 1; }
int WINAPI GetClassNameA(HWND h, LPSTR o, int n) { (void)h; return snprintf(o, (size_t)n, "#32770"); }
int WINAPI GetWindowTextA(HWND h, LPSTR o, int n) { (void)h; return snprintf(o, (size_t)n, "%s", g_title); }
BOOL WINAPI IsWindowVisible(HWND h) { return h == THE_DIALOG; }
int lx_dialog_post(HWND h, UINT m, WPARAM w) { if (h != THE_DIALOG) return 0; if (g_kind == DIALOG && !g_done) g_proc(h, WM_COMMAND, m == WM_CLOSE ? IDCANCEL : w, 0); return 1; }

static INT_PTR dialog_run(DLGPROC p, LPARAM l) {
    g_proc = p; g_result = 0;
    for (int i = 0; i < g_n; i++) if (g_c[i].type == C_PUSH && g_c[i].deflt) g_focus = i;
    if (p(THE_DIALOG, WM_INITDIALOG, 0, l)) for (int i = g_n - 1; i >= 0; i--) if (takes(i) && !g_c[g_focus].deflt) g_focus = i;
    g_kind = DIALOG;
    wait_done();
    INT_PTR r = g_result;
    drop();
    return r;
}
INT_PTR WINAPI DialogBoxIndirectParamA(HINSTANCE m, LPCDLGTEMPLATEA t, HWND w, DLGPROC p, LPARAM l) {
    const WORD* q = (const WORD*)(t + 1);
    (void)m; (void)w;
    take();
    q += 2;
    int k = 0;
    for (; *q; q++) if (k < 199) g_title[k++] = (char)*q;
    g_title[k] = 0;
    for (q += 2; *q; q++) {}
    q++;
    g_dw = t->cx; g_dh = t->cy; g_n = 0; g_focus = 0;
    for (int i = 0; i < t->cdit && i < 32; i++) {
        if ((uintptr_t)q & 2) q++;
        const DLGITEMTEMPLATE* d = (const DLGITEMTEMPLATE*)q;
        ctl* c = &g_c[g_n++];
        memset(c, 0, sizeof *c);
        q = (const WORD*)(d + 1) + 1;
        int cls = *q++, b = (int)(d->style & 15);
        c->type = cls == 0x82 ? C_LABEL : cls == 0x81 ? C_EDIT : b == BS_GROUPBOX ? C_GROUP : b == BS_AUTOCHECKBOX ? C_CHECK : b == BS_AUTORADIOBUTTON ? C_RADIO : C_PUSH;
        c->deflt = c->type == C_PUSH && b == BS_DEFPUSHBUTTON;
        c->id = d->id; c->x = d->x; c->y = d->y; c->w = d->cx; c->h = d->cy; c->most = 200;
        for (k = 0; *q; q++) if (k < 1199) c->s[k++] = (char)*q;
        q += 2;
    }
    return dialog_run(p, l);
}
static INT_PTR CALLBACK message(HWND h, UINT m, WPARAM w, LPARAM l) { (void)l; if (m == WM_COMMAND) EndDialog(h, LOWORD(w)); return m == WM_INITDIALOG; }
int WINAPI MessageBoxA(HWND w, LPCSTR s, LPCSTR title, UINT type) {
    static const struct { int type, n; struct { const char* s; int id; } b[3]; } k[] = { { MB_OK, 1, { { "OK", IDOK } } }, { MB_OKCANCEL, 2, { { "OK", IDOK }, { "Cancel", IDCANCEL } } },
        { MB_YESNOCANCEL, 3, { { "Yes", 6 }, { "No", 7 }, { "Cancel", IDCANCEL } } }, { MB_YESNO, 2, { { "Yes", 6 }, { "No", 7 } } }, { MB_RETRYCANCEL, 2, { { "Try again", IDRETRY }, { "Cancel", IDCANCEL } } } };
    int i = 0;
    (void)w;
    if (type & MB_ICONERROR && (type & MB_ICONMASK) == MB_ICONERROR) {     /* perhaps the window's thread is what failed */
        fprintf(stderr, "[message] %s\n", s);
        if (!g_headless) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, s, NULL);
        return IDOK;
    }
    take();
    for (int j = 0; j < 5; j++) if (k[j].type == (int)(type & MB_TYPEMASK)) i = j;
    snprintf(g_title, sizeof g_title, "%s", title ? title : BB_NAME);
    g_n = 0; g_dw = 250;
    /* in the units of a dialog: 7 to the font's size, see dialog_draw */
    float tall = wrapped(0, 0, 230, 7, 0, s, 0);
    g_c[g_n] = (ctl){ .type = C_LABEL, .id = -1, .x = 10, .y = 10, .w = 230, .h = tall }; snprintf(g_c[g_n++].s, sizeof g_c[0].s, "%s", s);
    for (int b = 0; b < k[i].n; b++) { g_c[g_n] = (ctl){ .type = C_PUSH, .id = k[i].b[b].id, .deflt = !b, .x = 240 - 58.0f * (k[i].n - b) + 4, .y = tall + 16, .w = 54, .h = 14 }; snprintf(g_c[g_n++].s, sizeof g_c[0].s, "%s", k[i].b[b].s); }
    g_dh = tall + 38; g_focus = 1;
    int r = (int)dialog_run(message, 0);
    return r ? r : IDCANCEL;
}
static void push(int i) {
    ctl* c = &g_c[i];
    if (!takes(i)) return;
    g_focus = i;
    if (c->type == C_CHECK) c->on ^= 1;
    else if (c->type == C_RADIO) { for (int j = 0; j < g_n; j++) if (g_c[j].type == C_RADIO) g_c[j].on = j == i; }
    else if (c->type == C_PUSH) g_proc(THE_DIALOG, WM_COMMAND, (WPARAM)c->id, 0);
}
static void dialog_nav(int k, int pad) {
    ctl* c = &g_c[g_focus];
    int way = k == UI_DOWN || k == UI_TAB || k == UI_RIGHT ? 1 : k == UI_UP || k == UI_LEFT ? -1 : 0;
    if (c->type == C_EDIT && !pad) {
        int n = (int)strlen(c->s);
        if (k == UI_LEFT) { if (c->caret) c->caret--; return; }
        if (k == UI_RIGHT) { if (c->caret < n) c->caret++; return; }
        if (k == UI_HOME) { c->caret = 0; return; }
        if (k == UI_END) { c->caret = n; return; }
        if (k == UI_DEL) { if (c->caret < n) memmove(c->s + c->caret, c->s + c->caret + 1, (size_t)(n - c->caret)); return; }
        if (k == UI_ERASE) { if (c->caret) { memmove(c->s + c->caret - 1, c->s + c->caret, (size_t)(n - c->caret + 1)); c->caret--; } return; }
    }
    if (way) for (int n = 0, i = g_focus; n < g_n; n++) { i = (i + way + g_n) % g_n; if (takes(i)) { g_focus = i; break; } }
    else if (k == UI_BACK) g_proc(THE_DIALOG, WM_COMMAND, IDCANCEL, 0);
    else if (k == UI_ALT2) g_proc(THE_DIALOG, WM_COMMAND, IDOK, 0);
    else if (k == UI_OK) { if (c->type == C_EDIT && pad) g_osk = 1; else if (c->type == C_EDIT || (!pad && c->type != C_PUSH)) g_proc(THE_DIALOG, WM_COMMAND, IDOK, 0); else push(g_focus); }
}
static void typed(ctl* c, int ch) {
    int n = (int)strlen(c->s);
    if (ch < 32 || n >= c->most) return;
    memmove(c->s + c->caret + 1, c->s + c->caret, (size_t)(n - c->caret + 1));
    c->s[c->caret++] = (char)ch;
}
static void field(ctl* c, float x, float y, float w, float h, float u, int focus) {
    fill(x, y, w, h, 0x0C120E, 255);
    frame(x, y, w, h, focus ? u / 8 + 1 : 1, focus ? GOLD : DIM);
    int from = 0;
    while (from < c->caret && wide(c->s + from, c->caret - from, u) > w - u) from++;
    int n = (int)strlen(c->s + from);
    while (n && wide(c->s + from, n, u) > w - u * 0.7f) n--;
    text(x + u * 0.35f, y + (h - u * 1.25f) / 2, u, PAPER, c->s + from, n);
    if (focus && (SDL_GetTicks() / 500) % 2 == 0) fill(x + u * 0.35f + wide(c->s + from, c->caret - from, u), y + h * 0.18f, u / 12 + 1, h * 0.64f, GOLD, 255);
}
static void dialog_draw(int w, int h) {
    float s = w * 0.94f / g_dw, t = 16;
    if (s > h * 0.93f / (g_dh + t)) s = h * 0.93f / (g_dh + t);
    if (s > h / 195.0f) s = h / 195.0f;
    float u = 7 * s, x = (w - g_dw * s) / 2, y = (h - (g_dh + t) * s) / 2;
    g_at.x = x; g_at.y = y; g_at.w = g_dw * s; g_at.h = (g_dh + t) * s;
    fill(0, 0, w, h, 0, 110);
    fill(x, y, g_at.w, g_at.h, DARK, 246);
    frame(x, y, g_at.w, g_at.h, u / 12 + 1, GOLD);
    text(x + 10 * s, y + 5 * s, u * 1.1f, GOLD, g_title, -1);
    for (int i = 0; i < g_n; i++) {
        ctl* c = &g_c[i];
        float cx = c->px = x + c->x * s, cy = c->py = y + (c->y + t) * s, cw = c->pw = c->w * s, ch = c->ph = c->h * s;
        int f = i == g_focus;
        if (c->type == C_LABEL) { float z = u; while (z > u * 0.6f && wrapped(0, 0, cw + s, z, 0, c->s, 0) > (ch > u * 1.3f ? ch : u * 1.3f) + s) z *= 0.95f; wrapped(cx, cy, cw + s, z, PAPER, c->s, 1); }
        else if (c->type == C_EDIT) field(c, cx, cy, cw, ch, u, f);
        else if (c->type == C_GROUP) { frame(cx, cy + 4 * s, cw, ch - 4 * s, 1, DIM); fill(cx + 5 * s, cy, wide(c->s, -1, u) + 6 * s, u * 1.3f, DARK, 255); text(cx + 8 * s, cy, u, DIM, c->s, -1); }
        else if (c->type == C_PUSH) { fill(cx, cy, cw, ch, f ? GOLD : 0x33443A, 255); text(cx + (cw - wide(c->s, -1, u)) / 2, cy + (ch - u * 1.25f) / 2, u, f ? DARK : PAPER, c->s, -1); }
        else {
            float d = u * 0.95f, z = u;
            while (wide(c->s, -1, z) > cw - d * 1.6f && z > 6) z *= 0.97f;
            if (f) fill(cx - 2 * s, cy - s, cw + 2 * s, ch + s, 0x3B4A33, 255);
            frame(cx, cy + (ch - d) / 2, d, d, d / 9 + 1, f ? GOLD : PAPER);
            if (c->on) fill(cx + d * 0.27f, cy + (ch - d) / 2 + d * 0.27f, d * 0.46f, d * 0.46f, GOLD, 255);
            text(cx + d * 1.5f, cy + (ch - z * 1.25f) / 2, z, PAPER, c->s, -1);
        }
    }
}

/* ---- the keyboard on the screen ---- */

static const char* const k_keys[2][4] = { { "1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm,.-" }, { "!\"&()/:;?@", "QWERTYUIOP", "ASDFGHJKL_", "ZXCVBNM+*=" } };
static const struct { const char* s; int from, to; } k_wide[4] = { { "Shift", 0, 2 }, { "Space", 2, 6 }, { "Erase", 6, 8 }, { "Done", 8, 10 } };
static int g_kx = 4, g_ky = 1, g_up;
static float g_kat[5];                    /* x, y, key width, key height */
static void game_key(int vk, int ch) {
    LPARAM l = 1 | (LPARAM)MapVirtualKeyA((UINT)vk, 0) << 16 | LX_TYPED;
    lx_post(g_wnd, WM_KEYDOWN, (WPARAM)vk, l);
    if (ch) lx_post(g_wnd, WM_CHAR, (WPARAM)ch, l);
    lx_post(g_wnd, WM_KEYUP, (WPARAM)vk, l | (LPARAM)0xC0000000);
}
static ctl g_echo;                        /* what was typed to the game */
static void osk_char(int ch) {
    ctl* c = g_osk == 1 ? &g_c[g_focus] : &g_echo;
    typed(c, ch);
    if (g_osk == 2) game_key(isalnum(ch) ? toupper(ch) : ch == ' ' ? VK_SPACE : ch == '.' ? VK_OEM_PERIOD : ch == ',' ? VK_OEM_COMMA : ch == '-' ? VK_OEM_MINUS : VK_OEM_102, ch);
}
static void osk_erase(void) { ctl* c = g_osk == 1 ? &g_c[g_focus] : &g_echo; if (c->caret) { memmove(c->s + c->caret - 1, c->s + c->caret, strlen(c->s + c->caret) + 1); c->caret--; } if (g_osk == 2) game_key(VK_BACK, 0); }
static void osk_done(void) { if (g_osk == 2) game_key(VK_RETURN, 0); g_osk = 0; }
static void osk_press(void) {
    if (g_ky < 4) { osk_char(k_keys[g_up][g_ky][g_kx]); return; }
    int k = g_kx < 2 ? 0 : g_kx < 6 ? 1 : g_kx < 8 ? 2 : 3;
    if (k == 0) g_up ^= 1; else if (k == 1) osk_char(' '); else if (k == 2) osk_erase(); else osk_done();
}
void lx_keyboard(void) { memset(&g_echo, 0, sizeof g_echo); g_echo.most = 60; g_up = 0; g_osk = 2; }
static void osk_nav(int k, int pad) {
    if (k == UI_UP) g_ky = (g_ky + 4) % 5; else if (k == UI_DOWN) g_ky = (g_ky + 1) % 5;
    else if (k == UI_LEFT) g_kx = g_ky < 4 ? (g_kx + 9) % 10 : g_kx < 2 ? 8 : g_kx < 6 ? 0 : g_kx < 8 ? 2 : 6;
    else if (k == UI_RIGHT) g_kx = g_ky < 4 ? (g_kx + 1) % 10 : g_kx < 2 ? 2 : g_kx < 6 ? 6 : g_kx < 8 ? 8 : 0;
    else if (k == UI_OK) { if (pad) osk_press(); else osk_done(); }
    else if (k == UI_ERASE) osk_erase(); else if (k == UI_ALT) osk_char(' '); else if (k == UI_ALT2) osk_done();
    else if (k == UI_PGUP || k == UI_PGDN) g_up ^= 1; else if (k == UI_BACK) g_osk = 0;
}
static void osk_draw(int w, int h) {
    float u = h / 24.0f, kw = w * 0.8f / 10, kh = h * 0.42f / 5, x = w * 0.1f, y = h - kh * 5 - u * 1.8f;
    ctl* c = g_osk == 1 ? &g_c[g_focus] : &g_echo;
    if (g_osk == 1) fill(0, 0, w, h, 0, 150);
    fill(x - u, y - u * 2.6f, w * 0.8f + 2 * u, h - y + u * 2.6f, DARK, 246);
    frame(x - u, y - u * 2.6f, w * 0.8f + 2 * u, h - y + u * 2.7f, u / 12 + 1, GOLD);
    field(c, x, y - u * 2.1f, w * 0.8f, u * 1.7f, u, 1);
    g_kat[0] = x; g_kat[1] = y; g_kat[2] = kw; g_kat[3] = kh;
    for (int r = 0; r < 4; r++) for (int i = 0; i < 10; i++) {
        int f = r == g_ky && i == g_kx;
        const char* s = k_keys[g_up][r] + i;
        fill(x + i * kw + 2, y + r * kh + 2, kw - 4, kh - 4, f ? GOLD : 0x33443A, 255);
        text(x + i * kw + (kw - wide(s, 1, u)) / 2, y + r * kh + (kh - u * 1.25f) / 2, u, f ? DARK : PAPER, s, 1);
    }
    for (int k = 0; k < 4; k++) {
        float a = x + k_wide[k].from * kw, b = (k_wide[k].to - k_wide[k].from) * kw;
        int f = g_ky == 4 && g_kx >= k_wide[k].from && g_kx < k_wide[k].to;
        fill(a + 2, y + 4 * kh + 2, b - 4, kh - 4, f ? GOLD : k ? 0x33443A : g_up ? 0x6A6A40 : 0x33443A, 255);
        text(a + (b - wide(k_wide[k].s, -1, u)) / 2, y + 4 * kh + (kh - u * 1.25f) / 2, u, f ? DARK : PAPER, k_wide[k].s, -1);
    }
    text(x, h - u * 1.5f, u * 0.72f, DIM, "A  press     X  erase     Y  space     L1  shift     Start  done     B  close", -1);
}

/* ---- the setup's progress ---- */

static char g_what[200]; static int g_percent;
void lx_progress(const char* title, const char* what, int percent) {
    if (percent < 0) { drop(); lx_modal_turn(); return; }
    if (g_kind != PROGRESS) { take(); g_kind = PROGRESS; }
    snprintf(g_title, sizeof g_title, "%s", title);
    if (what) snprintf(g_what, sizeof g_what, "%s", what);
    g_percent = percent;
    lx_modal_turn();
}
static void progress_draw(int w, int h) {
    float u = h / 30.0f, pw = w * 0.6f, ph = u * 7, x = (w - pw) / 2, y = (h - ph) / 2;
    fill(x, y, pw, ph, DARK, 255); frame(x, y, pw, ph, u / 12 + 1, GOLD);
    text(x + u, y + u * 0.6f, u * 1.1f, GOLD, g_title, -1);
    text(x + u, y + u * 2.7f, u, PAPER, g_what, -1);
    fill(x + u, y + u * 4.7f, pw - 2 * u, u, 0x0C120E, 255);
    fill(x + u, y + u * 4.7f, (pw - 2 * u) * g_percent / 100, u, GOLD, 255);
}

/* ---- notes ---- */

static char g_note[200]; static double g_note_until;
void lx_note(const char* s) { snprintf(g_note, sizeof g_note, "%s", s); g_note_until = lx_ms() + 3500; }

/* ---- where input and painting come in ---- */

void lx_ui_nav(int k, int pad) { if (g_osk) osk_nav(k, pad); else if (g_kind == LIST) list_nav(k); else if (g_kind == DIALOG && !g_done) dialog_nav(k, pad); }
void lx_ui_text(const char* s) {
    for (const uint8_t* p = (const uint8_t*)s; *p; ) {
        int c = *p++;
        if (c >= 0xC0) { int more = c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3; c = more == 1 ? (c & 31) << 6 | (*p & 63) : 0; while (more-- && *p) p++; if (c > 255) c = 0; }
        if (!c) continue;
        if (g_osk) osk_char(c);
        else if (g_kind == DIALOG && g_c[g_focus].type == C_EDIT) typed(&g_c[g_focus], c);
        else if (g_kind == DIALOG && c == ' ') push(g_focus);
        else if (g_kind == LIST && isalnum(c))                         /* the next one that begins with it */
            for (int n = 1; n <= g_rows; n++) { int i = (g_sel + n) % g_rows; if (can(i) && tolower((uint8_t)g_row[i].s[0]) == tolower(c)) { g_sel = i; break; } }
    }
}
void lx_ui_mouse(int x, int y, int b, int down, int wheel) {
    if (wheel) { if (g_kind == LIST) for (int i = 0; i < 3; i++) step(wheel > 0 ? -1 : 1); return; }
    g_mx = x; g_my = y;
    if (g_osk) {
        int kx = (int)((x - g_kat[0]) / g_kat[2]), ky = (int)((y - g_kat[1]) / g_kat[3]);
        if (x < g_kat[0] || y < g_kat[1] || kx > 9 || ky > 4) return;
        g_kx = kx; g_ky = ky;
        if (b == SDL_BUTTON_LEFT && down) osk_press();
        return;
    }
    if (g_kind == LIST) {
        int i = list_hit();
        if (can(i)) { g_sel = i; if (b == SDL_BUTTON_LEFT && !down) list_ok(); }
        else if (b && down && !inside(g_at.x, g_at.y, g_at.w, g_at.h) && !g_files) { g_choice = 0; g_done = 1; }
        else if (b == SDL_BUTTON_RIGHT && !down && inside(g_at.x, g_at.y, g_at.w, g_at.h)) list_nav(UI_BACK);
    } else if (g_kind == DIALOG && b == SDL_BUTTON_LEFT && down)
        for (int i = 0; i < g_n; i++) {
            ctl* c = &g_c[i];
            if (!takes(i) || !inside(c->px, c->py, c->pw, c->ph)) continue;
            if (c->type == C_EDIT) {
                g_focus = i; c->caret = (int)strlen(c->s);
                while (c->caret && c->px + 3.5f * c->ph / 13 + wide(c->s, c->caret, 7 * c->ph / 13) > x) c->caret--;
            } else push(i);
            break;
        }
}
void lx_ui_draw(int w, int h) {
    if (!g_font) font_make();
    if (g_kind == LIST) list_draw(w, h); else if (g_kind == DIALOG) dialog_draw(w, h); else if (g_kind == PROGRESS) progress_draw(w, h);
    if (g_osk) osk_draw(w, h);
    double left = g_note_until - lx_ms();
    if (left > 0 && *g_note && g_kind == NONE) {
        float u = h / 32.0f, tw = wide(g_note, -1, u), x = (w - tw) / 2, y = h * 0.09f;
        int a = left < 500 ? (int)(left * 200 / 500) : 200;
        fill(x - u, y - u * 0.3f, tw + 2 * u, u * 1.9f, DARK, a);
        if (left > 250) text(x, y, u, PAPER, g_note, -1);
    }
}

/* ---- the clipboard ---- */

BOOL WINAPI OpenClipboard(HWND w) { (void)w; return lx_renderer() != NULL; }
BOOL WINAPI EmptyClipboard(void) { return TRUE; }
BOOL WINAPI CloseClipboard(void) { return TRUE; }
HANDLE WINAPI SetClipboardData(UINT f, HANDLE h) { (void)f; SDL_SetClipboardText((const char*)h); free(h); return (HANDLE)1; }

/* The disc's file (disc.c): what it may be is said here. */
#include <commdlg.h>
BOOL WINAPI GetOpenFileNameA(OPENFILENAMEA* o) {
    static const char* const exts[] = { "cue", "bin", "img", "iso", "exe", NULL };
    char p[4096];
    return lx_ask_file(o->lpstrTitle, exts, p, sizeof p) && GetFullPathNameA(p, o->nMaxFile, o->lpstrFile, NULL) < o->nMaxFile;
}
