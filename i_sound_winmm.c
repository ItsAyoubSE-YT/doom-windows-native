/* Windows port: Copyright (C) 2026 Ayoub Assouar
   SPDX-License-Identifier: GPL-2.0-only */
/* WinMM (waveOut) audio backend for linuxdoom-1.10.
   Sound effects: 8 mixed channels from the WAD's DS* lumps.
   Music: MUS sequencer playing the WAD's GENMIDI instruments on an
   emulated OPL3 chip (Nuked-OPL3, see opl3.c and LICENSE.Nuked-OPL3). */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <stdio.h>

#include "doomstat.h"
#include "i_system.h"
#include "i_sound.h"
#include "w_wad.h"
#include "z_zone.h"
#include "opl3.h"

#define RATE 48000
#define PERIOD 512
#define NBUF 4
#define NCHAN 8
#define MUSGAIN 2.0f
#define NVOICE 18

static CRITICAL_SECTION lock;
static int lock_init;
static HWAVEOUT wave;
static WAVEHDR hdrs[NBUF];
static int16_t bufs[NBUF][PERIOD * 2];
static HANDLE thread;
static volatile int running;
static int peak_sfx, peak_mus;
char *sndserver_filename = "none";   /* named by m_misc.c defaults table */

typedef struct {
    const uint8_t *data;
    uint32_t len, pos, step;    /* 16.16 */
    int left, right, handle, id;
} chan_t;
static chan_t chan[NCHAN];
static struct { const uint8_t *data; uint32_t len, rate; } cache[NUMSFX];
static int nexthandle = 100;

static int load_sfx(int id)
{
    sfxinfo_t *s = &S_sfx[id];
    char name[16];
    int lump, size;
    uint8_t *p;
    uint32_t n;

    if (cache[id].data) return 1;
    if (s->link) s = s->link;
    sprintf(name, "ds%s", s->name);
    lump = W_CheckNumForName(name);
    if (lump < 0) lump = W_CheckNumForName("dspistol");
    if (lump < 0 || (size = W_LumpLength(lump)) < 8 || !(p = malloc(size))) return 0;
    W_ReadLump(lump, p);
    n = p[4] | p[5] << 8 | p[6] << 16 | (uint32_t)p[7] << 24;
    if (n > (uint32_t)size - 8) n = size - 8;
    cache[id].rate = p[2] | p[3] << 8;
    cache[id].data = p + 8;
    cache[id].len = n;
    S_sfx[id].data = p;
    return 1;
}

static void set_vol(chan_t *c, int vol, int sep)
{
    int l, r;
    vol *= 8;
    if (vol < 0) vol = 0;
    if (vol > 127) vol = 127;
    sep += 1;
    l = vol - ((vol * sep * sep) >> 16);
    sep -= 257;
    r = vol - ((vol * sep * sep) >> 16);
    c->left = l < 0 ? 0 : l;
    c->right = r < 0 ? 0 : r;
}

static uint32_t step_for(int id, int pitch)
{
    return (uint32_t)(cache[id].rate * pow(2.0, (pitch - 128) / 64.0) / RATE * 65536.0);
}

int I_GetSfxLumpNum(sfxinfo_t *sfx)
{
    char name[16];
    sprintf(name, "ds%s", sfx->name);
    return W_GetNumForName(name);
}

int I_StartSound(int id, int vol, int sep, int pitch, int priority)
{
    int i, slot = 0, handle;
    if (!running || id < 1 || id >= NUMSFX || !load_sfx(id)) return 0;
    EnterCriticalSection(&lock);
    for (i = 0; i < NCHAN; i++) {
        if (!chan[i].data) { slot = i; break; }
        if (chan[i].handle < chan[slot].handle) slot = i;
    }
    handle = nexthandle++;
    chan[slot].data = cache[id].data;
    chan[slot].len = cache[id].len;
    chan[slot].pos = 0;
    chan[slot].step = step_for(id, pitch);
    chan[slot].handle = handle;
    chan[slot].id = id;
    set_vol(&chan[slot], vol, sep);
    LeaveCriticalSection(&lock);
    return handle;
}

static chan_t *find(int handle)
{
    int i;
    for (i = 0; i < NCHAN; i++)
        if (chan[i].data && chan[i].handle == handle) return &chan[i];
    return NULL;
}

void I_StopSound(int handle)
{
    chan_t *c;
    EnterCriticalSection(&lock);
    if ((c = find(handle))) c->data = NULL;
    LeaveCriticalSection(&lock);
}

int I_SoundIsPlaying(int handle)
{
    int r;
    EnterCriticalSection(&lock);
    r = find(handle) != NULL;
    LeaveCriticalSection(&lock);
    return r;
}

void I_UpdateSoundParams(int handle, int vol, int sep, int pitch)
{
    chan_t *c;
    EnterCriticalSection(&lock);
    if ((c = find(handle))) {
        set_vol(c, vol, sep);
        c->step = step_for(c->id, pitch);
    }
    LeaveCriticalSection(&lock);
}
/* ---------- music ---------- */
typedef struct {
    int on, ch, note, vel;
    float semis;
    const uint8_t *g;
    unsigned age;
} voice_t;
static voice_t voice[NVOICE];
static struct { int inst, vol, pan; float bend; int vel; } mch[16];
static opl3_chip opl;
#define GENMIDI_SIZE (8 + 175 * 36)
static uint8_t *genmidi;
static uint8_t *song;
static int songlen, songpos, songloop, playing, mus_paused, musvol = 8;
static float ticks_left;
static unsigned agec;

static void opl_write(int reg, int val) { OPL3_WriteRegBuffered(&opl, reg, val); }

static void opl_reset(void)
{
    OPL3_Reset(&opl, RATE);
    opl_write(0x105, 0x01);
    opl_write(0x01, 0x20);
    memset(voice, 0, sizeof voice);
}

static int chan_reg(int i) { return (i >= 9 ? 0x100 : 0) + i % 9; }
static int op_reg(int i, int car)
{
    static const int slot[9] = { 0, 1, 2, 8, 9, 10, 16, 17, 18 };
    return (i >= 9 ? 0x100 : 0) + slot[i % 9] + (car ? 3 : 0);
}

static void set_level(int i)
{
    voice_t *v = &voice[i];
    float a = v->vel / 127.0f * mch[v->ch].vol / 127.0f;
    int extra = a > 0 ? (int)(-40.0f * log10f(a) / 0.75f + 0.5f) : 63;
    int car;
    for (car = 0; car < 2; car++) {
        const uint8_t *o = v->g + car * 7;
        int level = o[5] & 63;
        if (car || (v->g[6] & 1)) level += extra;
        if (level > 63) level = 63;
        opl_write(0x40 + op_reg(i, car), (o[4] & 0xC0) | level);
    }
}

static void set_pan(int i)
{
    int pan = mch[voice[i].ch].pan;
    int sides = pan < 48 ? 0x10 : pan > 80 ? 0x20 : 0x30;
    opl_write(0xC0 + chan_reg(i), (voice[i].g[6] & 0x0F) | sides);
}

static void set_freq(int i)
{
    voice_t *v = &voice[i];
    float semis = v->semis + (v->ch != 15 ? mch[v->ch].bend : 0);
    float f = 440.0f * powf(2.0f, (semis - 69) / 12.0f) * (1 << 20) / 49716.0f;
    int block = 0, fnum;
    while (f >= 1023.5f && block < 7) { f /= 2; block++; }
    fnum = f > 1023 ? 1023 : (int)(f + 0.5f);
    if (fnum > 1023) fnum = 1023;
    opl_write(0xA0 + chan_reg(i), fnum & 255);
    opl_write(0xB0 + chan_reg(i), (v->on ? 0x20 : 0) | block << 2 | fnum >> 8);
}

static void key_off(int i)
{
    voice[i].on = 0;
    voice[i].age = ++agec;
    set_freq(i);
}

static void note_off(int ch, int note)
{
    int i;
    for (i = 0; i < NVOICE; i++)
        if (voice[i].on && voice[i].ch == ch && (note < 0 || voice[i].note == note))
            key_off(i);
}

static int alloc_voice(void)
{
    int i, best = 0;
    for (i = 1; i < NVOICE; i++)
        if (voice[i].on < voice[best].on ||
            (voice[i].on == voice[best].on && voice[i].age < voice[best].age))
            best = i;
    if (voice[best].on) key_off(best);
    return best;
}

static void note_on(int ch, int note, int vel)
{
    const uint8_t *ins;
    int flags, fixed, idx, v, n, car;

    if (!genmidi) return;
    if (ch == 15) {
        if (note < 35 || note > 81) return;
        idx = 128 + note - 35;
    } else
        idx = mch[ch].inst & 127;
    ins = genmidi + 8 + idx * 36;
    flags = ins[0] | ins[1] << 8;
    fixed = flags & 1;
    n = (flags & 4) ? 2 : 1;
    for (v = 0; v < n; v++) {
        int i = alloc_voice();
        voice_t *vc = &voice[i];
        const uint8_t *g = ins + 4 + v * 16;
        int offset = (int16_t)(g[14] | g[15] << 8);
        float semis = fixed ? ins[3] : ch == 15 ? note : note + offset;
        if (v == 1) semis += (ins[2] - 128) / 64.0f;
        while (semis < 0) semis += 12;
        while (semis > 127) semis -= 12;
        vc->on = 1; vc->ch = ch; vc->note = note; vc->vel = vel;
        vc->semis = semis; vc->g = g; vc->age = ++agec;
        for (car = 0; car < 2; car++) {
            const uint8_t *o = g + car * 7;
            int r = op_reg(i, car);
            opl_write(0x20 + r, o[0]); opl_write(0x60 + r, o[1]);
            opl_write(0x80 + r, o[2]); opl_write(0xE0 + r, o[3]);
        }
        set_level(i); set_pan(i); set_freq(i);
    }
}

static void update_channel(int ch, void (*set)(int))
{
    int i;
    for (i = 0; i < NVOICE; i++)
        if (voice[i].g && voice[i].ch == ch) set(i);
}

static int next_byte(void) { return songpos < songlen ? song[songpos++] : 0x60; }

static void restart_song(void)
{
    int i;
    songpos = song[6] | song[7] << 8;
    ticks_left = 0;
    for (i = 0; i < 16; i++) {
        mch[i].inst = 0; mch[i].vol = 100; mch[i].pan = 64;
        mch[i].bend = 0; mch[i].vel = 100;
    }
}

static void sequence(void)
{
    int guard = 0;
    while (playing && guard++ < 2000) {
        int ev = next_byte(), ch = ev & 15, type = (ev >> 4) & 7, a, b;
        switch (type) {
        case 0: note_off(ch, next_byte() & 127); break;
        case 1: a = next_byte(); if (a & 128) mch[ch].vel = next_byte() & 127; note_on(ch, a & 127, mch[ch].vel); break;
        case 2: mch[ch].bend = (next_byte() - 128) / 64.0f; if (ch != 15) update_channel(ch, set_freq); break;
        case 3: a = next_byte(); if (a == 10 || a == 11) note_off(ch, -1); break;
        case 4: a = next_byte(); b = next_byte();
            if (a == 0) mch[ch].inst = b;
            else if (a == 3) { mch[ch].vol = b & 127; update_channel(ch, set_level); }
            else if (a == 4) { mch[ch].pan = b & 127; update_channel(ch, set_pan); }
            break;
        case 6: if (songloop) restart_song(); else playing = 0; continue;
        case 5: break;
        default: next_byte(); break;
        }
        if (ev & 128) {
            int d = 0, c; do { c = next_byte(); d = d * 128 + (c & 127); } while (c & 128);
            ticks_left += d; if (d) return;
        }
    }
}

static void render_music(float *out, int frames)
{
    int f;
    for (f = 0; f < frames; f++) {
        int16_t s[2];
        if (mus_paused) { out[f * 2] = out[f * 2 + 1] = 0; continue; }
        if (playing) { if (ticks_left <= 0) sequence(); ticks_left -= 140.0f / RATE; }
        OPL3_GenerateResampled(&opl, s);
        out[f * 2] = s[0] * MUSGAIN * musvol / 15.0f;
        out[f * 2 + 1] = s[1] * MUSGAIN * musvol / 15.0f;
    }
}
/* ---------- mixer thread ---------- */
static int clamp16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }

static void mix_one(int16_t *out)
{
    static float mus[PERIOD * 2];
    int f, i;
    EnterCriticalSection(&lock);
    render_music(mus, PERIOD);
    for (f = 0; f < PERIOD; f++) {
        int l = 0, r = 0, m;
        for (i = 0; i < NCHAN; i++) {
            chan_t *c = &chan[i];
            uint32_t p; int s;
            if (!c->data) continue;
            p = c->pos >> 16;
            if (p >= c->len) { c->data = NULL; continue; }
            s = (c->data[p] - 128) << 8;
            l += s * c->left / 127;
            r += s * c->right / 127;
            c->pos += c->step;
        }
        if (abs(l) > peak_sfx) peak_sfx = abs(l);
        m = abs((int)mus[f * 2]); if (m > peak_mus) peak_mus = m;
        out[f * 2] = clamp16(l / 2 + (int)mus[f * 2]);
        out[f * 2 + 1] = clamp16(r / 2 + (int)mus[f * 2 + 1]);
    }
    LeaveCriticalSection(&lock);
}

static DWORD WINAPI mixer_thread(LPVOID arg)
{
    int i = 0;
    (void)arg;
    while (running) {
        WAVEHDR *h = &hdrs[i];
        if (h->dwFlags & WHDR_DONE) waveOutUnprepareHeader(wave, h, sizeof(*h));
        if (!(h->dwFlags & WHDR_INQUEUE)) {
            mix_one(bufs[i]);
            h->lpData = (LPSTR)bufs[i];
            h->dwBufferLength = PERIOD * 2 * sizeof(int16_t);
            h->dwFlags = 0;
            if (waveOutPrepareHeader(wave, h, sizeof(*h)) == MMSYSERR_NOERROR)
                waveOutWrite(wave, h, sizeof(*h));
            i = (i + 1) % NBUF;
        } else {
            Sleep(1);
        }
    }
    return 0;
}

void I_InitSound(void)
{
    WAVEFORMATEX wf;
    int i;
    if (!lock_init) { InitializeCriticalSection(&lock); lock_init = 1; }
    opl_reset();
    for (i = 1; i < NUMSFX; i++) load_sfx(i);
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = RATE;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = wf.nChannels * wf.wBitsPerSample / 8;
    wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;
    if (waveOutOpen(&wave, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        fprintf(stderr, "I_InitSound: waveOutOpen failed (continuing without sound)\n");
        return;
    }
    memset(hdrs, 0, sizeof(hdrs));
    running = 1;
    thread = CreateThread(NULL, 0, mixer_thread, NULL, 0, NULL);
    if (!thread) { running = 0; waveOutClose(wave); wave = NULL; }
    printf("I_InitSound: WinMM %d Hz stereo\n", RATE);
}

void I_ShutdownSound(void)
{
    int i;
    if (!running) return;
    running = 0;
    WaitForSingleObject(thread, 2000);
    CloseHandle(thread);
    waveOutReset(wave);
    for (i = 0; i < NBUF; i++)
        if (hdrs[i].dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(wave, &hdrs[i], sizeof(hdrs[i]));
    waveOutClose(wave); wave = NULL;
    printf("I_ShutdownSound: peak sfx %d, peak music %d\n", peak_sfx, peak_mus);
}

void I_SetChannels(void) {}
void I_UpdateSound(void) {}
void I_SubmitSound(void) {}
void I_SetSfxVolume(int volume) { snd_SfxVolume = volume; }
void I_InitMusic(void) {}
void I_ShutdownMusic(void) {}
void I_SetMusicVolume(int volume) { snd_MusicVolume = volume; musvol = volume > 15 ? 15 : volume < 0 ? 0 : volume; }

int I_RegisterSong(void *data)
{
    const uint8_t *p = (const uint8_t *)data;
    int len, lump;
    if (memcmp(p, "MUS\x1a", 4)) return 0;
    len = (p[4] | p[5] << 8) + (p[6] | p[7] << 8);
    EnterCriticalSection(&lock);
    if (!genmidi && (lump = W_CheckNumForName("GENMIDI")) >= 0 &&
        W_LumpLength(lump) >= GENMIDI_SIZE && (genmidi = malloc(W_LumpLength(lump))))
        W_ReadLump(lump, genmidi);
    playing = 0;
    free(song);
    song = malloc(len);
    if (song) { memcpy(song, p, len); songlen = len; }
    LeaveCriticalSection(&lock);
    return 1;
}

void I_PlaySong(int handle, int looping)
{
    EnterCriticalSection(&lock);
    if (handle && song) { opl_reset(); songloop = looping; restart_song(); playing = 1; mus_paused = 0; }
    LeaveCriticalSection(&lock);
}
void I_PauseSong(int handle) { (void)handle; mus_paused = 1; }
void I_ResumeSong(int handle) { (void)handle; mus_paused = 0; }
void I_StopSong(int handle)
{
    (void)handle;
    EnterCriticalSection(&lock);
    playing = 0; opl_reset();
    LeaveCriticalSection(&lock);
}
void I_UnRegisterSong(int handle) { I_StopSong(handle); }
int I_QrySongPlaying(int handle) { (void)handle; return playing; }
