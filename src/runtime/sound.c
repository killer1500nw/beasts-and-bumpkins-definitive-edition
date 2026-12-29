/*
 * The game's sound: QMixer (QMIXER95.DLL, 1996) and the CD's music.
 *
 * Eight channels of mono samples in the game's memory, each with a pitch, a
 * volume and a place from left to right, and the CD tracks ripped to
 * music\beastsNN.wav, mixed here to 44.1 kHz stereo and played with waveOut.
 * The channel state is in hs, so a save state keeps what was playing.
 */
#include "bb.h"
#include <mmsystem.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

#define RATE  44100
#define CHUNK 441                         /* 10 ms */
#define NBUF  5
#define SESSION 0x514D4958u

static CRITICAL_SECTION g_lock;
static HWAVEOUT g_out;
static WAVEHDR  g_hdr[NBUF];
static int16_t  g_pcm[NBUF][CHUNK * 2];
static HANDLE   g_event;
static FILE*    g_wav;
static uint32_t g_wav_bytes;
static struct { int track; const int16_t* pcm; uint32_t frames; void* view; } g_track;

void sound_lock(void)   { EnterCriticalSection(&g_lock); }
void sound_unlock(void) { LeaveCriticalSection(&g_lock); }

/* ---- music ---------------------------------------------------------------- */

static int open_track(int n) {
    char path[MAX_PATH];
    if (g_track.track == n) return g_track.pcm != NULL;
    if (g_track.view) UnmapViewOfFile(g_track.view);
    memset(&g_track, 0, sizeof g_track);
    g_track.track = n;
    _snprintf(path, sizeof path - 1, "%sbeasts%02d.wav", g_music_dir, n);
    path[sizeof path - 1] = 0;
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) { fprintf(stderr, "[music] no %s\n", path); return 0; }
    DWORD size = GetFileSize(f, NULL);
    HANDLE m = CreateFileMappingA(f, NULL, PAGE_READONLY, 0, 0, NULL);
    uint8_t* v = m ? (uint8_t*)MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (m) CloseHandle(m);
    CloseHandle(f);
    if (!v) return 0;
    g_track.view = v;
    for (DWORD at = 12; at + 8 <= size;) {        /* RIFF chunks, to "data" */
        uint32_t len = *(uint32_t*)(v + at + 4);
        if (!memcmp(v + at, "data", 4)) {
            if (len > size - at - 8) len = size - at - 8;
            g_track.pcm = (const int16_t*)(v + at + 8);
            g_track.frames = len / 4;
            break;
        }
        at += 8 + len + (len & 1);
    }
    return g_track.pcm != NULL;
}

/* "play cdaudio from N" with no end plays to the end of the disc; the game
 * stops it by the clock. */
void shim_mciSendStringA(void) {
    const char* cmd = (const char*)PTR(ARG(0));
    char* out = (char*)PTR(ARG(1));
    int n;
    if (out && ARG(2)) *out = 0;
    sound_lock();
    if (sscanf(cmd, "play cdaudio from %d", &n) == 1) { hs->track = n & 0xFF; hs->track_pos = 0; fprintf(stderr, "[music] track %d\n", hs->track); }
    else if (!strncmp(cmd, "stop cdaudio", 12)) hs->track = 0;
    sound_unlock();
    RET(0, 4);
}

/* ---- mixing ---------------------------------------------------------------- */

static float sample(const bb_chan* c, uint32_t i) {
    return c->bits == 16 ? ((const int16_t*)PTR(c->data))[i] / 32768.0f
                         : (((const uint8_t*)PTR(c->data))[i] - 128) / 128.0f;
}

/* The alarm: a village's bell, struck six times in haste. Made here, of the
 * partials a bell has: each its pitch, how loud it is and how long it rings. */
enum { STROKES = 6, APART = RATE * 42 / 100, RINGS = RATE * 5 / 2, BELL = APART * (STROKES - 1) + RINGS };
static float* g_bell;
static int g_bell_at = BELL;
void sound_alarm(void) {
    static const float part[][3] = { { .5f, .35f, 1.8f }, { 1, .5f, 1.4f }, { 1.004f, .2f, 1.4f }, { 1.19f, .45f, 1.1f }, { 1.5f, .25f, .9f }, { 2, .6f, .8f }, { 2.006f, .25f, .8f },
        { 2.51f, .25f, .5f }, { 2.66f, .2f, .45f }, { 3.01f, .2f, .35f }, { 4.17f, .15f, .2f }, { 5.43f, .1f, .12f } };
    const double tau = 6.283185307179586, note = 350;
    if (!g_bell) {
        float *b = calloc(BELL, sizeof *b), *one = calloc(RINGS, sizeof *one), most = 0;
        if (!b || !one) { free(b); free(one); return; }
        for (int p = 0; p < (int)(sizeof part / sizeof part[0]); p++) {
            double w = tau * note * part[p][0] / RATE, k = 2 * cos(w), s1 = -sin(w), s2 = -sin(2 * w), fade = exp(-3 / (part[p][2] * RATE)), a = part[p][1];      /* a sine, from the two before it */
            for (int i = 0; i < RINGS; i++) { double s = k * s1 - s2; s2 = s1; s1 = s; one[i] += (float)(s * a); a *= fade; }
        }
        for (int i = 0; i < RINGS; i++) {
            if (i < RATE / 500) one[i] *= i / (RATE / 500.0f);                 /* no click at the start, nor at the end */
            if (i > RINGS - RATE / 10) one[i] *= (RINGS - i) / (RATE / 10.0f);
        }
        for (int n = 0; n < STROKES; n++) for (int i = 0; i < RINGS; i++) b[n * APART + i] += one[i] * (n & 1 ? .8f : 1);
        for (int i = 0; i < BELL; i++) if (fabsf(b[i]) > most) most = fabsf(b[i]);
        for (int i = 0; i < BELL; i++) b[i] *= .7f / most;
        free(one);
        g_bell = b;
    }
    sound_lock();
    g_bell_at = 0;
    sound_unlock();
}

static void mix(int16_t* out) {
    static float buf[CHUNK * 2];
    memset(buf, 0, sizeof buf);
    sound_lock();
    if (hs->track && open_track(hs->track)) {
        float g = g_opt.music / 100.0f / 32768.0f;
        for (int i = 0; i < CHUNK; i++) {
            if (hs->track_pos >= g_track.frames) {
                hs->track++; hs->track_pos = 0;
                if (!open_track(hs->track)) { hs->track = 0; break; }
            }
            buf[2 * i]     += g_track.pcm[2 * hs->track_pos] * g;
            buf[2 * i + 1] += g_track.pcm[2 * hs->track_pos + 1] * g;
            hs->track_pos++;
        }
    }
    for (int k = 0; k < BB_CHANS; k++) {
        bb_chan* c = &hs->ch[k];
        uint32_t len = c->bytes / (c->bits == 16 ? 2 : 1);
        if (!c->playing || c->paused) continue;
        if (!len || !c->data) { c->playing = 0; continue; }
        float v = c->volume / 32767.0f * g_opt.sfx / 100.0f, a = c->azimuth / 90.0f;
        float l = v * (a > 0 ? 1 - 0.85f * a : 1), r = v * (a < 0 ? 1 + 0.85f * a : 1);
        double step = c->freq / RATE;
        for (int i = 0; i < CHUNK; i++) {
            if (c->pos >= len) {
                if (!c->loops) { c->playing = 0; break; }
                if (c->loops != 0xFFFF) c->loops--;
                c->pos = fmod(c->pos, len);
            }
            uint32_t p = (uint32_t)c->pos;
            float s0 = sample(c, p), s1 = p + 1 < len ? sample(c, p + 1) : c->loops ? sample(c, 0) : 0;
            float s = s0 + (s1 - s0) * (float)(c->pos - p);
            buf[2 * i] += s * l;
            buf[2 * i + 1] += s * r;
            c->pos += step;
        }
    }
    for (int i = 0; i < CHUNK && g_bell_at < BELL; i++, g_bell_at++) {
        float s = g_bell[g_bell_at] * g_opt.sfx / 100.0f;
        buf[2 * i] += s; buf[2 * i + 1] += s;
    }
    sound_unlock();
    for (int i = 0; i < CHUNK * 2; i++) {
        float s = buf[i];
        out[i] = (int16_t)(s > 1 ? 32767 : s < -1 ? -32767 : s * 32767);
    }
}

static DWORD WINAPI sound_thread(LPVOID unused) {
    (void)unused;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    if (!g_out) {                         /* headless: the same mixing, by the clock */
        static int16_t pcm[CHUNK * 2];
        DWORD next = timeGetTime();
        for (;;) {
            mix(pcm);
            sound_lock();
            if (g_wav) g_wav_bytes += 4 * (uint32_t)fwrite(pcm, 4, CHUNK, g_wav);
            sound_unlock();
            next += 10;
            LONG wait = (LONG)(next - timeGetTime());
            if (wait > 0) Sleep(wait); else if (wait < -500) next = timeGetTime();
        }
    }
    for (;;) {
        for (int i = 0; i < NBUF; i++)
            if (g_hdr[i].dwFlags & WHDR_DONE || !(g_hdr[i].dwFlags & WHDR_INQUEUE)) {
                mix(g_pcm[i]);
                waveOutWrite(g_out, &g_hdr[i], sizeof g_hdr[i]);
            }
        WaitForSingleObject(g_event, 100);
    }
}

void sound_init(const char* wav) {
    WAVEFORMATEX f = { WAVE_FORMAT_PCM, 2, RATE, RATE * 4, 4, 16, 0 };
    InitializeCriticalSection(&g_lock);
    g_event = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (wav && (g_wav = fopen(wav, "wb")) != NULL) { char z[44] = { 0 }; fwrite(z, 1, 44, g_wav); }
    if (!g_headless && waveOutOpen(&g_out, WAVE_MAPPER, &f, (DWORD_PTR)g_event, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        g_out = NULL;
        fprintf(stderr, "[sound] no sound device\n");
    }
    for (int i = 0; g_out && i < NBUF; i++) {
        g_hdr[i].lpData = (LPSTR)g_pcm[i];
        g_hdr[i].dwBufferLength = sizeof g_pcm[i];
        waveOutPrepareHeader(g_out, &g_hdr[i], sizeof g_hdr[i]);
    }
    CloseHandle(CreateThread(NULL, 0, sound_thread, NULL, 0, NULL));
}
void sound_finish(void) {
    if (!g_wav) return;
    sound_lock();
    uint32_t h[11] = { 0x46464952, 36 + g_wav_bytes, 0x45564157, 0x20746D66, 16, 0x00020001, RATE, RATE * 4, 0x00100004, 0x61746164, g_wav_bytes };
    fseek(g_wav, 0, SEEK_SET);
    fwrite(h, 4, 11, g_wav);
    fclose(g_wav);
    g_wav = NULL;
    sound_unlock();
}

/* ---- QMixer ------------------------------------------------------------------
 * stdcall, 0 for success. Its structures are packed; the offsets are from the
 * game's own use of them (sub_00463982, sub_0046407B). */

typedef struct { uint32_t data, bytes, rate, bits; } wave;     /* what OpenWave's handle points at */

static bb_chan* chan(uint32_t n) { return n < BB_CHANS ? &hs->ch[n] : NULL; }
static uint16_t rd16(uint32_t va) { return *(uint16_t*)PTR(va); }

void q_ok2(void)           { RET(0, 2); }
void q_ConfigureInit(void) { RET(SESSION, 1); }
void q_CloseSession(void)  { sound_lock(); memset(hs->ch, 0, sizeof hs->ch); sound_unlock(); RET(0, 1); }
void q_OpenChannel(void)   { for (int i = 0; i < BB_CHANS; i++) hs->ch[i].open = 1; RET(0, 3); }
void q_IsChannelDone(void) { bb_chan* c = chan(ARG(1)); RET(!c || !c->playing, 2); }
void q_FlushChannel(void)  { bb_chan* c = chan(ARG(1)); sound_lock(); if (c) c->playing = c->paused = 0; sound_unlock(); RET(0, 3); }
void q_FreeWave(void)      { bb_free(PTR(ARG(1))); RET(0, 2); }
void q_OpenWave(void) {                   /* (session, {format*, data, bytes, ...}, 0, 8: from memory) */
    uint32_t p = ARG(1), fmt = MEM32(p);
    wave* w = (wave*)bb_alloc(sizeof *w, 1);
    w->rate = MEM32(fmt + 4);
    w->bits = rd16(fmt + 14);
    w->data = MEM32(p + 4);
    w->bytes = MEM32(p + 8);
    RET(VA(w), 4);
}
void q_Play(void) {
    uint32_t p = ARG(0);
    bb_chan* c = chan(MEM32(p + 6));
    wave* w = (wave*)PTR(MEM32(p + 10));
    if (!c || !w) { RET(1, 1); return; }
    sound_lock();
    c->data = w->data; c->bytes = w->bytes; c->bits = w->bits;
    if (c->rate == 0 || c->freq <= 0) c->freq = w->rate;
    c->rate = w->rate;
    c->loops = rd16(p + 22);
    c->volume = (int)MEM32(p + 24);
    c->azimuth = (int)MEM32(p + 36);
    c->pos = 0;
    c->paused = 0;
    c->playing = 1;
    sound_unlock();
    RET(0, 1);
}
void q_SetFrequency(void) { bb_chan* c = chan(ARG(1)); if (c) c->freq = ARG(3) ? ARG(3) : c->rate; RET(0, 4); }
void q_SetVolume(void)    { bb_chan* c = chan(ARG(1)); if (c) c->volume = (int)ARG(3); RET(0, 4); }
void q_SetPosition(void)  { bb_chan* c = chan(ARG(1)); if (c) c->azimuth = (int)MEM32(ARG(3)); RET(0, 4); }
static void pause_all(int on) {
    uint32_t n = ARG(1), all = ARG(2) & 1;
    sound_lock();
    for (uint32_t i = 0; i < BB_CHANS; i++) if (all || i == n) hs->ch[i].paused = on;
    sound_unlock();
    RET(0, 3);
}
void q_Pause(void)          { pause_all(1); }
void q_Restart(void)        { pause_all(0); }
void q_GetDirectSound(void) { MEM32(ARG(1)) = 1; RET(0, 2); }      /* only tested for being there */
void q_GetOptions(void)     { MEM32(ARG(1)) = hs->mix_options; RET(0, 2); }
void q_SetOptions(void)     { uint32_t m = ARG(2); hs->mix_options = (hs->mix_options & ~m) | (ARG(1) & m); RET(0, 3); }
