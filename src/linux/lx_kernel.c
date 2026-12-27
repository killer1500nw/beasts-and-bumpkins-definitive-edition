/*
 * Files, threads, time and the rest of KERNEL32 and WINMM, on Linux.
 *
 * Paths have '\' and any letter case until lx_path, just before the system is
 * asked: "\home\deck\..." is a full one. The C runtime inside the game asks
 * for a few things about characters; code page 1252 is answered as Latin-1.
 */
#define _GNU_SOURCE
#include "lx.h"
#include <mmsystem.h>
#include <shlwapi.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>
#include "bb.h"

static __thread DWORD t_err;
DWORD WINAPI GetLastError(void) { return t_err; }
void WINAPI SetLastError(DWORD e) { t_err = e; }
static BOOL err(void) {
    t_err = errno == ENOENT ? ERROR_FILE_NOT_FOUND : errno == ENOTDIR ? ERROR_PATH_NOT_FOUND : errno == EEXIST ? ERROR_ALREADY_EXISTS : ERROR_ACCESS_DENIED;
    return FALSE;
}

/* ---- names ---- */

char* lx_path(const char* name, char out[4096]) {
    size_t n = 0;
    for (; name[n] && n < 4000; n++) out[n] = name[n] == '\\' ? '/' : name[n];
    out[n] = 0;
    if (!n || !access(out, F_OK)) return out;
    /* Each part that is not there by its own letters is looked for by others. */
    for (char* p = out + (*out == '/'); *p; ) {
        char* e = strchrnul(p, '/');
        char c = *e;
        *e = 0;
        if (access(out, F_OK)) {
            char s = p > out ? p[-1] : 0;
            if (s) p[-1] = 0;
            DIR* d = opendir(s ? *out ? out : "/" : ".");
            if (s) p[-1] = s;
            struct dirent* f = NULL;
            while (d && (f = readdir(d))) if (!strcasecmp(f->d_name, p)) { memcpy(p, f->d_name, strlen(p)); break; }
            if (d) closedir(d);
            if (!f) { *e = c; return out; }
        }
        *e = c;
        p = c ? e + 1 : e;
    }
    return out;
}
FILE* lx_fopen(const char* path, const char* mode) { char p[4096]; return fopen(lx_path(path, p), mode); }
FILE* lx_freopen(const char* path, const char* mode, FILE* f) { char p[4096]; return freopen(lx_path(path, p), mode, f); }

DWORD WINAPI GetFullPathNameA(LPCSTR name, DWORD room, LPSTR out, LPSTR* leaf) {
    char b[4096], r[4096];
    size_t n = 0;
    if (*name != '/' && *name != '\\') { if (!getcwd(b, 2048)) strcpy(b, "/"); strcat(b, "/"); } else b[0] = 0;
    strncat(b, name, 2000);
    for (char* p = b; *p; ) {              /* no "//", "." or ".." */
        while (*p == '/' || *p == '\\') p++;
        size_t k = strcspn(p, "/\\");
        if (k == 2 && !memcmp(p, "..", 2)) { while (n && r[--n] != '\\') {} }
        else if (k && !(k == 1 && *p == '.')) { r[n++] = '\\'; memcpy(r + n, p, k); n += k; }
        p += k;
    }
    if (!n) r[n++] = '\\';
    r[n] = 0;
    if (n + 1 > room) return (DWORD)n + 1;
    strcpy(out, r);
    if (leaf) *leaf = strrchr(out, '\\') + 1;
    return (DWORD)n;
}
DWORD WINAPI GetModuleFileNameA(HMODULE m, LPSTR out, DWORD n) {
    char b[4096];
    ssize_t k = readlink("/proc/self/exe", b, sizeof b - 1);
    (void)m;
    b[k > 0 ? k : 0] = 0;
    return GetFullPathNameA(b, n, out, NULL);
}
HMODULE WINAPI GetModuleHandleA(LPCSTR name) { (void)name; return NULL; }
DWORD WINAPI GetTempPathA(DWORD n, LPSTR out) { const char* t = getenv("TMPDIR"); snprintf(out, n, "%s\\", t && *t ? t : "/tmp"); return (DWORD)strlen(out); }
BOOL WINAPI SetCurrentDirectoryA(LPCSTR name) { char p[4096]; return !chdir(lx_path(name, p)) || err(); }
BOOL WINAPI PathRelativePathToA(LPSTR out, LPCSTR from, DWORD a, LPCSTR to, DWORD b) {
    (void)a; (void)b;
    out[0] = 0;
    for (const char* p = from; *p; p++) if (*p == '\\' && p[1] && strlen(out) < MAX_PATH - 8) strcat(out, "..\\");
    if (strlen(out) + strlen(to) >= MAX_PATH) return FALSE;
    strcat(out, to + (*to == '\\'));
    return TRUE;
}

/* ---- handles ---- */

typedef struct { int kind, fd, set, manual, busy; pthread_mutex_t m; pthread_cond_t c; LPTHREAD_START_ROUTINE fn; void* arg; DWORD code; long tid; DIR* dir; char at[4096], pat[256]; } obj;
enum { O_FILE = 0x4C58, O_THREAD, O_EVENT, O_FIND };
static obj* fresh(int kind) {
    obj* o = (obj*)calloc(1, sizeof *o);
    pthread_condattr_t a;
    o->kind = kind; o->fd = -1; o->busy = 1;
    pthread_mutex_init(&o->m, NULL);
    pthread_condattr_init(&a); pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&o->c, &a);
    return o;
}
static void drop(obj* o) { if (InterlockedDecrement((LONG*)&o->busy) == 0) { if (o->fd >= 0) close(o->fd); if (o->dir) closedir(o->dir); o->kind = 0; free(o); } }
static obj* is(HANDLE h, int kind) { obj* o = (obj*)h; return VA(h) > 0x10000 && VA(h) < 0xFFFF0000u && o->kind == kind ? o : NULL; }
BOOL WINAPI CloseHandle(HANDLE h) {
    if (VA(h) <= 0x10000 || h == INVALID_HANDLE_VALUE) return FALSE;
    drop((obj*)h);
    return TRUE;
}

/* ---- files ---- */

static int fd_of(HANDLE h) { obj* o = is(h, O_FILE); return o ? o->fd : -1; }
static void to_filetime(const struct timespec* t, LPFILETIME f) {
    ULONGLONG v = ((ULONGLONG)t->tv_sec + 11644473600ull) * 10000000ull + t->tv_nsec / 100;
    f->dwLowDateTime = (DWORD)v; f->dwHighDateTime = (DWORD)(v >> 32);
}
HANDLE WINAPI CreateFileA(LPCSTR name, DWORD access_, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD attr, HANDLE t) {
    char p[4096];
    struct stat st;
    (void)share; (void)sa; (void)attr; (void)t;
    int f = access_ & GENERIC_WRITE ? access_ & GENERIC_READ ? O_RDWR : O_WRONLY : O_RDONLY;
    f |= disp == CREATE_ALWAYS ? O_CREAT | O_TRUNC : disp == CREATE_NEW ? O_CREAT | O_EXCL : disp == OPEN_ALWAYS ? O_CREAT : disp == TRUNCATE_EXISTING ? O_TRUNC : 0;
    int fd = open64(lx_path(name, p), f | O_CLOEXEC, 0666);
    if (fd < 0) { err(); return INVALID_HANDLE_VALUE; }
    if (!fstat(fd, &st) && S_ISDIR(st.st_mode)) { close(fd); t_err = ERROR_ACCESS_DENIED; return INVALID_HANDLE_VALUE; }
    obj* o = fresh(O_FILE);
    o->fd = fd;
    t_err = 0;
    return o;
}
BOOL WINAPI ReadFile(HANDLE h, LPVOID to, DWORD n, LPDWORD got, LPVOID ov) {
    DWORD done = 0;
    (void)ov;
    while (done < n) {
        ssize_t k = read(fd_of(h), (char*)to + done, n - done);
        if (k < 0 && errno == EINTR) continue;
        if (k < 0) { if (got) *got = done; return err(); }
        if (!k) break;
        done += (DWORD)k;
    }
    if (got) *got = done;
    return TRUE;
}
BOOL WINAPI WriteFile(HANDLE h, LPCVOID from, DWORD n, LPDWORD did, LPVOID ov) {
    DWORD done = 0;
    (void)ov;
    while (done < n) {
        ssize_t k = write(fd_of(h), (const char*)from + done, n - done);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) { if (did) *did = done; return err(); }
        done += (DWORD)k;
    }
    if (did) *did = done;
    return TRUE;
}
BOOL WINAPI SetFilePointerEx(HANDLE h, LARGE_INTEGER to, LARGE_INTEGER* at, DWORD from) {
    off64_t r = lseek64(fd_of(h), to.QuadPart, from == FILE_BEGIN ? SEEK_SET : from == FILE_CURRENT ? SEEK_CUR : SEEK_END);
    if (r < 0) return err();
    if (at) at->QuadPart = r;
    return TRUE;
}
DWORD WINAPI SetFilePointer(HANDLE h, LONG lo, LONG* hi, DWORD from) {
    LARGE_INTEGER p, r;
    if (hi) { p.LowPart = (DWORD)lo; p.HighPart = *hi; } else p.QuadPart = lo;
    if (!SetFilePointerEx(h, p, &r, from)) return ~0ul;
    if (hi) *hi = r.HighPart;
    t_err = 0;
    return r.LowPart;
}
DWORD WINAPI GetFileSize(HANDLE h, LPDWORD hi) { struct stat64 s; if (fstat64(fd_of(h), &s)) { err(); return ~0ul; } if (hi) *hi = (DWORD)((ULONGLONG)s.st_size >> 32); return (DWORD)s.st_size; }
BOOL WINAPI SetEndOfFile(HANDLE h) { int fd = fd_of(h); return !ftruncate64(fd, lseek64(fd, 0, SEEK_CUR)) || err(); }
BOOL WINAPI FlushFileBuffers(HANDLE h) { return !fsync(fd_of(h)) || err(); }
DWORD WINAPI GetFileType(HANDLE h) {
    struct stat s;
    if (h == (HANDLE)STD_ERROR_HANDLE) return isatty(2) || (!fstat(2, &s) && S_ISREG(s.st_mode)) ? FILE_TYPE_DISK : FILE_TYPE_UNKNOWN;    /* started from Steam: a log instead */
    return is(h, O_FILE) ? FILE_TYPE_DISK : FILE_TYPE_UNKNOWN;
}
HANDLE WINAPI GetStdHandle(DWORD n) { return (HANDLE)n; }
BOOL WINAPI GetFileTime(HANDLE h, LPFILETIME c, LPFILETIME a, LPFILETIME w) {
    struct stat64 s;
    if (fstat64(fd_of(h), &s)) return err();
    if (c) to_filetime(&s.st_mtim, c);
    if (a) to_filetime(&s.st_atim, a);
    if (w) to_filetime(&s.st_mtim, w);
    return TRUE;
}
BOOL WINAPI GetFileAttributesExA(LPCSTR name, int level, LPVOID out) {
    char p[4096];
    struct stat64 s;
    WIN32_FILE_ATTRIBUTE_DATA* d = (WIN32_FILE_ATTRIBUTE_DATA*)out;
    (void)level;
    if (stat64(lx_path(name, p), &s)) return err();
    memset(d, 0, sizeof *d);
    d->dwFileAttributes = S_ISDIR(s.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    d->nFileSizeLow = (DWORD)s.st_size; d->nFileSizeHigh = (DWORD)((ULONGLONG)s.st_size >> 32);
    to_filetime(&s.st_mtim, &d->ftLastWriteTime);
    return TRUE;
}
DWORD WINAPI GetFileAttributesA(LPCSTR name) { WIN32_FILE_ATTRIBUTE_DATA d; return GetFileAttributesExA(name, 0, &d) ? d.dwFileAttributes : INVALID_FILE_ATTRIBUTES; }
BOOL WINAPI SetFileAttributesA(LPCSTR name, DWORD a) { char p[4096]; return a & FILE_ATTRIBUTE_READONLY || !chmod(lx_path(name, p), 0644) || err(); }
BOOL WINAPI CreateDirectoryA(LPCSTR name, LPSECURITY_ATTRIBUTES sa) {
    char p[4096];
    (void)sa;
    lx_path(name, p);
    size_t n = strlen(p);
    while (n > 1 && p[n - 1] == '/') p[--n] = 0;
    return !mkdir(p, 0777) || err();
}
BOOL WINAPI DeleteFileA(LPCSTR name) { char p[4096]; return !unlink(lx_path(name, p)) || err(); }
BOOL WINAPI MoveFileExA(LPCSTR from, LPCSTR to, DWORD flags) { char a[4096], b[4096]; (void)flags; return !rename(lx_path(from, a), lx_path(to, b)) || err(); }
BOOL WINAPI CopyFileA(LPCSTR from, LPCSTR to, BOOL keep) {
    static const DWORD room = 1u << 20;
    HANDLE a = CreateFileA(from, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL), b;
    if (a == INVALID_HANDLE_VALUE) return FALSE;
    b = CreateFileA(to, GENERIC_WRITE, 0, NULL, keep ? CREATE_NEW : CREATE_ALWAYS, 0, NULL);
    char* buf = (char*)malloc(room);
    DWORD n = 0, did;
    BOOL ok = b != INVALID_HANDLE_VALUE && buf;
    while (ok && (ok = ReadFile(a, buf, room, &n, NULL)) && n) ok = WriteFile(b, buf, n, &did, NULL) && did == n;
    free(buf); CloseHandle(a);
    if (b != INVALID_HANDLE_VALUE) CloseHandle(b);
    return ok;
}
BOOL WINAPI FindNextFileA(HANDLE h, WIN32_FIND_DATAA* d) {     /* "folder\*" is all that is asked for */
    obj* o = is(h, O_FIND);
    struct dirent* e;
    char p[4096 + 300];
    WIN32_FILE_ATTRIBUTE_DATA a;
    while (o && (e = readdir(o->dir))) {
        if (strlen(e->d_name) >= MAX_PATH) continue;
        snprintf(p, sizeof p, "%s/%s", o->at, e->d_name);
        if (!GetFileAttributesExA(p, 0, &a)) continue;
        memset(d, 0, sizeof *d);
        memcpy(d, &a, sizeof a);
        strcpy(d->cFileName, e->d_name);
        return TRUE;
    }
    t_err = ERROR_NO_MORE_FILES;
    return FALSE;
}
HANDLE WINAPI FindFirstFileA(LPCSTR pattern, WIN32_FIND_DATAA* d) {
    char b[MAX_PATH + 4], p[4096];
    snprintf(b, sizeof b, "%s", pattern);
    char* s = strrchr(b, '\\');
    if (s) *(s == b ? s + 1 : s) = 0; else strcpy(b, ".");
    DIR* dir = opendir(lx_path(b, p));
    if (!dir) { err(); return INVALID_HANDLE_VALUE; }
    obj* o = fresh(O_FIND);
    o->dir = dir; strcpy(o->at, p);
    if (FindNextFileA(o, d)) return o;
    drop(o);
    return INVALID_HANDLE_VALUE;
}
BOOL WINAPI FindClose(HANDLE h) { return CloseHandle(h); }
HANDLE WINAPI CreateFileMappingA(HANDLE f, LPSECURITY_ATTRIBUTES sa, DWORD prot, DWORD hi, DWORD lo, LPCSTR name) {
    (void)sa; (void)prot; (void)hi; (void)lo; (void)name;
    obj* o = fresh(O_FILE);
    o->fd = dup(fd_of(f));
    return o;
}
static struct { void* p; size_t n; } g_view[16];
LPVOID WINAPI MapViewOfFile(HANDLE m, DWORD access_, DWORD hi, DWORD lo, SIZE_T n) {
    (void)access_; (void)hi; (void)lo;
    if (!n) n = GetFileSize(m, NULL);
    void* p = mmap(NULL, n, PROT_READ, MAP_PRIVATE, fd_of(m), 0);
    if (p == MAP_FAILED) { err(); return NULL; }
    for (int i = 0; i < 16; i++) if (!g_view[i].p) { g_view[i].p = p; g_view[i].n = n; break; }
    return p;
}
BOOL WINAPI UnmapViewOfFile(LPCVOID p) { for (int i = 0; i < 16; i++) if (g_view[i].p == p) { munmap(g_view[i].p, g_view[i].n); g_view[i].p = NULL; return TRUE; } return FALSE; }

/* ---- memory ---- */

LPVOID WINAPI VirtualAlloc(LPVOID at, SIZE_T n, DWORD type, DWORD prot) {
    (void)prot;
    if (!(type & MEM_RESERVE)) return NULL;                    /* nothing is reserved apart here */
    void* p = mmap(at, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | (at ? MAP_FIXED_NOREPLACE : 0), -1, 0);
    if (p == MAP_FAILED) return NULL;
    if (at && p != at) { munmap(p, n); return NULL; }
    return p;
}
HGLOBAL WINAPI GlobalAlloc(UINT f, SIZE_T n) { (void)f; return calloc(1, n); }
LPVOID WINAPI GlobalLock(HGLOBAL g) { return g; }
BOOL WINAPI GlobalUnlock(HGLOBAL g) { (void)g; return TRUE; }
HGLOBAL WINAPI GlobalFree(HGLOBAL g) { free(g); return NULL; }

/* The program's own resources, from its place in memory. */
static IMAGE_NT_HEADERS32* nt_of(HMODULE m) { uint8_t* b = (uint8_t*)m; return (IMAGE_NT_HEADERS32*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); }
static uint32_t res_find(uint8_t* root, uint32_t dir, LPCSTR name) {
    uint16_t* h = (uint16_t*)(root + dir);
    uint32_t* e = (uint32_t*)(h + 8);
    int named = h[6], n = named + h[7];
    uint32_t id = VA(name);
    if (id > 0xFFFF && *name == '#') id = (uint32_t)atoi(name + 1);
    for (int i = 0; i < n; i++, e += 2) {
        if (!name) return e[1];
        if (id <= 0xFFFF) { if (i >= named && e[0] == id) return e[1]; continue; }
        if (i >= named) break;
        uint16_t* s = (uint16_t*)(root + (e[0] & 0x7FFFFFFF));
        size_t k = strlen(name), j = 0;
        while (j < k && j < s[0] && (s[1 + j] | 32) == ((uint8_t)name[j] | 32)) j++;
        if (j == k && j == s[0]) return e[1];
    }
    return 0;
}
HRSRC WINAPI FindResourceA(HMODULE m, LPCSTR name, LPCSTR type) {
    uint32_t at = nt_of(m)->OptionalHeader.DataDirectory[2].VirtualAddress, r;
    uint8_t* root = (uint8_t*)m + at;
    if (!at || !(r = res_find(root, 0, type)) || !(r = res_find(root, r & 0x7FFFFFFF, name)) || !(r = res_find(root, r & 0x7FFFFFFF, NULL))) return NULL;
    return (HRSRC)(root + r);
}
HGLOBAL WINAPI LoadResource(HMODULE m, HRSRC r) { return r ? (uint8_t*)m + *(uint32_t*)r : NULL; }
LPVOID WINAPI LockResource(HGLOBAL h) { return h; }

/* ---- time ---- */

double lx_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 10000000; return TRUE; }
BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER* c) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); c->QuadPart = t.tv_sec * 10000000ll + t.tv_nsec / 100; return TRUE; }
DWORD WINAPI GetTickCount(void) { return (DWORD)(ULONGLONG)lx_ms(); }
DWORD WINAPI timeGetTime(void) { return GetTickCount(); }
MMRESULT WINAPI timeBeginPeriod(UINT ms) { (void)ms; return 0; }
MMRESULT WINAPI timeEndPeriod(UINT ms) { (void)ms; return 0; }
MMRESULT WINAPI timeGetDevCaps(TIMECAPS* c, UINT n) { (void)n; c->wPeriodMin = 1; c->wPeriodMax = 1000000; return 0; }
void WINAPI Sleep(DWORD ms) {
    struct timespec t = { (time_t)(ms / 1000), (long)(ms % 1000) * 1000000 };
    if (!ms) { sched_yield(); return; }
    while (nanosleep(&t, &t) && errno == EINTR) {}
}
static void civil(time_t s, int ms, int local, SYSTEMTIME* o) {
    struct tm t;
    if (local) localtime_r(&s, &t); else gmtime_r(&s, &t);
    *o = (SYSTEMTIME){ (WORD)(t.tm_year + 1900), (WORD)(t.tm_mon + 1), (WORD)t.tm_wday, (WORD)t.tm_mday, (WORD)t.tm_hour, (WORD)t.tm_min, (WORD)t.tm_sec, (WORD)ms };
}
void WINAPI GetLocalTime(SYSTEMTIME* s) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); civil(t.tv_sec, (int)(t.tv_nsec / 1000000), 1, s); }
void WINAPI GetSystemTime(SYSTEMTIME* s) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); civil(t.tv_sec, (int)(t.tv_nsec / 1000000), 0, s); }
static ULONGLONG ft(const FILETIME* f) { return (ULONGLONG)f->dwHighDateTime << 32 | f->dwLowDateTime; }
BOOL WINAPI FileTimeToSystemTime(const FILETIME* f, SYSTEMTIME* s) { ULONGLONG v = ft(f); civil((time_t)((LONGLONG)(v / 10000000) - 11644473600ll), (int)(v / 10000 % 1000), 0, s); return TRUE; }
BOOL WINAPI FileTimeToLocalFileTime(const FILETIME* a, LPFILETIME b) {
    time_t s = (time_t)((LONGLONG)(ft(a) / 10000000) - 11644473600ll);
    struct tm t;
    localtime_r(&s, &t);
    ULONGLONG v = ft(a) + (LONGLONG)t.tm_gmtoff * 10000000;
    b->dwLowDateTime = (DWORD)v; b->dwHighDateTime = (DWORD)(v >> 32);
    return TRUE;
}
BOOL WINAPI SystemTimeToFileTime(const SYSTEMTIME* s, LPFILETIME f) {
    struct tm t = { .tm_year = s->wYear - 1900, .tm_mon = s->wMonth - 1, .tm_mday = s->wDay, .tm_hour = s->wHour, .tm_min = s->wMinute, .tm_sec = s->wSecond };
    struct timespec v = { timegm(&t), s->wMilliseconds * 1000000l };
    to_filetime(&v, f);
    return TRUE;
}
DWORD WINAPI GetTimeZoneInformation(LONG* z) { time_t n = time(NULL); struct tm t; localtime_r(&n, &t); memset(z, 0, 172); z[0] = -t.tm_gmtoff / 60; return TIME_ZONE_ID_UNKNOWN; }

/* ---- threads and events ---- */

LONG WINAPI lx_xchg(volatile LONG* p, LONG v) { return InterlockedExchange(p, v); }
LONG WINAPI lx_inc(volatile LONG* p) { return InterlockedIncrement(p); }
LONG WINAPI lx_dec(volatile LONG* p) { return InterlockedDecrement(p); }
void WINAPI InitializeCriticalSection(LPCRITICAL_SECTION c) {
    pthread_mutexattr_t a;
    pthread_mutex_t* m = (pthread_mutex_t*)malloc(sizeof *m);
    pthread_mutexattr_init(&a); pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(m, &a);
    c->m = m;
}
void WINAPI EnterCriticalSection(LPCRITICAL_SECTION c) { pthread_mutex_lock((pthread_mutex_t*)c->m); }
void WINAPI LeaveCriticalSection(LPCRITICAL_SECTION c) { pthread_mutex_unlock((pthread_mutex_t*)c->m); }

static void signal_(obj* o) { pthread_mutex_lock(&o->m); o->set = 1; pthread_cond_broadcast(&o->c); pthread_mutex_unlock(&o->m); }
static void* thread_main(void* p) {
    obj* o = (obj*)p;
    lx_native_thread();
    o->code = o->fn(o->arg);               /* the game's function comes back here through on_fault */
    signal_(o);
    drop(o);
    return NULL;
}
HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD flags, LPDWORD id) {
    pthread_t t;
    pthread_attr_t a;
    static LONG n = 100;
    (void)sa; (void)flags;
    obj* o = fresh(O_THREAD);
    o->fn = fn; o->arg = arg; o->busy = 2; o->manual = 1;
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&a, lx_is_guest((void*)fn) ? 16u << 20 : stack > (1u << 20) ? stack : 1u << 20);
    int bad = pthread_create(&t, &a, thread_main, o);
    pthread_attr_destroy(&a);
    if (bad) { free(o); t_err = ERROR_ACCESS_DENIED; return NULL; }
    if (id) *id = (DWORD)InterlockedIncrement(&n);
    return o;
}
HANDLE WINAPI CreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL set, LPCSTR name) { (void)sa; (void)name; obj* o = fresh(O_EVENT); o->manual = manual; o->set = set; return o; }
BOOL WINAPI SetEvent(HANDLE h) { obj* o = is(h, O_EVENT); if (o) signal_(o); return o != NULL; }
DWORD WINAPI WaitForSingleObject(HANDLE h, DWORD ms) {
    obj* o = (obj*)h;
    struct timespec t;
    int r = 0;
    if (!is(h, O_THREAD) && !is(h, O_EVENT)) return WAIT_FAILED;
    clock_gettime(CLOCK_MONOTONIC, &t);
    if (ms != INFINITE) { t.tv_sec += ms / 1000; t.tv_nsec += (long)(ms % 1000) * 1000000; if (t.tv_nsec >= 1000000000) { t.tv_sec++; t.tv_nsec -= 1000000000; } }
    pthread_mutex_lock(&o->m);
    while (!o->set && !r) r = ms == INFINITE ? pthread_cond_wait(&o->c, &o->m) : pthread_cond_timedwait(&o->c, &o->m, &t);
    int got = o->set;
    if (got && !o->manual) o->set = 0;
    pthread_mutex_unlock(&o->m);
    return got ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
}
HANDLE WINAPI GetCurrentThread(void) { return (HANDLE)-2; }
HANDLE WINAPI GetCurrentProcess(void) { return (HANDLE)-1; }
DWORD WINAPI GetCurrentThreadId(void) { return (DWORD)syscall(SYS_gettid); }
DWORD WINAPI GetCurrentProcessId(void) { return (DWORD)getpid(); }
BOOL WINAPI SetThreadPriority(HANDLE h, int p) { (void)h; (void)p; return TRUE; }
int g_lx_quitting;
void WINAPI ExitProcess(UINT code) { g_lx_quitting = 1; fflush(NULL); _exit((int)code); }     /* as there: nothing of the other threads runs on */
BOOL WINAPI TerminateProcess(HANDLE h, UINT code) { (void)h; _exit((int)code); }

/* ---- the multimedia timer ---- */

typedef struct { volatile LONG id; UINT ms; LPTIMECALLBACK fn; DWORD_PTR user; int periodic; volatile LONG stop, over; pthread_t who; } timer;
static timer g_timer[16];
static void* timer_main(void* p) {
    timer* t = (timer*)p;
    LONG id = t->id;
    double next = lx_ms();
    lx_native_thread();
    do {
        next += t->ms;
        double w = next - lx_ms();
        if (w > 0) usleep((useconds_t)(w * 1000)); else if (w < -500) next = lx_ms();
        if (t->stop) break;
        t->fn((UINT)id, 0, t->user, 0, 0);
    } while (t->periodic && !t->stop);
    t->over = 1;
    if (!t->stop) t->id = 0;               /* ran out by itself */
    return NULL;
}
MMRESULT WINAPI timeSetEvent(UINT ms, UINT res, LPTIMECALLBACK fn, DWORD_PTR user, UINT flags) {
    static LONG serial;
    pthread_attr_t a;
    (void)res;
    for (int i = 0; i < 16; i++) {
        LONG id = (InterlockedIncrement(&serial) << 4) | i, none = 0;
        timer* t = &g_timer[i];
        if (!__atomic_compare_exchange_n(&t->id, &none, id, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) continue;
        t->ms = ms ? ms : 1; t->fn = fn; t->user = user; t->periodic = (flags & TIME_PERIODIC) != 0; t->stop = t->over = 0;
        pthread_attr_init(&a); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED); pthread_attr_setstacksize(&a, 4u << 20);
        int bad = pthread_create(&t->who, &a, timer_main, t);
        pthread_attr_destroy(&a);
        if (bad) { t->id = 0; return 0; }
        return (MMRESULT)id;
    }
    return 0;
}
MMRESULT WINAPI timeKillEvent(UINT id) {   /* returns when no tick of it runs any more */
    timer* t = &g_timer[id & 15];
    if (!id || (UINT)t->id != id) return TIMERR_NOCANDO;
    t->stop = 1;
    if (!pthread_equal(pthread_self(), t->who)) while (!t->over) usleep(200);
    t->id = 0;
    return 0;
}

/* ---- MMIO: only reading a file from the start on ---- */

HMMIO WINAPI mmioOpenA(LPSTR name, LPMMIOINFO info, DWORD flags) { (void)info; (void)flags; HANDLE h = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); return h == INVALID_HANDLE_VALUE ? NULL : (HMMIO)h; }
LONG WINAPI mmioRead(HMMIO h, char* to, LONG n) { DWORD got; return ReadFile((HANDLE)h, to, (DWORD)n, &got, NULL) ? (LONG)got : -1; }
MMRESULT WINAPI mmioSetBuffer(HMMIO h, LPSTR b, LONG n, UINT f) { (void)h; (void)b; (void)n; (void)f; return 0; }
MMRESULT WINAPI mmioClose(HMMIO h, UINT f) { (void)f; CloseHandle((HANDLE)h); return 0; }
MMRESULT WINAPI midiOutOpen(HMIDIOUT* h, UINT dev, DWORD_PTR cb, DWORD_PTR user, DWORD f) { (void)dev; (void)cb; (void)user; (void)f; *h = (HMIDIOUT)0x4D494449; return 0; }
MMRESULT WINAPI midiOutClose(HMIDIOUT h) { (void)h; return 0; }
MMRESULT WINAPI midiOutShortMsg(HMIDIOUT h, DWORD m) { (void)h; (void)m; return 0; }
MMRESULT WINAPI midiOutSetVolume(HMIDIOUT h, DWORD v) { (void)h; (void)v; return 0; }

/* ---- what the C runtime inside the game asks while it starts ---- */

void WINAPI OutputDebugStringA(LPCSTR s) { fprintf(stderr, "[game] %s", s); }
BOOL WINAPI SetEnvironmentVariableA(LPCSTR n, LPCSTR v) { (void)n; (void)v; return TRUE; }
BOOL WINAPI IsBadCodePtr(LPCVOID p) { return VA(p) < 0x10000; }
BOOL WINAPI IsBadReadPtr(LPCVOID p, UINT n) { (void)n; return VA(p) < 0x10000; }
BOOL WINAPI IsBadWritePtr(LPVOID p, UINT n) { (void)n; return VA(p) < 0x10000; }
BOOL WINAPI SetStdHandle(DWORD n, HANDLE h) { (void)n; (void)h; return TRUE; }
UINT WINAPI SetHandleCount(UINT n) { return n; }
UINT WINAPI GetOEMCP(void) { return 437; }
UINT WINAPI GetACP(void) { return 1252; }
DWORD WINAPI GetVersion(void) { return 0x23F00206; }
BOOL WINAPI GetCPInfo(UINT cp, DWORD* o) { (void)cp; memset(o, 0, 20); o[0] = 1; ((BYTE*)o)[4] = '?'; return TRUE; }
void WINAPI GetStartupInfoA(DWORD* s) { memset(s, 0, 68); s[0] = 68; }
char* WINAPI GetEnvironmentStrings(void) { static char s[4]; return s; }
WCHAR* WINAPI GetEnvironmentStringsW(void) { static WCHAR s[4]; return s; }
BOOL WINAPI FreeEnvironmentStringsA(LPSTR s) { (void)s; return TRUE; }
BOOL WINAPI FreeEnvironmentStringsW(LPWSTR s) { (void)s; return TRUE; }
HMODULE WINAPI LoadLibraryA(LPCSTR n) { fprintf(stderr, "[native] LoadLibrary(%s): no\n", n); return NULL; }
void* WINAPI GetProcAddress(HMODULE m, LPCSTR n) { (void)m; (void)n; return NULL; }
LONG WINAPI UnhandledExceptionFilter(void* p) { (void)p; return 0; }
void WINAPI RtlUnwind(void* f, void* ip, void* r, void* v) { (void)f; (void)ip; (void)r; (void)v; fprintf(stderr, "[native] RtlUnwind: not answered\n"); }
void WINAPI RaiseException(DWORD c, DWORD f, DWORD n, const DWORD* a) { (void)f; (void)n; (void)a; fprintf(stderr, "[native] the game raised exception 0x%08lX\n", c); fflush(stderr); _exit(3); }
void WINAPI DebugBreak(void) { fprintf(stderr, "[native] DebugBreak\n"); }
int WINAPI MultiByteToWideChar(UINT cp, DWORD f, LPCSTR s, int n, LPWSTR o, int room) {
    (void)cp; (void)f;
    if (n < 0) n = (int)strlen(s) + 1;
    if (!room) return n;
    if (n > room) return 0;
    for (int i = 0; i < n; i++) o[i] = (BYTE)s[i];
    return n;
}
int WINAPI WideCharToMultiByte(UINT cp, DWORD f, LPCWSTR s, int n, LPSTR o, int room, LPCSTR d, BOOL* used) {
    (void)cp; (void)f; (void)d;
    if (n < 0) for (n = 1; s[n - 1]; n++) {}
    if (used) *used = FALSE;
    if (!room) return n;
    if (n > room) return 0;
    for (int i = 0; i < n; i++) o[i] = s[i] < 256 ? (char)s[i] : '?';
    return n;
}
static WORD ctype(unsigned c) {
    int up = (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7), lo = (c >= 'a' && c <= 'z') || (c >= 0xDF && c <= 0xFF && c != 0xF7);
    WORD t = (WORD)((up ? C1_UPPER | C1_ALPHA : 0) | (lo ? C1_LOWER | C1_ALPHA : 0));
    if (c >= '0' && c <= '9') t |= C1_DIGIT | C1_XDIGIT;
    if ((c | 32) >= 'a' && (c | 32) <= 'f' && c < 128) t |= C1_XDIGIT;
    if ((c >= 9 && c <= 13) || c == ' ' || c == 0xA0) t |= C1_SPACE;
    if (c == ' ' || c == 9 || c == 0xA0) t |= C1_BLANK;
    if (c < 32 || (c >= 127 && c < 160)) t |= C1_CNTRL;
    if (!t && c < 256) t = C1_PUNCT;
    return t;
}
BOOL WINAPI GetStringTypeA(DWORD lc, DWORD k, LPCSTR s, int n, LPWORD o) { (void)lc; if (n < 0) n = (int)strlen(s) + 1; for (int i = 0; i < n; i++) o[i] = k == CT_CTYPE1 ? ctype((BYTE)s[i]) : 0; return TRUE; }
BOOL WINAPI GetStringTypeW(DWORD k, LPCWSTR s, int n, LPWORD o) { if (n < 0) for (n = 1; s[n - 1]; n++) {} for (int i = 0; i < n; i++) o[i] = k == CT_CTYPE1 ? ctype(s[i]) : 0; return TRUE; }
static unsigned cased(unsigned c, DWORD f) { WORD t = ctype(c); return f & LCMAP_LOWERCASE && t & C1_UPPER ? c + 32 : f & LCMAP_UPPERCASE && t & C1_LOWER && c != 0xDF && c != 0xFF ? c - 32 : c; }
int WINAPI LCMapStringA(DWORD lc, DWORD f, LPCSTR s, int n, LPSTR o, int room) { (void)lc; if (n < 0) n = (int)strlen(s) + 1; if (!room) return n; if (n > room) return 0; for (int i = 0; i < n; i++) o[i] = (char)cased((BYTE)s[i], f); return n; }
int WINAPI LCMapStringW(DWORD lc, DWORD f, LPCWSTR s, int n, LPWSTR o, int room) { (void)lc; if (n < 0) for (n = 1; s[n - 1]; n++) {} if (!room) return n; if (n > room) return 0; for (int i = 0; i < n; i++) o[i] = (WCHAR)cased(s[i], f); return n; }
int WINAPI CompareStringA(DWORD lc, DWORD f, LPCSTR a, int na, LPCSTR b, int nb) {
    (void)lc;
    if (na < 0) na = (int)strlen(a);
    if (nb < 0) nb = (int)strlen(b);
    for (int i = 0; i < na && i < nb; i++) {
        unsigned x = (BYTE)a[i], y = (BYTE)b[i];
        if (f & 1) x = cased(x, LCMAP_LOWERCASE), y = cased(y, LCMAP_LOWERCASE);
        if (x != y) return x < y ? 1 : 3;
    }
    return na < nb ? 1 : na > nb ? 3 : 2;
}
int WINAPI CompareStringW(DWORD lc, DWORD f, LPCWSTR a, int na, LPCWSTR b, int nb) {
    (void)lc;
    if (na < 0) for (na = 0; a[na]; na++) {}
    if (nb < 0) for (nb = 0; b[nb]; nb++) {}
    for (int i = 0; i < na && i < nb; i++) {
        unsigned x = a[i], y = b[i];
        if (f & 1) x = cased(x, LCMAP_LOWERCASE), y = cased(y, LCMAP_LOWERCASE);
        if (x != y) return x < y ? 1 : 3;
    }
    return na < nb ? 1 : na > nb ? 3 : 2;
}
