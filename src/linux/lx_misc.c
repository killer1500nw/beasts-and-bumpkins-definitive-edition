/*
 * Save-state packing, hashes, random bytes and select().
 *
 * A state is packed just as Windows' Compression API does it (XPRESS, the
 * plain LZ77 of MS-XCA, one block behind a 24-byte header), so a state made on
 * one system loads on the other.
 */
#define _GNU_SOURCE
#include "lx.h"
#include <winsock2.h>
#undef select
#include <bcrypt.h>
#include <wincrypt.h>
#include <compressapi.h>
#include <sys/random.h>

typedef struct { uint32_t magic; uint16_t bytes; uint8_t check, kind; uint64_t size, block; } __attribute__((packed)) box;

static uint8_t box_check(const box* h) {   /* the low byte of a CRC-32 over the header, this byte taken as 0 */
    box b = *h;
    uint32_t c = 0;
    b.check = 0;
    for (size_t i = 0; i < sizeof b; i++) { c ^= ((uint8_t*)&b)[i]; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xEDB88320u : c >> 1; }
    return (uint8_t)c;
}
static inline uint32_t u32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }

/* How many bytes it came to, or 0 when that is no fewer than went in. */
static size_t pack(const uint8_t* in, size_t n, uint8_t* out, size_t room) {
    enum { BITS = 15, NEAR = 8192, DEEP = 12 };
    int32_t* head = (int32_t*)malloc(sizeof(int32_t) << BITS), *prev = (int32_t*)malloc(sizeof(int32_t) * NEAR);
    size_t i = 0, o = 4, flag_at = 0, half = 0;
    uint32_t flags = 0;
    int nf = 0;
    if (!head || !prev) { free(head); free(prev); return 0; }
    memset(head, 255, sizeof(int32_t) << BITS);
#define HASH(p) ((((p)[0] | (p)[1] << 8 | (p)[2] << 16) * 0x9E3779B1u) >> (32 - BITS))
#define ENTER(k) do { if ((k) + 3 <= n) { uint32_t h_ = HASH(in + (k)); prev[(k) % NEAR] = head[h_]; head[h_] = (int32_t)(k); } } while (0)
    while (i < n) {
        size_t best = 0, off = 0;
        if (o + 24 > room) { free(head); free(prev); return 0; }
        if (i + 3 <= n) {
            int32_t at = head[HASH(in + i)];
            for (int d = 0; d < DEEP && at >= 0 && i - (size_t)at <= NEAR; d++) {
                size_t k = 0, most = n - i;
                const uint8_t *a = in + at, *b = in + i;
                if (!best || (best < most && a[best] == b[best])) {
                    while (k + 4 <= most && u32(a + k) == u32(b + k)) k += 4;
                    while (k < most && a[k] == b[k]) k++;
                    if (k > best) { best = k; off = i - (size_t)at; if (k > 512) break; }
                }
                int32_t older = prev[at % NEAR];
                if (older >= at) break;
                at = older;
            }
        }
        if (best >= 3) {
            uint32_t len = (uint32_t)best - 3;
            uint16_t w = (uint16_t)((off - 1) << 3 | (len < 7 ? len : 7));
            memcpy(out + o, &w, 2); o += 2;
            if (len >= 7) {
                len -= 7;
                uint8_t q = (uint8_t)(len < 15 ? len : 15);
                if (half) { out[half] |= (uint8_t)(q << 4); half = 0; } else { half = o; out[o++] = q; }
                if (len >= 15) {
                    len -= 15;
                    if (len < 255) out[o++] = (uint8_t)len;
                    else {
                        out[o++] = 255;
                        len += 22;
                        if (len < 65536) { uint16_t v = (uint16_t)len; memcpy(out + o, &v, 2); o += 2; }
                        else { memset(out + o, 0, 2); memcpy(out + o + 2, &len, 4); o += 6; }
                    }
                }
            }
            flags = flags << 1 | 1;
            if (best <= 64) for (size_t k = 0; k < best; k++) ENTER(i + k); else { ENTER(i); ENTER(i + best - 1); ENTER(i + best - 2); }
            i += best;
        } else { ENTER(i); out[o++] = in[i++]; flags <<= 1; }
        if (++nf == 32) { memcpy(out + flag_at, &flags, 4); flag_at = o; o += 4; nf = 0; flags = 0; }
    }
    flags = nf ? flags << (32 - nf) | ((1u << (32 - nf)) - 1) : ~0u;
    memcpy(out + flag_at, &flags, 4);
    free(head); free(prev);
    return o < n ? o : 0;
}
static int unpack(const uint8_t* in, size_t n, uint8_t* out, size_t want) {
    size_t i = 0, o = 0, half = 0;
    uint32_t flags = 0;
    int nf = 0;
    while (o < want) {
        if (!nf) { if (i + 4 > n) return 0; flags = u32(in + i); i += 4; nf = 32; }
        nf--;
        if (!(flags >> nf & 1)) { if (i >= n) return 0; out[o++] = in[i++]; continue; }
        if (i + 2 > n) return 0;
        uint32_t w = in[i] | in[i + 1] << 8, len = w & 7;
        size_t off = (w >> 3) + 1;
        i += 2;
        if (len == 7) {
            if (half) { len = in[half] >> 4; half = 0; } else { if (i >= n) return 0; half = i; len = in[i++] & 15; }
            if (len == 15) {
                if (i >= n) return 0;
                len = in[i++];
                if (len == 255) {
                    if (i + 2 > n) return 0;
                    len = in[i] | in[i + 1] << 8; i += 2;
                    if (!len) { if (i + 4 > n) return 0; len = u32(in + i); i += 4; }
                    if (len < 22) return 0;
                    len -= 22;
                }
                len += 15;
            }
            len += 7;
        }
        len += 3;
        if (off > o || len > want - o) return 0;
        if (off >= len) memcpy(out + o, out + o - off, len); else for (uint32_t k = 0; k < len; k++) out[o + k] = out[o + k - off];
        o += len;
    }
    return 1;
}
BOOL WINAPI Compress(COMPRESSOR_HANDLE h, LPCVOID in, SIZE_T n, void* out, SIZE_T room, SIZE_T* got) {
    box b = { 0xC0E5510Au, sizeof b, 0, 3, n, n };
    uint8_t* o = (uint8_t*)out;
    (void)h;
    if (room < n + sizeof b + 4) return FALSE;
    b.check = box_check(&b);
    memcpy(o, &b, sizeof b);
    uint32_t k = (uint32_t)pack((const uint8_t*)in, n, o + sizeof b + 4, room - sizeof b - 4);
    if (!k) { k = (uint32_t)n; memcpy(o + sizeof b + 4, in, n); }
    memcpy(o + sizeof b, &k, 4);
    *got = sizeof b + 4 + k;
    return TRUE;
}
BOOL WINAPI Decompress(DECOMPRESSOR_HANDLE h, LPCVOID in, SIZE_T n, void* out, SIZE_T room, SIZE_T* got) {
    const uint8_t* p = (const uint8_t*)in;
    box b;
    (void)h;
    if (n < sizeof b) return FALSE;
    memcpy(&b, p, sizeof b);
    if (b.magic != 0xC0E5510Au || b.kind != 3 || b.bytes != sizeof b || b.size > room || !b.block || b.check != box_check(&b)) return FALSE;
    size_t at = sizeof b, o = 0;
    while (o < b.size) {
        size_t want = b.size - o < b.block ? (size_t)(b.size - o) : (size_t)b.block;
        if (at + 4 > n) return FALSE;
        uint32_t k = u32(p + at);
        at += 4;
        if (k > n - at) return FALSE;
        if (k == want) memcpy((uint8_t*)out + o, p + at, k);
        else if (!unpack(p + at, k, (uint8_t*)out + o, want)) return FALSE;
        at += k; o += want;
    }
    *got = (SIZE_T)o;
    return TRUE;
}

/* ---- hashes ---- */

static void sha256_block(uint32_t h[8], const uint8_t* p) {
    static const uint32_t k[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
    uint32_t w[64], s[8];
#define R(x, n) ((x) >> (n) | (x) << (32 - (n)))
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | p[i * 4 + 1] << 16 | p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (R(w[i - 15], 7) ^ R(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (R(w[i - 2], 17) ^ R(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(s, h, 32);
    for (int i = 0; i < 64; i++) {
        uint32_t a = s[7] + (R(s[4], 6) ^ R(s[4], 11) ^ R(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + k[i] + w[i];
        uint32_t b = (R(s[0], 2) ^ R(s[0], 13) ^ R(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        memmove(s + 1, s, 28); s[4] += a; s[0] = a + b;
    }
    for (int i = 0; i < 8; i++) h[i] += s[i];
}
LONG WINAPI BCryptHash(void* alg, BYTE* key, ULONG nkey, BYTE* in, ULONG n, BYTE* out, ULONG room) {
    uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    uint8_t t[128] = { 0 };
    ULONG i = 0, r, e;
    (void)alg; (void)key; (void)nkey; (void)room;
    for (; i + 64 <= n; i += 64) sha256_block(h, in + i);
    r = n - i; memcpy(t, in + i, r); t[r] = 0x80; e = r < 56 ? 64 : 128;
    for (int k = 0; k < 8; k++) t[e - 1 - k] = (uint8_t)((uint64_t)n * 8 >> (8 * k));
    sha256_block(h, t); if (e == 128) sha256_block(h, t + 64);
    for (int k = 0; k < 32; k++) out[k] = (BYTE)(h[k / 4] >> (24 - 8 * (k % 4)));
    return 0;
}
LONG WINAPI BCryptGenRandom(void* alg, BYTE* out, ULONG n, ULONG flags) { (void)alg; (void)flags; return getrandom(out, n, 0) == (ssize_t)n ? 0 : -1; }

typedef struct { uint32_t h[4]; uint8_t b[64]; uint64_t n; } md5;
static void md5_block(uint32_t h[4], const uint8_t* p) {
    static const uint8_t s[16] = { 7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21 };
    static uint32_t k[64];
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    if (!k[0]) for (int i = 63; i >= 0; i--) { double v = __builtin_sin(i + 1.0); k[i] = (uint32_t)((v < 0 ? -v : v) * 4294967296.0); }
    for (int i = 0; i < 64; i++) {
        uint32_t f, g;
        if (i < 16) f = (b & c) | (~b & d), g = i; else if (i < 32) f = (d & b) | (~d & c), g = (5 * i + 1) & 15;
        else if (i < 48) f = b ^ c ^ d, g = (3 * i + 5) & 15; else f = c ^ (b | ~d), g = (7 * i) & 15;
        f += a + k[i] + u32(p + 4 * g);
        a = d; d = c; c = b; b += f << s[i / 16 * 4 + i % 4] | f >> (32 - s[i / 16 * 4 + i % 4]);
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
}
BOOL WINAPI CryptCreateHash(HCRYPTPROV p, UINT alg, ULONG_PTR key, DWORD f, HCRYPTHASH* o) {
    (void)p; (void)alg; (void)key; (void)f;
    md5* m = (md5*)calloc(1, sizeof *m);
    m->h[0] = 0x67452301; m->h[1] = 0xefcdab89; m->h[2] = 0x98badcfe; m->h[3] = 0x10325476;
    *o = (HCRYPTHASH)m;
    return TRUE;
}
BOOL WINAPI CryptHashData(HCRYPTHASH h, const BYTE* d, DWORD n, DWORD f) {
    md5* m = (md5*)h;
    (void)f;
    while (n) {
        DWORD at = (DWORD)(m->n & 63), k = 64 - at < n ? 64 - at : n;
        memcpy(m->b + at, d, k); m->n += k; d += k; n -= k;
        if (!(m->n & 63)) md5_block(m->h, m->b);
    }
    return TRUE;
}
BOOL WINAPI CryptGetHashParam(HCRYPTHASH h, DWORD what, BYTE* out, DWORD* n, DWORD f) {
    md5* m = (md5*)h;
    uint64_t bits = m->n * 8;
    static const uint8_t pad[64] = { 0x80 };
    (void)what; (void)f; (void)n;
    CryptHashData(h, pad, (DWORD)(1 + ((119 - (m->n & 63)) & 63)), 0);
    CryptHashData(h, (const BYTE*)&bits, 8, 0);
    memcpy(out, m->h, 16);
    return TRUE;
}
BOOL WINAPI CryptDestroyHash(HCRYPTHASH h) { free((void*)h); return TRUE; }

/* As Windows has it: no count of descriptors, and a connection that failed is
 * among the exceptions, not the writable. */
int lx_select(fd_set* r, fd_set* w, fd_set* e, struct timeval* tv) {
    int top = 0;
    for (int i = 0; i < FD_SETSIZE; i++) if ((r && FD_ISSET(i, r)) || (w && FD_ISSET(i, w)) || (e && FD_ISSET(i, e))) top = i + 1;
    int n = select(top, r, w, e, tv);
    if (n > 0 && w && e) for (int i = 0; i < top; i++) if (FD_ISSET(i, w)) {
        int bad = 0;
        socklen_t k = sizeof bad;
        if (!getsockopt(i, SOL_SOCKET, SO_ERROR, &bad, &k) && bad) { FD_CLR(i, w); FD_SET(i, e); }
    }
    return n;
}
