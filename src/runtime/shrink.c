/*
 * Small save states.
 *
 * More than half of the game's memory is what it read from its own boxes:
 * pictures, sounds and speech. A state names the place in the box instead of
 * keeping a copy, with the size and a sum of each box it needs, so that a load
 * with other game files is refused and not put together wrongly.
 *
 * All boxes one after another are "the library". A stream is
 *   u32 bytes of steps, the steps, then the bytes that are in no box
 * and a step is three numbers of 7 bits a byte: bytes to take from the stream,
 * bytes to take from the library, and how far on from the last such place.
 */
#include "bb.h"
#include "shrink.h"
#include <stdlib.h>
#include <string.h>

#define K 32                              /* a place is found by 32 bytes in a row */
#define BITS 22
#define MULT 0x01000193u

static const char* const k_box[] = {
    "VIDEO.BOX", "MISSIONS.BOX", "BBRBANK.FAT", "BBSPRAUT.FAT", "BBSUMMER.FAT", "BBWINTER.FAT",
    "SPEECH0.BOX", "SPEECH1.BOX", "SPEECH2.BOX", "SPEECH3.BOX", "SPEECH4.BOX" };
#define NBOX (int)(sizeof k_box / sizeof k_box[0])

typedef struct { uint32_t lit, len, at; } step;

uint32_t shrink_sum(const void* p, uint32_t n) {
    const uint8_t* b = (const uint8_t*)p;
    uint32_t h = n * 0x9E3779B1u, w;
    for (; n >= 4; n -= 4, b += 4) { memcpy(&w, b, 4); h = (h ^ w) * 0x9E3779B1u; h ^= h >> 15; }
    for (; n; n--) { h = (h ^ *b++) * 0x9E3779B1u; h ^= h >> 15; }
    return h;
}

static HANDLE box_open(const char* name, uint32_t* size) {
    char p[MAX_PATH];
    _snprintf(p, sizeof p - 1, "%s%s", g_game_dir, name); p[sizeof p - 1] = 0;
    HANDLE f = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    *size = GetFileSize(f, NULL);
    if (*size > 64u << 20) { CloseHandle(f); return NULL; }
    return f;
}
static int box_read(HANDLE f, uint8_t* to, uint32_t n) {
    DWORD got = 0;
    int ok = ReadFile(f, to, n, &got, NULL) && got == n;
    CloseHandle(f);
    return ok;
}

/* ---- to a stream ---- */
static uint8_t* put(uint8_t* o, uint32_t v) { while (v > 127) { *o++ = (uint8_t)(v | 128); v >>= 7; } *o++ = (uint8_t)v; return o; }
static uint32_t hash(const uint8_t* p) { uint32_t h = 0; for (int i = 0; i < K; i++) h = h * MULT + p[i]; return h; }
#define SLOT(h) (((h) * 0x9E3779B1u) >> (32 - BITS))

uint8_t* shrink(const uint8_t* a, uint32_t n, uint32_t* out_n, shrink_box* used, int* nused) {
    uint32_t start[SHRINK_BOXES + 1] = { 0 }, size[SHRINK_BOXES] = { 0 }, total = 0, nsteps = 0, room = 1 << 16, lits = 0;
    int have[SHRINK_BOXES] = { 0 }, to[SHRINK_BOXES];
    HANDLE f[SHRINK_BOXES] = { 0 };
    uint8_t *lib = NULL, *out = NULL;
    uint32_t* idx = NULL;
    step* st = NULL;
    int ok = 1;
    *nused = 0;
    for (int i = 0; i < NBOX; i++) { f[i] = box_open(k_box[i], &size[i]); if (!f[i]) size[i] = 0; start[i] = total; total += size[i]; }
    start[NBOX] = total;
    lib = malloc(total + 1); idx = calloc((size_t)1 << BITS, 4); st = malloc(room * sizeof *st);
    ok = lib && idx && st && total && n > K;
    for (int i = 0; i < NBOX; i++) if (f[i]) { if (ok) ok = box_read(f[i], lib + start[i], size[i]); else CloseHandle(f[i]); }
    if (!ok) goto end;

    for (uint32_t o = 0; o + K <= total; o += K) {          /* where each 32 bytes are; a place is kept + 1 */
        int k = 1;
        while (k < K && lib[o + k] == lib[o]) k++;
        if (k == K) continue;                               /* one byte over and over packs well by itself */
        uint32_t s = SLOT(hash(lib + o));
        for (int t = 0; t < 8; t++, s = (s + 1) & ((1u << BITS) - 1)) {
            if (!idx[s]) { idx[s] = o + 1; break; }
            if (!memcmp(lib + idx[s] - 1, lib + o, K)) break;
        }
    }
    uint32_t top = 1, h, pos = 0, from = 0, next = 0;       /* next: the library just after the last copy, looked at first */
    for (int i = 1; i < K; i++) top *= MULT;
    h = hash(a);
    while (pos + K <= n) {
        uint32_t at = ~0u, s = SLOT(h);
        if (next + K <= total && pos - from < 64 && !memcmp(lib + next + (pos - from), a + pos, 8) && next + (pos - from) + K <= total && !memcmp(lib + next + (pos - from), a + pos, K)) at = next + (pos - from);
        else for (int t = 0; t < 8 && idx[s]; t++, s = (s + 1) & ((1u << BITS) - 1))
            if (!memcmp(lib + idx[s] - 1, a + pos, K)) { at = idx[s] - 1; break; }
        if (at == ~0u) {
            if (pos + K < n) h = (h - a[pos] * top) * MULT + a[pos + K];
            pos++;
            continue;
        }
        uint32_t len = K;
        while (pos + len < n && at + len < total && a[pos + len] == lib[at + len]) len++;
        while (pos > from && at && a[pos - 1] == lib[at - 1]) pos--, at--, len++;
        for (int i = 0; i < NBOX; i++) if (at < start[i + 1] && at + len > start[i]) have[i] = 1;
        if (nsteps + 1 >= room) {
            step* more = realloc(st, (room *= 2) * sizeof *st);
            if (!more) { ok = 0; goto end; }
            st = more;
        }
        st[nsteps].lit = pos - from; st[nsteps].len = len; st[nsteps++].at = at;
        lits += pos - from;
        pos += len; from = pos; next = at + len;
        if (pos + K <= n) h = hash(a + pos);
    }
    lits += n - from;

    /* only the boxes that are needed, so their places move together */
    uint32_t gone = 0, was = 0;
    for (int i = 0; i < NBOX; i++) {
        to[i] = (int)gone;
        if (!have[i]) { gone += size[i]; continue; }
        shrink_box* b = &used[(*nused)++];
        memset(b, 0, sizeof *b);
        strcpy(b->name, k_box[i]); b->size = size[i]; b->sum = shrink_sum(lib + start[i], size[i]);
    }
    out = malloc((size_t)nsteps * 15 + lits + 16);
    if (!out) { ok = 0; goto end; }
    uint8_t* o = out + 4;
    for (uint32_t i = 0; i < nsteps; i++) {
        int b = 0;
        while (st[i].at >= start[b + 1]) b++;
        uint32_t at = st[i].at - (uint32_t)to[b];
        int32_t d = (int32_t)(at - was);
        o = put(o, st[i].lit); o = put(o, st[i].len); o = put(o, (uint32_t)d << 1 ^ (uint32_t)(d >> 31));
        was = at + st[i].len;
    }
    uint32_t steps = (uint32_t)(o - out - 4), p = 0;
    memcpy(out, &steps, 4);
    for (uint32_t i = 0; i < nsteps; i++) { memcpy(o, a + p, st[i].lit); o += st[i].lit; p += st[i].lit + st[i].len; }
    memcpy(o, a + p, n - p); o += n - p;
    *out_n = (uint32_t)(o - out);
end:
    free(lib); free(idx); free(st);
    if (!ok) { free(out); out = NULL; }
    return out;
}

/* ---- and back ---- */
uint8_t* shrink_library(const shrink_box* b, int n, uint32_t* total) {
    uint32_t want = 0, at = 0, size;
    for (int i = 0; i < n; i++) { if (b[i].size > 64u << 20 || memchr(b[i].name, 0, sizeof b[i].name) == NULL || strpbrk(b[i].name, "\\/:")) return NULL; want += b[i].size; }
    uint8_t* lib = malloc((size_t)want + 1);
    for (int i = 0; lib && i < n; i++) {
        HANDLE f = box_open(b[i].name, &size);
        int ok = f != NULL;
        if (ok && size != b[i].size) { CloseHandle(f); ok = 0; }
        ok = ok && box_read(f, lib + at, size) && shrink_sum(lib + at, size) == b[i].sum;
        if (!ok) { fprintf(stderr, "[state] %s is not the one the state was made with\n", b[i].name); free(lib); return NULL; }
        at += size;
    }
    *total = want;
    return lib;
}
static int get(const uint8_t** p, const uint8_t* end, uint32_t* v) {
    *v = 0;
    for (int s = 0; s < 35 && *p < end; s += 7) { uint8_t c = *(*p)++; *v |= (uint32_t)(c & 127) << s; if (c < 128) return 1; }
    return 0;
}
int shrink_back(const uint8_t* in, uint32_t in_n, const uint8_t* lib, uint32_t total, uint8_t* out, uint32_t n) {
    uint32_t steps, o = 0, was = 0;
    if (in_n < 4) return 0;
    memcpy(&steps, in, 4);
    if (steps > in_n - 4) return 0;
    const uint8_t *p = in + 4, *end = p + steps, *lit = end, *last = in + in_n;
    while (p < end) {
        uint32_t l, len, d;
        if (!get(&p, end, &l) || !get(&p, end, &len) || !get(&p, end, &d)) return 0;
        uint32_t at = was + (d >> 1 ^ (0u - (d & 1)));
        if (l > (uint32_t)(last - lit) || l > n - o) return 0;
        memcpy(out + o, lit, l); o += l; lit += l;
        if (len > n - o || at > total || len > total - at) return 0;
        memcpy(out + o, lib + at, len); o += len; was = at + len;
    }
    if ((uint32_t)(last - lit) != n - o) return 0;
    memcpy(out + o, lit, n - o);
    return 1;
}
