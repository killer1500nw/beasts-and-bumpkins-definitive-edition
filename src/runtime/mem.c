/*
 * The game's memory and its clock.
 *
 * The heap is in the arena at a fixed address, bookkeeping included, so a save
 * state is a plain copy of it. Blocks come in size classes with a free list
 * each: 16-byte steps to 1 KB, then eight steps to a power of two.
 */
#include "bb.h"
#include "net.h"

typedef struct { uint32_t cls, size, next, magic; } hdr;      /* 16 bytes before each block */
#define H_USED 0x44455355u
#define H_FREE 0x45455246u
static CRITICAL_SECTION g_heap;

int mem_init(void) {
    InitializeCriticalSection(&g_heap);
    if (!VirtualAlloc(PTR(BB_ARENA), BB_ARENA_SIZE, MEM_COMMIT, PAGE_READWRITE) &&
        !VirtualAlloc(PTR(BB_ARENA), BB_ARENA_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) return 0;
    hs->version = HS_VERSION;
    hs->brk = (BB_ARENA + sizeof(bb_state) + 0xFFFF) & ~0xFFFFu;
    hs->vtime = 1000000;
    return 1;
}

static uint32_t class_of(uint32_t n, uint32_t* bytes) {
    if (n <= 1024) { uint32_t c = n ? (n + 15) / 16 : 1; *bytes = c * 16; return c; }
    unsigned long e;
    _BitScanReverse(&e, n - 1);
    uint32_t sub = ((n - 1) >> (e - 3)) & 7;
    *bytes = (9 + sub) << (e - 3);
    return 65 + (e - 10) * 8 + sub;
}

static uint32_t grow(uint32_t bytes, uint32_t align) {
    uint32_t at = (hs->brk + align - 1) & ~(align - 1);
    if (bytes > BB_ARENA + BB_ARENA_SIZE - at) {
        fprintf(stderr, "[mem] out of memory: %u bytes\n", bytes);
        return 0;
    }
    hs->brk = at + bytes;
    return at;
}

void* bb_alloc(uint32_t size, int zero) {
    uint32_t bytes, c;
    hdr* h;
    if (size > BB_ARENA_SIZE) return NULL;
    c = class_of(size, &bytes);
    EnterCriticalSection(&g_heap);
    if (hs->freelist[c]) {
        h = (hdr*)PTR(hs->freelist[c]);
        hs->freelist[c] = h->next;
    } else h = (hdr*)PTR(grow(bytes + sizeof(hdr), 16));
    LeaveCriticalSection(&g_heap);
    if (!h) return NULL;
    h->cls = c; h->size = size; h->next = 0; h->magic = H_USED;
    if (zero) memset(h + 1, 0, bytes);
    return h + 1;
}

void bb_free(void* p) {
    if (!p) return;
    hdr* h = (hdr*)p - 1;
    if (h->magic != H_USED) { fprintf(stderr, "[mem] free of %p: not a live block\n", p); return; }
    EnterCriticalSection(&g_heap);
    h->magic = H_FREE;
    h->next = hs->freelist[h->cls];
    hs->freelist[h->cls] = VA(h);
    LeaveCriticalSection(&g_heap);
}

void shim_HeapCreate(void)   { RET(0x48454150, 3); }
void shim_HeapDestroy(void)  { RET(1, 1); }
void shim_HeapValidate(void) { RET(1, 3); }
void shim_HeapAlloc(void)    { void* p = bb_alloc(ARG(2), ARG(1) & HEAP_ZERO_MEMORY); RET(VA(p), 3); }
void shim_HeapFree(void)     { bb_free(PTR(ARG(2))); RET(1, 3); }
void shim_HeapReAlloc(void) {
    uint32_t flags = ARG(1), old = ARG(2), size = ARG(3), room, c, nb;
    hdr* h = (hdr*)PTR(old) - 1;
    if (!old || h->magic != H_USED) { RET(0, 4); return; }
    c = class_of(h->size, &room);
    if (size <= BB_ARENA_SIZE && (class_of(size, &nb) == c || (flags & HEAP_REALLOC_IN_PLACE_ONLY && size <= room))) {
        if (size > h->size && (flags & HEAP_ZERO_MEMORY)) memset((char*)PTR(old) + h->size, 0, size - h->size);
        if (class_of(size, &nb) == c) h->size = size;
        RET(old, 4);
        return;
    }
    if (flags & HEAP_REALLOC_IN_PLACE_ONLY) { RET(0, 4); return; }
    void* p = bb_alloc(size, flags & HEAP_ZERO_MEMORY);
    if (p) { memcpy(p, PTR(old), h->size < size ? h->size : size); bb_free(PTR(old)); }
    RET(VA(p), 4);
}
void shim_GlobalAlloc(void) { void* p = bb_alloc(ARG(1), ARG(0) & GMEM_ZEROINIT); RET(VA(p), 2); }
void shim_GlobalFree(void)  { bb_free(PTR(ARG(0))); RET(0, 1); }

/* The C runtime's small-block heap reserves a span and commits pages of it.
 * Here a span is always committed, and zero until it is used. */
void shim_VirtualAlloc_(void) {
    uint32_t at = ARG(0), size = (ARG(1) + 0xFFF) & ~0xFFFu, r = 0;
    int slot = -1;
    if (at) { RET(at & ~0xFFFu, 4); return; }
    EnterCriticalSection(&g_heap);
    for (int i = 0; i < 64 && !r; i++) {
        if (!hs->vmem[i].at) { if (slot < 0) slot = i; }
        else if (!hs->vmem[i].used && hs->vmem[i].size >= size) { hs->vmem[i].used = 1; r = hs->vmem[i].at; }
    }
    if (!r && slot >= 0 && (r = grow(size, 0x10000)) != 0) {
        hs->vmem[slot].at = r; hs->vmem[slot].size = size; hs->vmem[slot].used = 1;
    }
    LeaveCriticalSection(&g_heap);
    if (!r) fprintf(stderr, "[mem] VirtualAlloc(%u) failed\n", size);
    RET(r, 4);
}
void shim_VirtualFree_(void) {
    uint32_t at = ARG(0), size = ARG(1), type = ARG(2);
    if (type & MEM_RELEASE) {
        for (int i = 0; i < 64; i++)
            if (hs->vmem[i].at == at && hs->vmem[i].used) {
                memset(PTR(at), 0, hs->vmem[i].size);
                hs->vmem[i].used = 0;
            }
    } else if (at >= BB_ARENA && at + size <= BB_ARENA + BB_ARENA_SIZE) memset(PTR(at), 0, size);
    RET(1, 3);
}

/* ---- the clock -----------------------------------------------------------
 * The game steps its world every 28 ms of GetTickCount and catches up after a
 * gap, step by step. Its clock is ours: finer than Windows' 16 ms, scaled by
 * the speed setting, and standing still while nobody asks for it (the F10
 * menu, a dragged window), so a pause is not followed by a sprint. */
static double g_last;
static CRITICAL_SECTION g_clock;
static double raw_ms(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER t;
    if (!f.QuadPart) { QueryPerformanceFrequency(&f); InitializeCriticalSection(&g_clock); }
    QueryPerformanceCounter(&t);
    return t.QuadPart * 1000.0 / f.QuadPart;
}
void clock_resync(void) { g_last = raw_ms(); }
double clock_now(void) {
    double now = raw_ms(), d, v;
    EnterCriticalSection(&g_clock);
    d = g_last ? now - g_last : 0;
    if (d < 0) d = 0;
    if (d > 500) d = 28;
    g_last = now;
    v = hs->vtime += d * (net_speed ? net_speed : g_opt.speed) / 100.0;
    LeaveCriticalSection(&g_clock);
    return v;
}
void shim_GetTickCount(void) { dd_late(); RET((uint32_t)(uint64_t)clock_now(), 0); }
