/*
 * Sound on Linux: one SDL device, 44.1 kHz stereo, that adds up what sound.c
 * plays through waveOut (effects, music) and the game's own DirectSound
 * buffers (speech, videos). With no device, or run with no window, the same is
 * mixed by the clock, so that whatever waits for a sound to end still does.
 */
#define _GNU_SOURCE
#include "lx.h"
#include <dsound.h>
#include <SDL.h>
#include <math.h>
#include "bb.h"

#define RATE 44100
static pthread_mutex_t g_lk = PTHREAD_MUTEX_INITIALIZER;
static int g_mute, g_started;
void lx_audio_mute(int on) { g_mute = on; }

/* ---- waveOut: a queue of blocks ---- */
static struct { int open; HANDLE event; WAVEHDR *first, *last; DWORD at; } g_w;

/* ---- DirectSound buffers ---- */
typedef struct sbuf {
    void* vt;
    LONG ref;
    struct sbuf* next;
    int primary, playing, loop, volume, pan, freq;
    WAVEFORMATEX f;
    DWORD bytes;
    double pos;                            /* in frames */
    uint8_t* data;
} sbuf;
static sbuf* g_first;

static void add_buffer(sbuf* b, float* out, int n) {
    DWORD frame = b->f.nBlockAlign, frames = frame ? b->bytes / frame : 0;
    if (!frames) return;
    double step = (double)b->freq / RATE;
    float v = b->volume <= -10000 ? 0 : powf(10, b->volume / 2000.0f), l = v, r = v;
    if (b->pan > 0) l *= powf(10, -b->pan / 2000.0f); else if (b->pan < 0) r *= powf(10, b->pan / 2000.0f);
    int st = b->f.nChannels == 2, wide = b->f.wBitsPerSample == 16;
    for (int i = 0; i < n; i++) {
        if (b->pos >= frames) { if (!b->loop) { b->playing = 0; b->pos = 0; break; } b->pos = fmod(b->pos, frames); }
        DWORD p = (DWORD)b->pos, q = p + 1 < frames ? p + 1 : b->loop ? 0 : p;
        float t = (float)(b->pos - p), s[2];
        for (int c = 0; c < 2; c++) {
            int k = c && st;
            float x, y;
            if (wide) { const int16_t* d = (const int16_t*)b->data; x = d[p * (st + 1) + k] / 32768.0f; y = d[q * (st + 1) + k] / 32768.0f; }
            else { x = (b->data[p * (st + 1) + k] - 128) / 128.0f; y = (b->data[q * (st + 1) + k] - 128) / 128.0f; }
            s[c] = x + (y - x) * t;
        }
        out[2 * i] += s[0] * l; out[2 * i + 1] += s[1] * r;
        b->pos += step;
    }
}
static void fill(float* out, int n) {
    int told = 0;
    memset(out, 0, sizeof(float) * 2 * n);
    pthread_mutex_lock(&g_lk);
    for (int i = 0; i < n && g_w.first; ) {
        WAVEHDR* h = g_w.first;
        const int16_t* s = (const int16_t*)(h->lpData + g_w.at);
        int k = (int)((h->dwBufferLength - g_w.at) / 4);
        if (k > n - i) k = n - i;
        for (int j = 0; j < 2 * k; j++) out[2 * i + j] = s[j] / 32768.0f;
        i += k; g_w.at += (DWORD)k * 4;
        if (g_w.at + 4 > h->dwBufferLength) { g_w.first = (WAVEHDR*)h->next; g_w.at = 0; h->dwFlags = (h->dwFlags & ~WHDR_INQUEUE) | WHDR_DONE; told = 1; }
    }
    for (sbuf* b = g_first; b; b = b->next) if (b->playing && !b->primary) add_buffer(b, out, n);
    pthread_mutex_unlock(&g_lk);
    if (told && g_w.event) SetEvent(g_w.event);
    if (g_mute) memset(out, 0, sizeof(float) * 2 * n);
}
static void SDLCALL callback(void* u, Uint8* s, int n) { (void)u; fill((float*)s, n / 8); }
static DWORD WINAPI by_clock(LPVOID u) {
    static float b[2 * 441];
    double next = lx_ms();
    (void)u;
    for (;;) { fill(b, 441); next += 10; double w = next - lx_ms(); if (w > 1) Sleep((DWORD)w); else if (w < -500) next = lx_ms(); }
    return 0;
}
static int start(void) {                  /* 1: there is a device */
    static int device;
    pthread_mutex_lock(&g_lk);
    if (!g_started) {
        g_started = 1;
        if (!g_headless) {
            SDL_AudioSpec want = { .freq = RATE, .format = AUDIO_F32SYS, .channels = 2, .samples = 512, .callback = callback };
            SDL_SetHint(SDL_HINT_AUDIO_DEVICE_APP_NAME, BB_NAME);
            if (SDL_InitSubSystem(SDL_INIT_AUDIO)) fprintf(stderr, "[sound] %s\n", SDL_GetError());
            else if ((device = (int)SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0)) > 0) { fprintf(stderr, "[sound] SDL %s\n", SDL_GetCurrentAudioDriver()); SDL_PauseAudioDevice((SDL_AudioDeviceID)device, 0); }
            else { device = 0; fprintf(stderr, "[sound] %s\n", SDL_GetError()); }
        }
        if (!device) CloseHandle(CreateThread(NULL, 0, by_clock, NULL, 0, NULL));
    }
    pthread_mutex_unlock(&g_lk);
    return device != 0;
}
MMRESULT WINAPI waveOutOpen(HWAVEOUT* out, UINT dev, const WAVEFORMATEX* f, DWORD_PTR cb, DWORD_PTR user, DWORD flags) {
    (void)dev; (void)f; (void)user; (void)flags;
    if (!start()) return MMSYSERR_NODRIVER;
    g_w.open = 1; g_w.event = (HANDLE)cb;
    *out = (HWAVEOUT)&g_w;
    return MMSYSERR_NOERROR;
}
MMRESULT WINAPI waveOutPrepareHeader(HWAVEOUT h, WAVEHDR* w, UINT n) { (void)h; (void)w; (void)n; return 0; }
MMRESULT WINAPI waveOutWrite(HWAVEOUT h, WAVEHDR* w, UINT n) {
    (void)h; (void)n;
    pthread_mutex_lock(&g_lk);
    w->dwFlags = (w->dwFlags & ~WHDR_DONE) | WHDR_INQUEUE; w->next = NULL;
    if (g_w.first) g_w.last->next = w; else g_w.first = w;
    g_w.last = w;
    pthread_mutex_unlock(&g_lk);
    return 0;
}

/* ---- the methods ---- */

static HRESULT WINAPI no2(void* s, DWORD a) { (void)s; (void)a; return DS_OK; }
static HRESULT WINAPI qi(void* s, REFIID r, void** o) { (void)s; (void)r; *o = NULL; return E_NOINTERFACE; }
static ULONG WINAPI b_AddRef(sbuf* b) { return (ULONG)InterlockedIncrement(&b->ref); }
static ULONG WINAPI b_Release(sbuf* b) {
    LONG n = InterlockedDecrement(&b->ref);
    if (n) return (ULONG)n;
    pthread_mutex_lock(&g_lk);
    for (sbuf** p = &g_first; *p; p = &(*p)->next) if (*p == b) { *p = b->next; break; }
    pthread_mutex_unlock(&g_lk);
    free(b->data); free(b);
    return 0;
}
static HRESULT WINAPI b_GetCaps(sbuf* b, DSBCAPS* c) { c->dwFlags = b->primary ? DSBCAPS_PRIMARYBUFFER : DSBCAPS_CTRLVOLUME; c->dwBufferBytes = b->bytes; c->dwUnlockTransferRate = c->dwPlayCpuOverhead = 0; return DS_OK; }
static HRESULT WINAPI b_GetCurrentPosition(sbuf* b, DWORD* play, DWORD* write) {
    pthread_mutex_lock(&g_lk);
    DWORD a = b->f.nBlockAlign ? b->f.nBlockAlign : 1, at = (DWORD)b->pos * a, lead = (DWORD)(b->freq / 66) * a;      /* 15 ms on: not to be written any more */
    if (b->bytes && at >= b->bytes) at %= b->bytes;
    pthread_mutex_unlock(&g_lk);
    if (play) *play = at;
    if (write) *write = b->bytes ? (at + (b->playing ? lead : 0)) % b->bytes : 0;
    return DS_OK;
}
static HRESULT WINAPI b_GetFormat(sbuf* b, void* f, DWORD n, DWORD* did) { DWORD k = n < sizeof b->f ? n : sizeof b->f; if (f) memcpy(f, &b->f, k); if (did) *did = f ? k : sizeof b->f; return DS_OK; }
static HRESULT WINAPI b_GetVolume(sbuf* b, LONG* v) { *v = b->volume; return DS_OK; }
static HRESULT WINAPI b_GetPan(sbuf* b, LONG* v) { *v = b->pan; return DS_OK; }
static HRESULT WINAPI b_GetFrequency(sbuf* b, DWORD* v) { *v = (DWORD)b->freq; return DS_OK; }
static HRESULT WINAPI b_GetStatus(sbuf* b, DWORD* s) { *s = b->playing ? DSBSTATUS_PLAYING | (b->loop ? DSBSTATUS_LOOPING : 0) : 0; return DS_OK; }
static HRESULT WINAPI b_Initialize(sbuf* b, void* d, void* desc) { (void)b; (void)d; (void)desc; return DS_OK; }
static HRESULT WINAPI b_Lock(sbuf* b, DWORD at, DWORD n, void** p1, DWORD* n1, void** p2, DWORD* n2, DWORD f) {
    if (f & DSBLOCK_FROMWRITECURSOR) b_GetCurrentPosition(b, NULL, &at);
    if (f & DSBLOCK_ENTIREBUFFER) n = b->bytes;
    if (at >= b->bytes || n > b->bytes) return DSERR_INVALIDPARAM;
    DWORD k = n < b->bytes - at ? n : b->bytes - at;
    *p1 = b->data + at; *n1 = k;
    if (p2) *p2 = n > k ? b->data : NULL;
    if (n2) *n2 = n - k;
    return DS_OK;
}
static HRESULT WINAPI b_Play(sbuf* b, DWORD r1, DWORD r2, DWORD f) { (void)r1; (void)r2; pthread_mutex_lock(&g_lk); b->loop = (f & DSBPLAY_LOOPING) != 0; b->playing = 1; pthread_mutex_unlock(&g_lk); return DS_OK; }
static HRESULT WINAPI b_SetCurrentPosition(sbuf* b, DWORD at) { pthread_mutex_lock(&g_lk); b->pos = b->f.nBlockAlign ? at / b->f.nBlockAlign : 0; pthread_mutex_unlock(&g_lk); return DS_OK; }
static HRESULT WINAPI b_SetFormat(sbuf* b, const WAVEFORMATEX* f) { b->f = *f; b->freq = (int)f->nSamplesPerSec; return DS_OK; }
static HRESULT WINAPI b_SetVolume(sbuf* b, LONG v) { b->volume = v; return DS_OK; }
static HRESULT WINAPI b_SetPan(sbuf* b, LONG v) { b->pan = v; return DS_OK; }
static HRESULT WINAPI b_SetFrequency(sbuf* b, DWORD v) { b->freq = (int)(v ? v : b->f.nSamplesPerSec); return DS_OK; }
static HRESULT WINAPI b_Stop(sbuf* b) { pthread_mutex_lock(&g_lk); b->playing = 0; pthread_mutex_unlock(&g_lk); return DS_OK; }
static HRESULT WINAPI b_Unlock(sbuf* b, void* p1, DWORD n1, void* p2, DWORD n2) { (void)b; (void)p1; (void)n1; (void)p2; (void)n2; return DS_OK; }
static HRESULT WINAPI b_Restore(sbuf* b) { (void)b; return DS_OK; }
static void* const g_buf_vt[] = { qi, b_AddRef, b_Release, b_GetCaps, b_GetCurrentPosition, b_GetFormat, b_GetVolume, b_GetPan, b_GetFrequency, b_GetStatus, b_Initialize,
    b_Lock, b_Play, b_SetCurrentPosition, b_SetFormat, b_SetVolume, b_SetPan, b_SetFrequency, b_Stop, b_Unlock, b_Restore };

typedef struct { void* vt; LONG ref; } sdev;
static ULONG WINAPI d_AddRef(sdev* d) { return (ULONG)InterlockedIncrement(&d->ref); }
static ULONG WINAPI d_Release(sdev* d) { LONG n = InterlockedDecrement(&d->ref); if (!n) free(d); return (ULONG)n; }
static HRESULT WINAPI d_CreateSoundBuffer(sdev* d, const DSBUFFERDESC* s, sbuf** o, void* u) {
    (void)d; (void)u;
    sbuf* b = (sbuf*)calloc(1, sizeof *b);
    b->vt = (void*)g_buf_vt; b->ref = 1;
    b->primary = (s->dwFlags & DSBCAPS_PRIMARYBUFFER) != 0;
    b->f = (WAVEFORMATEX){ WAVE_FORMAT_PCM, 2, 22050, 88200, 4, 16, 0 };
    if (s->lpwfxFormat && !b->primary) memcpy(&b->f, s->lpwfxFormat, 16);
    b->freq = (int)b->f.nSamplesPerSec;
    b->bytes = b->primary ? 32768 : s->dwBufferBytes;
    b->data = (uint8_t*)malloc(b->bytes + 16);
    memset(b->data, b->f.wBitsPerSample == 8 ? 128 : 0, b->bytes + 16);
    fprintf(stderr, "[sound] DirectSound buffer: %lu bytes, %lu Hz, %d bits, %d channels%s\n", b->bytes, b->f.nSamplesPerSec, b->f.wBitsPerSample, b->f.nChannels, b->primary ? " (primary)" : "");
    pthread_mutex_lock(&g_lk);
    b->next = g_first; g_first = b;
    pthread_mutex_unlock(&g_lk);
    *o = b;
    return DS_OK;
}
static HRESULT WINAPI d_GetCaps(sdev* d, DWORD* c) { (void)d; DWORD n = c[0]; if (n > 4 && n <= 96) memset(c + 1, 0, n - 4); if (n > 4) c[1] = 0xF5F; return DS_OK; }
static HRESULT WINAPI d_Duplicate(sdev* d, sbuf* a, sbuf** o) {
    DSBUFFERDESC s = { sizeof s, 0, a->bytes, 0, &a->f };
    HRESULT r = d_CreateSoundBuffer(d, &s, o, NULL);
    memcpy((*o)->data, a->data, a->bytes);
    return r;
}
static HRESULT WINAPI d_SetCooperativeLevel(sdev* d, HWND w, DWORD l) { (void)d; (void)w; (void)l; return DS_OK; }
static HRESULT WINAPI d_Compact(sdev* d) { (void)d; return DS_OK; }
static HRESULT WINAPI d_GetSpeakerConfig(sdev* d, DWORD* c) { (void)d; *c = 4; return DS_OK; }
static void* const g_dev_vt[] = { qi, d_AddRef, d_Release, d_CreateSoundBuffer, d_GetCaps, d_Duplicate, d_SetCooperativeLevel, d_Compact, d_GetSpeakerConfig, no2, no2 };
HRESULT WINAPI DirectSoundCreate(const GUID* g, void** o, void* u) {
    (void)g; (void)u;
    start();
    sdev* d = (sdev*)calloc(1, sizeof *d);
    d->vt = (void*)g_dev_vt; d->ref = 1;
    *o = d;
    return DS_OK;
}
