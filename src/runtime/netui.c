/*
 * Playing together: the windows to host, join and talk, and the router.
 *
 * To be reached from the internet a PC behind a router needs the router to pass
 * the port on. Most home routers do so when asked (UPnP; Windows does the
 * asking). It is asked only when the player ticks it, and asked to stop when
 * the game together ends.
 */
#include <winsock2.h>
#include "bb.h"
#include "net.h"
#ifdef _WIN32
#define COBJMACROS
#include <ole2.h>
#include <natupnp.h>
#include <shellapi.h>
#endif
#include <stdlib.h>
#include <string.h>
#include "present/present.h"
#ifdef _WIN32
#pragma comment(lib, "oleaut32.lib")
#endif

/* ------------------------------------------------------------ small windows */

enum { I_NAME = 100, I_ADDR, I_PASS, I_NETWORK, I_TEXT, I_MAP };
typedef struct { WORD* p; WORD* base; DLGTEMPLATE* t; } Dlg;
static void put(Dlg* d, WORD w) { *d->p++ = w; }
static void text(Dlg* d, const char* s) { while (*s) put(d, (BYTE)*s++); put(d, 0); }
static void dlg_begin(Dlg* d, void* mem, const char* title, int w, int h) {
    memset(mem, 0, 4096);
    d->t = (DLGTEMPLATE*)mem;
    d->t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER | DS_SETFONT | DS_SETFOREGROUND;
    d->t->dwExtendedStyle = WS_EX_TOPMOST;
    d->t->cx = (short)w; d->t->cy = (short)h;
    d->p = (WORD*)(d->t + 1);
    put(d, 0); put(d, 0); text(d, title); put(d, 9); text(d, "Segoe UI");
}
static void item(Dlg* d, WORD cls, DWORD style, int id, const char* s, int x, int y, int w, int h) {
    if ((uintptr_t)d->p & 2) d->p++;
    DLGITEMTEMPLATE* i = (DLGITEMTEMPLATE*)d->p;
    i->style = WS_CHILD | WS_VISIBLE | style; i->dwExtendedStyle = 0;
    i->x = (short)x; i->y = (short)y; i->cx = (short)w; i->cy = (short)h; i->id = (WORD)id;
    d->p = (WORD*)(i + 1);
    put(d, 0xFFFF); put(d, cls); text(d, s); put(d, 0);
    d->t->cdit++;
}
#define BUTTON 0x80
#define EDITBOX 0x81
#define LABEL 0x82
#define EDIT_STYLE (WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL)

static char f_name[24], f_addr[120], f_pass[32], f_text[82], f_map[16];
static int f_net;
static void trim(char* s) { char* e = s + strlen(s); while (e > s && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0; size_t n = strspn(s, " \t"); memmove(s, s + n, strlen(s + n) + 1); }
static INT_PTR CALLBACK box(HWND h, UINT m, WPARAM w, LPARAM l) {
    static const struct { int id; char* s; int n; } f[] = { { I_NAME, f_name, sizeof f_name }, { I_ADDR, f_addr, sizeof f_addr }, { I_PASS, f_pass, sizeof f_pass }, { I_TEXT, f_text, sizeof f_text }, { I_MAP, f_map, sizeof f_map } };
    enum { FIELDS = sizeof f / sizeof f[0] };
    if (m == WM_INITDIALOG) {
        for (int i = 0; i < FIELDS; i++) if (GetDlgItem(h, f[i].id)) { SendDlgItemMessageA(h, f[i].id, EM_LIMITTEXT, f[i].n - 1, 0); SetDlgItemTextA(h, f[i].id, f[i].s); }
        if (GetDlgItem(h, I_NETWORK)) CheckDlgButton(h, I_NETWORK, f_net);
        HWND first = GetDlgItem(h, (int)l);
        if (first) { SetFocus(first); SendMessageA(first, EM_SETSEL, 0, -1); return FALSE; }
        return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(w) == IDCANCEL) { EndDialog(h, 0); return TRUE; }
    if (m == WM_COMMAND && LOWORD(w) == IDOK) {
        for (int i = 0; i < FIELDS; i++) if (GetDlgItem(h, f[i].id)) { GetDlgItemTextA(h, f[i].id, f[i].s, f[i].n); trim(f[i].s); }
        if (GetDlgItem(h, I_NETWORK)) f_net = IsDlgButtonChecked(h, I_NETWORK) == BST_CHECKED;
        if (GetDlgItem(h, I_NAME) && !f_name[0]) { SetFocus(GetDlgItem(h, I_NAME)); MessageBeep(MB_OK); return TRUE; }
        if (GetDlgItem(h, I_ADDR) && !f_addr[0]) { SetFocus(GetDlgItem(h, I_ADDR)); MessageBeep(MB_OK); return TRUE; }
        EndDialog(h, 1);
        return TRUE;
    }
    return FALSE;
}
static void remembered(void) {
    present_ini_get("together", "name", "", f_name, sizeof f_name);
    present_ini_get("together", "address", "", f_addr, sizeof f_addr);
    f_net = present_ini_int("together", "internet", 0) != 0;
}
static void warn(void* w, const char* s) { MessageBoxA((HWND)w, s, "Play together", MB_ICONINFORMATION); }

void netui_host(void* w, int mode) {
    static DWORD mem[1024];
    Dlg d;
    remembered();
    dlg_begin(&d, mem, mode == NET_BATTLE ? "Host a battle" : "Host a Co-Op Story", 262, 132);
    item(&d, LABEL, 0, -1, "Your name", 10, 12, 60, 9);
    item(&d, EDITBOX, EDIT_STYLE, I_NAME, "", 74, 10, 178, 13);
    item(&d, BUTTON, BS_AUTOCHECKBOX | WS_GROUP | WS_TABSTOP, I_NETWORK, "Let friends join over the internet", 10, 32, 242, 11);
    item(&d, LABEL, 0, -1, "This asks your router to open a port until you stop hosting. Without it, only PCs on your own network can join.", 22, 45, 230, 20);
    item(&d, LABEL, 0, -1, "Password", 10, 75, 60, 9);
    item(&d, EDITBOX, EDIT_STYLE, I_PASS, "", 74, 73, 178, 13);
    item(&d, LABEL, 0, -1, "Best to set one over the internet.", 74, 89, 178, 9);
    item(&d, BUTTON, BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK, "Host", 146, 110, 50, 14);
    item(&d, BUTTON, WS_TABSTOP, IDCANCEL, "Cancel", 202, 110, 50, 14);
    ClipCursor(NULL);
    if (DialogBoxIndirectParamA(NULL, d.t, (HWND)w, box, I_NAME) != 1) return;
    present_ini_set("together", "name", f_name);
    present_ini_set_int("together", "internet", f_net);
    if (!net_host(NET_PORT, mode, f_name, f_pass, 0)) { warn(w, "The game could not be hosted: another program is using the port."); return; }
    char a[64], s[520];
    local_address(a, sizeof a);
    if (f_net) router_open(NET_PORT);
    _snprintf(s, sizeof s - 1, "You are hosting. Friends choose Multiplayer in the main menu, then Join a game, and type your address.\n\nOn your own network: %s\n%s\n%s",
              a, f_net ? "Over the internet: your router is being asked. The address will be in this menu, under Play together, in a few seconds.\n" : "",
              mode == NET_BATTLE ? "Their names appear beside the villages. Choose the battle's options, and start it when all are there." : "Begin or load any mission: whoever joins comes into it as it is, with a village of their own on your side.");
    s[sizeof s - 1] = 0;
    warn(w, s);
}
void netui_join(void* w) {
    static DWORD mem[1024];
    Dlg d;
    remembered();
    dlg_begin(&d, mem, "Join a game", 252, 118);
    item(&d, LABEL, 0, -1, "Your name", 10, 12, 60, 9);
    item(&d, EDITBOX, EDIT_STYLE, I_NAME, "", 74, 10, 168, 13);
    item(&d, LABEL, 0, -1, "Host's address", 10, 32, 60, 9);
    item(&d, EDITBOX, EDIT_STYLE, I_ADDR, "", 74, 30, 168, 13);
    item(&d, LABEL, 0, -1, "Password", 10, 52, 60, 9);
    item(&d, EDITBOX, EDIT_STYLE, I_PASS, "", 74, 50, 168, 13);
    item(&d, LABEL, 0, -1, "Your game will be replaced by the host's, so save first if you need to. Join only people you trust.", 10, 70, 232, 20);
    item(&d, BUTTON, BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK, "Join", 136, 97, 50, 14);
    item(&d, BUTTON, WS_TABSTOP, IDCANCEL, "Cancel", 192, 97, 50, 14);
    ClipCursor(NULL);
    if (DialogBoxIndirectParamA(NULL, d.t, (HWND)w, box, f_name[0] ? I_ADDR : I_NAME) != 1) return;
    present_ini_set("together", "name", f_name);
    present_ini_set("together", "address", f_addr);
    net_join(f_addr, f_name, f_pass);
}
void netui_map(void* w) {
    static DWORD mem[1024];
    Dlg d;
    strncpy(f_map, ui_map(), sizeof f_map - 1);
    dlg_begin(&d, mem, "Name of the land", 232, 82);
    item(&d, LABEL, 0, -1, "Name", 10, 12, 40, 9);
    item(&d, EDITBOX, EDIT_STYLE, I_MAP, "", 54, 10, 168, 13);
    item(&d, LABEL, 0, -1, "Letters only, up to 15. The same name with the same land options always makes the same map. Leave it empty for a new one each time.", 10, 30, 212, 28);
    item(&d, BUTTON, BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK, "OK", 116, 61, 50, 14);
    item(&d, BUTTON, WS_TABSTOP, IDCANCEL, "Cancel", 172, 61, 50, 14);
    ClipCursor(NULL);
    if (DialogBoxIndirectParamA(NULL, d.t, (HWND)w, box, I_MAP) == 1) ui_map_name(f_map);
}
static BOOL CALLBACK answer(HWND h, LPARAM s) {
    DWORD pid;
    char c[32], t[80];
    GetWindowThreadProcessId(h, &pid);
    GetClassNameA(h, c, sizeof c);
    if (pid != GetCurrentProcessId() || strcmp(c, "#32770") || !IsWindowVisible(h)) return TRUE;
    GetWindowTextA(h, t, sizeof t);
    fprintf(stderr, "[test] window \"%s\"\n", t);
    if (GetDlgItem(h, I_NAME)) SetDlgItemTextA(h, I_NAME, "Tester");
    if (GetDlgItem(h, I_ADDR)) SetDlgItemTextA(h, I_ADDR, (const char*)s);
    if (GetDlgItem(h, I_MAP)) SetDlgItemTextA(h, I_MAP, (const char*)s);
    if (!GetDlgItem(h, I_NAME) && !GetDlgItem(h, I_ADDR) && !GetDlgItem(h, I_MAP)) PostMessageA(h, WM_CLOSE, 0, 0);      /* a message */
    else PostMessageA(h, WM_COMMAND, IDOK, (LPARAM)GetDlgItem(h, IDOK));
    return FALSE;
}
void netui_answer(const char* s) { EnumWindows(answer, (LPARAM)s); }

/* On a thread of its own: the game goes on for the others while one types. */
static volatile LONG g_talking;
static DWORD WINAPI talk(LPVOID unused) {
    static DWORD mem[1024];
    Dlg d;
    (void)unused;
    f_text[0] = 0;
    dlg_begin(&d, mem, "Say something", 240, 44);
    item(&d, EDITBOX, EDIT_STYLE, I_TEXT, "", 10, 8, 220, 13);
    item(&d, BUTTON, BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK, "Send", 124, 25, 50, 14);
    item(&d, BUTTON, WS_TABSTOP, IDCANCEL, "Cancel", 180, 25, 50, 14);
    if (DialogBoxIndirectParamA(NULL, d.t, NULL, box, I_TEXT) == 1) net_chat(f_text);
    SetForegroundWindow(g_wnd);
    InterlockedExchange(&g_talking, 0);
    return 0;
}
void netui_chat(void) {
    if (!net_on || InterlockedExchange(&g_talking, 1)) return;
    ClipCursor(NULL);
    CloseHandle(CreateThread(NULL, 0, talk, NULL, 0, NULL));
}

/* ------------------------------------------------------------ addresses */

void local_address(char* out, int n) {    /* the one the way out goes by; nothing is sent */
    struct sockaddr_in a = { 0 };
    int len = sizeof a;
    a.sin_family = AF_INET; a.sin_port = htons(53); a.sin_addr.s_addr = htonl(0x08080808);
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    strncpy(out, "not known", n);
    if (s == INVALID_SOCKET) return;
    if (!connect(s, (struct sockaddr*)&a, sizeof a) && !getsockname(s, (struct sockaddr*)&a, &len)) {
        BYTE* b = (BYTE*)&a.sin_addr;
        _snprintf(out, n - 1, "%d.%d.%d.%d", b[0], b[1], b[2], b[3]); out[n - 1] = 0;
    }
    closesocket(s);
}

#ifdef _WIN32
static const GUID k_nat = { 0xAE1E00AA, 0x3FD5, 0x403C, { 0x8A, 0x27, 0x2B, 0xBD, 0xC3, 0x0C, 0xD0, 0xE1 } };
static const GUID k_inat = { 0xB171C812, 0xCC76, 0x485A, { 0x94, 0xD8, 0xB6, 0xB3, 0xA2, 0x79, 0x4E, 0x99 } };
#endif
static char g_outside[64];
static volatile LONG g_opened, g_asking;
static int g_port;
const char* router_address(void) { return g_outside; }

static void opened(void) {                /* g_outside: what the router says its address is */
    unsigned a = 0, b = 0;
    InterlockedExchange(&g_opened, 1);
    sscanf(g_outside, "%u.%u", &a, &b);
    /* an address of the provider's own network: nobody outside can reach it */
    if (a == 10 || (a == 172 && b >= 16 && b < 32) || (a == 192 && b == 168) || (a == 100 && b >= 64 && b < 128)) { g_outside[0] = 0; netui_note("Your provider shares its address: see the README"); }
    else if (g_outside[0]) netui_note("Friends can join: your address is in the menu");
    else netui_note("Router: open, but it did not say your address");
}
#ifndef _WIN32
int lx_upnp_open(int port, const char* here, char* outside, int n);
void lx_upnp_close(int port);
static DWORD WINAPI ask(LPVOID unused) {
    char here[64];
    (void)unused;
    local_address(here, sizeof here);
    int r = lx_upnp_open(g_port, here, g_outside, sizeof g_outside);
    if (r > 0) opened();
    else netui_note(r == -2 ? "Router: another PC has the port already" : r ? "Router: it refused. Open TCP port 47621 on it yourself" : "Router: no answer. Open TCP port 47621 on it yourself");
    InterlockedExchange(&g_asking, 0);
    return 0;
}
static DWORD WINAPI unask(LPVOID unused) { (void)unused; lx_upnp_close(g_port); return 0; }
#else
static int same(BSTR a, const wchar_t* b) { return a && !wcscmp(a, b); }
static IStaticPortMappingCollection* mappings(IUPnPNAT** nat) {
    IStaticPortMappingCollection* c = NULL;
    *nat = NULL;
    if (FAILED(CoCreateInstance(&k_nat, NULL, CLSCTX_ALL, &k_inat, (void**)nat))) return NULL;
    IUPnPNAT_get_StaticPortMappingCollection(*nat, &c);
    return c;
}
static DWORD WINAPI ask(LPVOID unused) {
    IUPnPNAT* nat;
    IStaticPortMapping* m = NULL;
    char here[64];
    wchar_t whome[64];
    (void)unused;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    local_address(here, sizeof here);
    MultiByteToWideChar(CP_ACP, 0, here, -1, whome, 64);
    IStaticPortMappingCollection* c = mappings(&nat);
    BSTR tcp = SysAllocString(L"TCP"), me = SysAllocString(whome), what = SysAllocString(L"Beasts & Bumpkins");
    if (!c) netui_note("Router: no answer. Open TCP port 47621 on it yourself");
    else {
        int taken = 0;
        if (SUCCEEDED(IStaticPortMappingCollection_get_Item(c, g_port, tcp, &m)) && m) {
            BSTR who = NULL;
            IStaticPortMapping_get_InternalClient(m, &who);
            taken = !same(who, whome);
            SysFreeString(who);
            IStaticPortMapping_Release(m); m = NULL;
        }
        if (taken) netui_note("Router: another PC has the port already");
        else if (FAILED(IStaticPortMappingCollection_Add(c, g_port, tcp, g_port, me, VARIANT_TRUE, what, &m)) || !m) netui_note("Router: it refused. Open TCP port 47621 on it yourself");
        else {
            BSTR out = NULL;
            IStaticPortMapping_get_ExternalIPAddress(m, &out);
            if (out) WideCharToMultiByte(CP_ACP, 0, out, -1, g_outside, sizeof g_outside, NULL, NULL);
            SysFreeString(out);
            IStaticPortMapping_Release(m);
            opened();
        }
        IStaticPortMappingCollection_Release(c);
    }
    if (nat) IUPnPNAT_Release(nat);
    SysFreeString(tcp); SysFreeString(me); SysFreeString(what);
    CoUninitialize();
    InterlockedExchange(&g_asking, 0);
    return 0;
}
static DWORD WINAPI unask(LPVOID unused) {
    IUPnPNAT* nat;
    (void)unused;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    IStaticPortMappingCollection* c = mappings(&nat);
    BSTR tcp = SysAllocString(L"TCP");
    if (c) { IStaticPortMappingCollection_Remove(c, g_port, tcp); IStaticPortMappingCollection_Release(c); }
    if (nat) IUPnPNAT_Release(nat);
    SysFreeString(tcp);
    CoUninitialize();
    return 0;
}
#endif
void router_open(int port) {
    if (InterlockedExchange(&g_asking, 1)) return;
    g_port = port; g_outside[0] = 0;
    CloseHandle(CreateThread(NULL, 0, ask, NULL, 0, NULL));
}
void router_close(void) {                 /* on a thread: this may be the end of a window's message */
    for (int i = 0; i < 100 && g_asking; i++) Sleep(50);
    g_outside[0] = 0;
    if (!InterlockedExchange(&g_opened, 0)) return;
    HANDLE t = CreateThread(NULL, 0, unask, NULL, 0, NULL);
    if (t) { WaitForSingleObject(t, 8000); CloseHandle(t); }
}
