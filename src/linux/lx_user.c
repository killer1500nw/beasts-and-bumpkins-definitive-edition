/*
 * The window's messages, and the little GDI the game draws two pictures with.
 * There is one window; its picture and input are lx_present.c's.
 */
#define _GNU_SOURCE
#include "lx.h"
#include "bb.h"
#include "present/present_int.h"

#define THE_WINDOW ((HWND)0x10001)
static WNDPROC g_proc;
static WNDCLASSA g_class;

/* ---- the queue ---- */

static pthread_mutex_t g_lk = PTHREAD_MUTEX_INITIALIZER;
#define ROOM 1024
static MSG g_q[ROOM];
static int g_n;
void lx_post(HWND h, UINT m, WPARAM w, LPARAM l) {
    pthread_mutex_lock(&g_lk);
    if (m == WM_MOUSEMOVE && g_n && g_q[g_n - 1].message == m) g_n--;         /* the newest place is enough */
    if (g_n < ROOM) g_q[g_n++] = (MSG){ h, m, w, l, GetTickCount(), { (short)LOWORD(l), (short)HIWORD(l) } };
    pthread_mutex_unlock(&g_lk);
}
int lx_dialog_post(HWND h, UINT m, WPARAM w);
BOOL WINAPI PostMessageA(HWND h, UINT m, WPARAM w, LPARAM l) { if (!lx_dialog_post(h, m, w)) lx_post(h, m, w, l); return TRUE; }
void WINAPI PostQuitMessage(int code) { lx_post(NULL, WM_QUIT, (WPARAM)code, 0); }
BOOL WINAPI PeekMessageA(LPMSG m, HWND w, UINT lo, UINT hi, UINT rm) {
    int got = 0;
    if (lx_window_thread()) lx_pump();
    pthread_mutex_lock(&g_lk);
    for (int i = 0; i < g_n && !got; i++) {
        if ((w && g_q[i].hwnd != w) || ((lo || hi) && g_q[i].message != WM_QUIT && (g_q[i].message < lo || g_q[i].message > hi))) continue;
        *m = g_q[i];
        if (rm & PM_REMOVE) memmove(g_q + i, g_q + i + 1, (size_t)(--g_n - i) * sizeof g_q[0]);
        got = 1;
    }
    pthread_mutex_unlock(&g_lk);
    return got;
}
BOOL WINAPI GetMessageA(LPMSG m, HWND w, UINT lo, UINT hi) { while (!PeekMessageA(m, w, lo, hi, PM_REMOVE)) Sleep(2); return m->message != WM_QUIT; }
BOOL WINAPI WaitMessage(void) { MSG m; while (!PeekMessageA(&m, NULL, 0, 0, 0)) Sleep(2); return TRUE; }

/* A key pressed on a real keyboard sends its letter by itself (LX_TYPED). */
BOOL WINAPI TranslateMessage(const MSG* m) {
    int c = 0, k = (int)m->wParam;
    if (m->message != WM_KEYDOWN) return FALSE;
    if (k == VK_BACK || k == VK_TAB || k == VK_RETURN || k == VK_ESCAPE) c = k;
    else if (!(m->lParam & LX_TYPED)) c = k >= 'A' && k <= 'Z' ? k + (g_lx_keys[VK_SHIFT] ? 0 : 32) : (k >= '0' && k <= '9') || k == ' ' ? k : 0;
    if (c) lx_post(m->hwnd, WM_CHAR, (WPARAM)c, m->lParam);
    return c != 0;
}

LRESULT WINAPI CallWindowProcA(WNDPROC p, HWND h, UINT m, WPARAM w, LPARAM l) { return p ? p(h, m, w, l) : 0; }     /* the game's: lx_native.c */
LRESULT WINAPI SendMessageA(HWND h, UINT m, WPARAM w, LPARAM l) { return h == THE_WINDOW ? CallWindowProcA(g_proc, h, m, w, l) : 0; }
int lx_window_message(UINT m, WPARAM w, LPARAM* l);
LRESULT WINAPI DispatchMessageA(const MSG* m) {
    LPARAM l = m->lParam;
    return m->hwnd != THE_WINDOW || lx_window_message(m->message, m->wParam, &l) ? 0 : SendMessageA(m->hwnd, m->message, m->wParam, l);
}
LRESULT WINAPI DefWindowProcA(HWND h, UINT m, WPARAM w, LPARAM l) { (void)h; (void)w; (void)l; return m == WM_NCCREATE || m == WM_ERASEBKGND; }

/* ---- the window ---- */

ATOM WINAPI RegisterClassA(const WNDCLASSA* c) { g_class = *c; return 0xC001; }
HWND WINAPI CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param) {
    CREATESTRUCTA c = { param, inst, menu, parent, h, w, y, x, (LONG)style, name, cls, ex };
    g_proc = g_class.lpfnWndProc;
    if (!SendMessageA(THE_WINDOW, WM_NCCREATE, 0, (LPARAM)&c)) return NULL;
    return SendMessageA(THE_WINDOW, WM_CREATE, 0, (LPARAM)&c) == -1 ? NULL : THE_WINDOW;
}
LONG_PTR WINAPI SetWindowLongPtrA(HWND h, int i, LONG_PTR v) { LONG_PTR was = (LONG_PTR)g_proc; (void)h; if (i != (int)GWLP_WNDPROC) return 0; g_proc = (WNDPROC)v; return was; }
BOOL WINAPI ShowWindow(HWND h, int how) { (void)how; SendMessageA(h, WM_SHOWWINDOW, TRUE, 0); SendMessageA(h, WM_SIZE, 0, MAKELPARAM(640, 480)); return FALSE; }
BOOL WINAPI UpdateWindow(HWND h) { (void)h; return TRUE; }
HDC WINAPI BeginPaint(HWND h, PAINTSTRUCT* p) { (void)h; memset(p, 0, 64); return NULL; }
BOOL WINAPI EndPaint(HWND h, const PAINTSTRUCT* p) { (void)h; (void)p; return TRUE; }
int WINAPI GetSystemMetrics(int i) { return i == SM_CXSCREEN || i == SM_CXFULLSCREEN ? 640 : i == SM_CYSCREEN || i == SM_CYFULLSCREEN ? 480 : 0; }
BOOL WINAPI GetClientRect(HWND h, LPRECT r) { int w, k; (void)h; present_client(&w, &k); *r = (RECT){ 0, 0, w, k }; return TRUE; }
BOOL WINAPI EqualRect(const RECT* a, const RECT* b) { return !memcmp(a, b, sizeof *a); }
int WINAPI MapWindowPoints(HWND a, HWND b, LPPOINT p, UINT n) { (void)a; (void)b; (void)p; (void)n; return 0; }     /* the screen's points are the window's */
BOOL WINAPI ClientToScreen(HWND h, LPPOINT p) { (void)h; (void)p; return TRUE; }
HCURSOR WINAPI SetCursor(HCURSOR c) { (void)c; return NULL; }
HICON WINAPI LoadIconA(HINSTANCE m, LPCSTR name) { (void)m; (void)name; return (HICON)0x1C0; }
HCURSOR WINAPI LoadCursorA(HINSTANCE m, LPCSTR name) { (void)m; (void)name; return (HCURSOR)0x1C1; }
SHORT WINAPI GetKeyState(int vk) { return g_lx_keys[vk & 255] ? (SHORT)0x8000 : 0; }
BOOL WINAPI MessageBeep(UINT t) { (void)t; return TRUE; }
UINT WINAPI MapVirtualKeyA(UINT vk, UINT how) {   /* a key's place on a PC keyboard */
    static const char rows[3][11] = { "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" };
    static const uint8_t first[3] = { 0x10, 0x1E, 0x2C };
    static const struct { uint8_t vk, sc; } k[] = { { VK_ESCAPE, 1 }, { '0', 0x0B }, { VK_OEM_MINUS, 0x0C }, { VK_OEM_PLUS, 0x0D }, { VK_BACK, 0x0E }, { VK_TAB, 0x0F }, { VK_RETURN, 0x1C },
        { VK_CONTROL, 0x1D }, { VK_SHIFT, 0x2A }, { VK_MENU, 0x38 }, { VK_SPACE, 0x39 }, { VK_HOME, 0x47 }, { VK_UP, 0x48 }, { VK_PRIOR, 0x49 }, { VK_SUBTRACT, 0x4A }, { VK_LEFT, 0x4B },
        { VK_RIGHT, 0x4D }, { VK_ADD, 0x4E }, { VK_END, 0x4F }, { VK_DOWN, 0x50 }, { VK_NEXT, 0x51 }, { VK_INSERT, 0x52 }, { VK_DELETE, 0x53 }, { VK_F11, 0x57 }, { VK_F12, 0x58 },
        { VK_OEM_COMMA, 0x33 }, { VK_OEM_PERIOD, 0x34 }, { VK_OEM_2, 0x35 }, { VK_OEM_1, 0x27 }, { VK_OEM_7, 0x28 }, { VK_OEM_3, 0x29 }, { VK_OEM_4, 0x1A }, { VK_OEM_6, 0x1B }, { VK_OEM_5, 0x2B }, { VK_OEM_102, 0x56 } };
    (void)how;
    if (vk >= '1' && vk <= '9') return vk - '1' + 2;
    if (vk >= VK_F1 && vk <= VK_F10) return vk - VK_F1 + 0x3B;
    if (vk >= 'A' && vk <= 'Z') for (int r = 0; r < 3; r++) { const char* c = strchr(rows[r], (int)vk); if (c) return (UINT)(first[r] + (c - rows[r])); }
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) if (k[i].vk == vk) return k[i].sc;
    return 0;
}

/* ---- GDI ---- */

typedef struct { int kind, w, h, bpp, pitch, own; uint8_t *mem, *top; int step; RGBQUAD c[256]; int nc; } bitmap;      /* top: the first row, step: to the next */
typedef struct { int kind; bitmap* b; } context;
enum { K_BITMAP = 0x424D, K_DC = 0x4443 };
static bitmap* bm(HGDIOBJ o) { bitmap* b = (bitmap*)o; return VA(o) > 0x10000 && b->kind == K_BITMAP ? b : NULL; }
static bitmap* bitmap_new(const BITMAPINFOHEADER* h, const RGBQUAD* c, void* bits) {
    bitmap* b = (bitmap*)calloc(1, sizeof *b);
    b->kind = K_BITMAP; b->w = (int)h->biWidth; b->h = abs((int)h->biHeight); b->bpp = h->biBitCount;
    b->pitch = (b->w * b->bpp + 31) / 32 * 4;
    b->own = !bits;
    b->mem = bits ? (uint8_t*)bits : (uint8_t*)calloc(1, (size_t)b->pitch * b->h + 16);
    b->step = h->biHeight < 0 ? b->pitch : -b->pitch;
    b->top = h->biHeight < 0 ? b->mem : b->mem + (size_t)b->pitch * (b->h - 1);
    b->nc = b->bpp <= 8 ? h->biClrUsed ? (int)h->biClrUsed : 1 << b->bpp : 0;
    if (b->nc && c) memcpy(b->c, c, (size_t)b->nc * 4);
    return b;
}
HBITMAP WINAPI CreateDIBSection(HDC dc, const BITMAPINFO* bi, UINT use, void** bits, HANDLE sec, DWORD off) {
    (void)dc; (void)use; (void)sec; (void)off;
    bitmap* b = bitmap_new(&bi->bmiHeader, bi->bmiColors, NULL);
    *bits = b->mem;
    return b;
}
HANDLE WINAPI LoadImageA(HINSTANCE m, LPCSTR name, UINT type, int w, int h, UINT f) {
    (void)w; (void)h;
    HRSRC r = type == IMAGE_BITMAP && !(f & LR_LOADFROMFILE) ? FindResourceA(m, name, RT_BITMAP) : NULL;
    if (!r) { if (type == IMAGE_BITMAP) fprintf(stderr, "[gdi] LoadImage(%p, flags %X): none\n", (const void*)name, f); return type == IMAGE_BITMAP ? NULL : (HANDLE)0x1C0; }
    BITMAPINFO* bi = (BITMAPINFO*)LoadResource(m, r);
    int nc = bi->bmiHeader.biBitCount <= 8 ? bi->bmiHeader.biClrUsed ? (int)bi->bmiHeader.biClrUsed : 1 << bi->bmiHeader.biBitCount : 0;
    bitmap* b = bitmap_new(&bi->bmiHeader, bi->bmiColors, NULL);
    memcpy(b->mem, (uint8_t*)bi + bi->bmiHeader.biSize + nc * 4, (size_t)b->pitch * b->h);
    return b;
}
HDC WINAPI CreateCompatibleDC(HDC dc) { context* c = (context*)calloc(1, sizeof *c); (void)dc; c->kind = K_DC; return (HDC)c; }
BOOL WINAPI DeleteDC(HDC dc) { free(dc); return TRUE; }
HGDIOBJ WINAPI SelectObject(HDC dc, HGDIOBJ o) { context* c = (context*)dc; HGDIOBJ was = c->b ? (HGDIOBJ)c->b : (HGDIOBJ)1; c->b = bm(o); return was; }
BOOL WINAPI DeleteObject(HGDIOBJ o) { bitmap* b = bm(o); if (b) { if (b->own) free(b->mem); b->kind = 0; free(b); } return TRUE; }
HGDIOBJ WINAPI GetStockObject(int i) { return (HGDIOBJ)(uintptr_t)(0x100 + i); }
BOOL WINAPI GdiFlush(void) { return TRUE; }
int WINAPI GetObjectA(HGDIOBJ o, int n, LPVOID out) {
    bitmap* b = bm(o);
    if (!b) return 0;
    BITMAP v = { 0, b->w, b->h, b->pitch, 1, (WORD)b->bpp, b->mem };
    memcpy(out, &v, (size_t)n < sizeof v ? (size_t)n : sizeof v);
    return (int)sizeof v;
}
static uint32_t get(const bitmap* b, int x, int y) {        /* 0x00RRGGBB */
    const uint8_t* r = b->top + (ptrdiff_t)y * b->step;
    if (b->bpp <= 8) { int k = b->bpp == 8 ? r[x] : b->bpp == 4 ? r[x / 2] >> (x & 1 ? 0 : 4) & 15 : r[x / 8] >> (7 - (x & 7)) & 1; return b->c[k].rgbRed << 16 | b->c[k].rgbGreen << 8 | b->c[k].rgbBlue; }
    if (b->bpp == 16) { uint32_t v = ((const uint16_t*)r)[x]; return (v >> 10 & 31) << 19 | (v >> 5 & 31) << 11 | (v & 31) << 3; }
    r += x * (b->bpp / 8);
    return r[2] << 16 | r[1] << 8 | r[0];
}
static void set(bitmap* b, int x, int y, uint32_t c) {
    uint8_t* r = b->top + (ptrdiff_t)y * b->step;
    static uint32_t last = ~0u; static bitmap* whose; static uint8_t as;
    if (b->bpp == 8) {
        if (c != last || whose != b) {
            int best = 1 << 30;
            for (int i = 0; i < b->nc && best; i++) {
                int dr = b->c[i].rgbRed - (int)(c >> 16 & 255), dg = b->c[i].rgbGreen - (int)(c >> 8 & 255), db = b->c[i].rgbBlue - (int)(c & 255), d = dr * dr + dg * dg + db * db;
                if (d < best) best = d, as = (uint8_t)i;
            }
            last = c; whose = b;
        }
        r[x] = as;
    } else if (b->bpp == 16) ((uint16_t*)r)[x] = (uint16_t)((c >> 19 & 31) << 10 | (c >> 11 & 31) << 5 | (c >> 3 & 31));
    else { r += x * (b->bpp / 8); r[0] = (uint8_t)c; r[1] = (uint8_t)(c >> 8); r[2] = (uint8_t)(c >> 16); }
}
static uint32_t swapped(uint32_t c) { return (c & 255) << 16 | (c & 0xFF00) | (c >> 16 & 255); }
COLORREF WINAPI GetPixel(HDC dc, int x, int y) { bitmap* b = ((context*)dc)->b; return !b || x < 0 || y < 0 || x >= b->w || y >= b->h ? ~0ul : swapped(get(b, x, y)); }
COLORREF WINAPI SetPixel(HDC dc, int x, int y, COLORREF c) { bitmap* b = ((context*)dc)->b; if (!b || x < 0 || y < 0 || x >= b->w || y >= b->h) return ~0ul; set(b, x, y, swapped((uint32_t)c)); return GetPixel(dc, x, y); }
BOOL WINAPI StretchBlt(HDC d, int dx, int dy, int dw, int dh, HDC s, int sx, int sy, int sw, int sh, DWORD rop) {
    bitmap *a = ((context*)d)->b, *b = ((context*)s)->b;
    (void)rop;
    if (!a || !b || dw <= 0 || dh <= 0) return FALSE;
    for (int y = 0; y < dh; y++) for (int x = 0; x < dw; x++) {
        int u = sx + x * sw / dw, v = sy + y * sh / dh;
        if (dx + x >= 0 && dy + y >= 0 && dx + x < a->w && dy + y < a->h && u >= 0 && v >= 0 && u < b->w && v < b->h) set(a, dx + x, dy + y, get(b, u, v));
    }
    return TRUE;
}
