/* DirectSound for the game: DirectSoundCreate and the IDirectSound and IDirectSoundBuffer COM objects,
 * built in guest memory with host-function vtables, mixed here and streamed to the host (audio.h).
 *
 * The game mixes its sounds itself into one looping 16-bit stereo buffer and follows its play
 * position; it can also give single sounds buffers of their own. No 3D buffers, no EAX and no
 * capture are offered, so everything else stays on the game's software path.
 *
 * Time: the play position of every buffer moves when samples are mixed for the device, which happens
 * as far ahead as LATENCY_MS, whenever the game asks for a position and at guest thread switches. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "plat.h"
#include "rt.h"

#define DS_OK 0u
#define DSERR_NODRIVER 0x88780078u
#define DSERR_INVALIDPARAM 0x80070057u
#define DSERR_UNSUPPORTED 0x80004001u
#define E_NOINTERFACE_ 0x80004002u

#define LATENCY_MS 60u
#define MAX_BUFS 128
#define CHUNK 1024u

typedef struct Buf {
    uint32_t guest, data, size, flags;  /* data: the samples in guest memory */
    int used, refs, primary, playing, loop;
    uint32_t channels, bits, rate, freq;
    uint32_t pos, frac;                 /* play position in frames, and its 16-bit fraction */
    uint32_t lock_end, wend;            /* frames: the end of the game's lock, and of what it has written so far */
    int written;
    int32_t vol, pan;                   /* 1/100 dB, as the game sets them */
    float gl, gr;
} Buf;
static Buf g_buf[MAX_BUFS];
static uint32_t g_vt_ds, g_vt_buf, g_rate;
static int g_open, g_null;
static uint32_t g_null_t0, g_null_pushed;

/* The buffers and the output belong to whoever holds this: the run-token holder inside the calls below and in
 * dsound_pump, or the feeder (dsound_feed), which only tries. */
static volatile int g_lock;
static void lock(void) { uint32_t n = 0; while (__sync_lock_test_and_set(&g_lock, 1)) if (++n > 2000u) plat_sleep_ms(1); }
static void unlock(void) { __sync_lock_release(&g_lock); }

static void device(uint32_t rate) {
    if (g_open && rate == g_rate) return;
    if (g_open && !g_null) audio_close();
    g_rate = rate;
    g_open = 1;
    g_null = x86_det || !audio_open(rate);      /* no device: a silent one in real time, so the game's sound clock runs */
    if (g_null) { rt_log("dsound: no audio device, playing to a silent one"); g_null_t0 = plat_ticks_ms(); g_null_pushed = 0; }
}

static void gains(Buf *b) {
    float v = b->vol <= -10000 ? 0.0f : powf(10.0f, (float)b->vol / 2000.0f);
    b->gl = v * (b->pan > 0 ? powf(10.0f, (float)-b->pan / 2000.0f) : 1.0f);
    b->gr = v * (b->pan < 0 ? powf(10.0f, (float)b->pan / 2000.0f) : 1.0f);
}

static inline int32_t sample_at(const Buf *b, uint32_t frame, uint32_t ch) {
    uint32_t i = frame * b->channels + (ch < b->channels ? ch : 0);
    return b->bits == 8 ? ((int32_t)LD8(b->data + i) - 128) * 256 : (int16_t)LD16(b->data + 2u * i);
}

static void mix_buf(Buf *b, int32_t *out, uint32_t n) {
    uint32_t frames = b->size / (b->channels * b->bits / 8u), k, step;
    int unity = b->gl == 1.0f && b->gr == 1.0f;
    if (!frames) return;
    step = (uint32_t)(((uint64_t)b->freq << 16) / g_rate);
    for (k = 0; k < n; k++) {
        int32_t l, r;
        uint64_t at;
        if (b->pos >= frames) {
            if (!b->loop) { b->playing = 0; b->pos = b->frac = 0; return; }
            b->pos %= frames;
        }
        l = sample_at(b, b->pos, 0); r = sample_at(b, b->pos, 1);
        if (b->frac) {                          /* between two samples */
            uint32_t nx = b->pos + 1 < frames ? b->pos + 1 : b->loop ? 0 : b->pos;
            l += (int32_t)(((int64_t)(sample_at(b, nx, 0) - l) * (int32_t)b->frac) >> 16);
            r += (int32_t)(((int64_t)(sample_at(b, nx, 1) - r) * (int32_t)b->frac) >> 16);
        }
        if (!unity) { l = (int32_t)((float)l * b->gl); r = (int32_t)((float)r * b->gr); }
        out[2 * k] += l; out[2 * k + 1] += r;
        at = (uint64_t)b->frac + step;
        b->pos += (uint32_t)(at >> 16); b->frac = (uint32_t)at & 0xFFFFu;
    }
}

/* DirectSound mixes on its own clock; the port mixes when the game calls in (GetStatus, the input
 * polls) and, so that the output does not run dry while the game makes no such call for longer than
 * LATENCY_MS (loading, a slow console frame), from the scheduler's checks, by the run-token holder
 * like every other guest access. */
int dsound_gaplog;                      /* ms: log each pause of the mixing at least this long (NFS5_MIXGAP, consoles USER/mixgap) */
void dsound_tick(uint64_t now_us) {
    static uint64_t last;
    static int told;
    if (now_us - last < 10000u) return;
    if (!dsound_gaplog && getenv("NFS5_MIXGAP")) dsound_gaplog = atoi(getenv("NFS5_MIXGAP")) > 0 ? atoi(getenv("NFS5_MIXGAP")) : 150;
    if (last && dsound_gaplog && now_us - last >= (uint64_t)dsound_gaplog * 1000u && told < 40) {   /* debug aid: what held up the mixing */
        told++;
        rt_log("dsound: no mixing for %u ms", (unsigned)((now_us - last) / 1000u));
        rt_dump(NULL);
    }
    last = now_us;
    dsound_pump();
}

static void mix_push(uint32_t n) {              /* the next n (at most CHUNK) frames to the output */
    static int32_t mix[CHUNK * 2];
    static int16_t out[CHUNK * 2];
    uint32_t i;
    memset(mix, 0, n * 8u);
    for (i = 0; i < MAX_BUFS; i++)
        if (g_buf[i].used && g_buf[i].playing && !g_buf[i].primary) mix_buf(&g_buf[i], mix, n);
    for (i = 0; i < n * 2u; i++) out[i] = (int16_t)(mix[i] > 32767 ? 32767 : mix[i] < -32768 ? -32768 : mix[i]);
    rt_det_audio(out, n);
    if (g_null) g_null_pushed += n; else audio_push(out, n);
}

static void pump(void) {
    uint32_t queued, target, n;
    if (!g_open) return;
    target = g_rate * LATENCY_MS / 1000u;
    if (g_null) {
        uint32_t played = (uint32_t)((uint64_t)(plat_ticks_ms() - g_null_t0) * g_rate / 1000u);
        if (played > g_null_pushed) { g_null_t0 = plat_ticks_ms(); g_null_pushed = played = 0; }   /* fell behind */
        queued = g_null_pushed - played;
    } else queued = audio_queued();
    while (queued + 64u <= target) {
        n = target - queued > CHUNK ? CHUNK : target - queued;
        mix_push(n);
        queued += n;
    }
}
void dsound_pump(void) { lock(); pump(); unlock(); }

/* While guest code runs long without a scheduling point (decoding a frame of a film) or the game waits in a
 * host call (the display, the GPU), nobody above mixes, and after LATENCY_MS the output ran dry: the films
 * between the eras stuttered (#10). The game itself writes about 100 ms ahead of the play position, so the
 * host's audio thread (consoles) or a thread of its own (PC) goes on with that part when a quarter of the
 * queue is gone. It never passes what the game has written: silence is better than old sound. */
uint32_t dsound_fed;                    /* times it had to */
void dsound_feed(void) {
    uint32_t queued, target, n, i, any = 0;
    if (!g_open || g_null || x86_det || __sync_lock_test_and_set(&g_lock, 1)) return;
    if (g_open && !g_null) {
        target = g_rate * LATENCY_MS / 1000u;
        queued = audio_queued();
        n = queued < target - target / 4u ? target - queued : 0;
        for (i = 0; n && i < MAX_BUFS; i++) {
            Buf *b = &g_buf[i];
            uint32_t frames, left;
            if (!b->used || !b->playing || b->primary) continue;
            any = 1;
            if (!b->loop) continue;
            frames = b->size / (b->channels * b->bits / 8u);
            if (!b->written || !frames) { n = 0; break; }
            left = (b->wend + frames - b->pos % frames) % frames;       /* in its own rate: about */
            left = (uint32_t)((uint64_t)left * g_rate / (b->freq ? b->freq : 1u));
            if (left < n) n = left;
        }
        if (any && n >= 64u) {
            dsound_fed++;
            for (; n; n -= i) { i = n > CHUNK ? CHUNK : n; mix_push(i); }
        }
    }
    unlock();
}

#define API(name) static void s_##name(Cpu *c)
static Buf *buf_of(uint32_t this_) {
    uint32_t i = this_ ? LD32(this_ + 4) : 0;
    return i && i <= MAX_BUFS && g_buf[i - 1].used && g_buf[i - 1].guest == this_ ? &g_buf[i - 1] : NULL;
}
static uint32_t frame_bytes(const Buf *b) { return b->channels * b->bits / 8u; }
static void set_format(Buf *b, uint32_t wf) {
    b->channels = LD16(wf + 2); b->rate = b->freq = LD32(wf + 4); b->bits = LD16(wf + 14);
    if (b->channels < 1 || b->channels > 2) b->channels = 2;
    if (b->bits != 8) b->bits = 16;
}

/* ---- IDirectSoundBuffer -------------------------------------------------------------- */
API(b_QueryInterface) { API_TRACE("dsound: QueryInterface(%08x...) refused", LD32(ARG(1))); if (ARG(2)) ST32(ARG(2), 0); RET(3, E_NOINTERFACE_); }
API(b_AddRef) { Buf *b = buf_of(ARG(0)); RET(1, b ? (uint32_t)++b->refs : 0); }
API(b_Release) {
    Buf *b = buf_of(ARG(0));
    if (b && --b->refs <= 0) { b->used = 0; if (b->data) gfree(b->data); gfree(b->guest); RET(1, 0); }
    RET(1, b ? (uint32_t)b->refs : 0);
}
API(b_GetCaps) {
    Buf *b = buf_of(ARG(0));
    if (!b) RET(2, DSERR_INVALIDPARAM);
    ST32(ARG(1) + 4, b->flags | 8u); ST32(ARG(1) + 8, b->size); ST32(ARG(1) + 12, 0); ST32(ARG(1) + 16, 0);
    RET(2, DS_OK);
}
API(b_GetCurrentPosition) {
    Buf *b = buf_of(ARG(0));
    uint32_t fb, frames, w;
    if (!b) RET(3, DSERR_INVALIDPARAM);
    pump();
    fb = frame_bytes(b); frames = b->size / fb;
    if (!frames) frames = 1;
    w = b->playing ? (b->pos + b->rate / 100u) % frames : b->pos;       /* 10 ms ahead, as real cards had it */
    if (ARG(1)) ST32(ARG(1), b->pos % frames * fb);
    if (ARG(2)) ST32(ARG(2), w * fb);
    RET(3, DS_OK);
}
API(b_GetFormat) {
    Buf *b = buf_of(ARG(0));
    uint32_t p = ARG(1);
    if (!b) RET(4, DSERR_INVALIDPARAM);
    if (p && ARG(2) >= 18) {
        ST16(p, 1); ST16(p + 2, b->channels); ST32(p + 4, b->rate); ST32(p + 8, b->rate * frame_bytes(b));
        ST16(p + 12, frame_bytes(b)); ST16(p + 14, b->bits); ST16(p + 16, 0);
    }
    if (ARG(3)) ST32(ARG(3), 18);
    RET(4, DS_OK);
}
API(b_GetVolume) { Buf *b = buf_of(ARG(0)); if (b) ST32(ARG(1), (uint32_t)b->vol); RET(2, b ? DS_OK : DSERR_INVALIDPARAM); }
API(b_GetPan) { Buf *b = buf_of(ARG(0)); if (b) ST32(ARG(1), (uint32_t)b->pan); RET(2, b ? DS_OK : DSERR_INVALIDPARAM); }
API(b_GetFrequency) { Buf *b = buf_of(ARG(0)); if (b) ST32(ARG(1), b->freq); RET(2, b ? DS_OK : DSERR_INVALIDPARAM); }
API(b_GetStatus) { Buf *b = buf_of(ARG(0)); pump(); if (b) ST32(ARG(1), b->playing ? (b->loop ? 5u : 1u) : 0); RET(2, b ? DS_OK : DSERR_INVALIDPARAM); }
API(b_Initialize) { RET(3, DS_OK); }
API(b_Lock) {                                   /* this, offset, bytes, ptr1, len1, ptr2, len2, flags */
    Buf *b = buf_of(ARG(0));
    uint32_t off = ARG(1), n = ARG(2), flags = ARG(7), first;
    if (!b || !b->data) RET(8, DSERR_INVALIDPARAM);
    if (flags & 1) off = (b->pos + b->rate / 100u) * frame_bytes(b) % b->size;
    if (flags & 2) n = b->size;
    if (off >= b->size || n > b->size) RET(8, DSERR_INVALIDPARAM);
    first = n < b->size - off ? n : b->size - off;
    b->lock_end = (off + n) % b->size / frame_bytes(b);
    ST32(ARG(3), b->data + off); ST32(ARG(4), first);
    if (ARG(5)) ST32(ARG(5), n > first ? b->data : 0);
    if (ARG(6)) ST32(ARG(6), n - first);
    RET(8, DS_OK);
}
API(b_Play) {
    Buf *b = buf_of(ARG(0));
    if (!b) RET(4, DSERR_INVALIDPARAM);
    b->playing = 1; b->loop = ARG(3) & 1;
    RET(4, DS_OK);
}
API(b_SetCurrentPosition) { Buf *b = buf_of(ARG(0)); if (b) { b->pos = ARG(1) / frame_bytes(b); b->frac = 0; } RET(2, b ? DS_OK : DSERR_INVALIDPARAM); }
API(b_SetFormat) {
    Buf *b = buf_of(ARG(0));
    if (!b || !ARG(1)) RET(2, DSERR_INVALIDPARAM);
    set_format(b, ARG(1));
    rt_log("dsound: output %u Hz, %u bit, %u channels", b->rate, b->bits, b->channels);
    if (b->primary) device(b->rate);
    RET(2, DS_OK);
}
API(b_SetVolume) { Buf *b = buf_of(ARG(0)); if (b) { b->vol = (int32_t)ARG(1); gains(b); } RET(2, b ? DS_OK : DSERR_INVALIDPARAM); }
API(b_SetPan) { Buf *b = buf_of(ARG(0)); if (b) { b->pan = (int32_t)ARG(1); gains(b); } RET(2, b ? DS_OK : DSERR_INVALIDPARAM); }
API(b_SetFrequency) { Buf *b = buf_of(ARG(0)); if (b) b->freq = ARG(1) ? ARG(1) : b->rate; RET(2, b ? DS_OK : DSERR_INVALIDPARAM); }
API(b_Stop) { Buf *b = buf_of(ARG(0)); if (b) b->playing = 0; RET(1, b ? DS_OK : DSERR_INVALIDPARAM); }
API(b_Unlock) { Buf *b = buf_of(ARG(0)); if (b) { b->wend = b->lock_end; b->written = 1; } RET(5, DS_OK); }
API(b_Restore) { RET(1, DS_OK); }

/* ---- IDirectSound ------------------------------------------------------------------------ */
API(d_QueryInterface) { if (ARG(2)) ST32(ARG(2), 0); RET(3, E_NOINTERFACE_); }
API(d_AddRef) { RET(1, 2); }
API(d_Release) {                                /* its buffers go with it */
    uint32_t i;
    for (i = 0; i < MAX_BUFS; i++)
        if (g_buf[i].used) { g_buf[i].used = 0; if (g_buf[i].data) gfree(g_buf[i].data); gfree(g_buf[i].guest); }
    if (g_open && !g_null) audio_close();
    g_open = 0;
    RET(1, 0);
}
API(d_CreateSoundBuffer) {                      /* DSBUFFERDESC: dwSize, dwFlags, dwBufferBytes, dwReserved, lpwfxFormat */
    uint32_t d = ARG(1), out = ARG(2), flags = LD32(d + 4), i;
    Buf *b;
    if (flags & 0x10u) { API_TRACE("dsound: 3D buffer refused"); RET(4, DSERR_UNSUPPORTED); }
    for (i = 0; i < MAX_BUFS && g_buf[i].used; i++) {}
    if (i == MAX_BUFS) { rt_log("dsound: out of buffers"); RET(4, 0x8007000Eu); }
    b = &g_buf[i];
    memset(b, 0, sizeof *b);
    b->flags = flags; b->primary = flags & 1; b->refs = 1;
    b->channels = 2; b->bits = 16; b->rate = b->freq = 22050;
    b->size = LD32(d + 8);
    if (b->primary) b->size = 32768;
    else {
        if (!LD32(d + 16) || !b->size) RET(4, DSERR_INVALIDPARAM);
        set_format(b, LD32(d + 16));
    }
    if (!(b->data = galloc(b->size))) RET(4, 0x8007000Eu);
    gains(b);
    b->guest = galloc(16);
    ST32(b->guest, g_vt_buf); ST32(b->guest + 4, i + 1);
    b->used = 1;
    if (!b->primary) device(g_rate ? g_rate : b->rate);
    ST32(out, b->guest);
    API_TRACE("dsound: CreateSoundBuffer(flags %x, %u bytes, %u Hz, %u bit, %u ch) -> %08x", flags, b->size, b->rate, b->bits, b->channels, b->guest);
    RET(4, DS_OK);
}
API(d_GetCaps) {                                /* DSCAPS, 96 bytes: no hardware buffers */
    uint32_t p = ARG(1), n = LD32(p);
    memset(X86_PTR(p + 4), 0, n > 4 ? n - 4 : 0);
    ST32(p + 4, 0xF5Fu);                        /* primary and secondary: mono, stereo, 8 and 16 bit, any rate */
    ST32(p + 8, 100); ST32(p + 12, 200000); ST32(p + 16, 1);
    RET(2, DS_OK);
}
API(d_DuplicateSoundBuffer) { RET(3, DSERR_UNSUPPORTED); }
API(d_SetCooperativeLevel) { RET(3, DS_OK); }
API(d_Compact) { RET(1, DS_OK); }
API(d_GetSpeakerConfig) { ST32(ARG(1), 4); RET(2, DS_OK); }
API(d_SetSpeakerConfig) { RET(2, DS_OK); }
API(d_Initialize) { RET(2, DS_OK); }

/* the calls that touch what the feeder reads */
#define LOCKED(name) static void l_##name(Cpu *c) { lock(); s_##name(c); unlock(); }
LOCKED(b_Release) LOCKED(b_GetCurrentPosition) LOCKED(b_GetStatus) LOCKED(b_Lock)
LOCKED(b_Play) LOCKED(b_SetCurrentPosition) LOCKED(b_SetFormat) LOCKED(b_SetFrequency)
LOCKED(b_Stop) LOCKED(b_Unlock) LOCKED(d_Release) LOCKED(d_CreateSoundBuffer)

static uint32_t vtable(const X86Fn *f, const char *const *names, uint32_t n) {
    uint32_t v = galloc(4u * n), i;
    for (i = 0; i < n; i++) ST32(v + 4u * i, rt_host_fn(f[i], names[i]));
    return v;
}
API(DirectSoundCreate) {
    static const X86Fn ds[] = { s_d_QueryInterface, s_d_AddRef, l_d_Release, l_d_CreateSoundBuffer, s_d_GetCaps,
        s_d_DuplicateSoundBuffer, s_d_SetCooperativeLevel, s_d_Compact, s_d_GetSpeakerConfig, s_d_SetSpeakerConfig, s_d_Initialize };
    static const char *const dsn[] = { "DirectSound::QueryInterface", "DirectSound::AddRef", "DirectSound::Release",
        "DirectSound::CreateSoundBuffer", "DirectSound::GetCaps", "DirectSound::DuplicateSoundBuffer",
        "DirectSound::SetCooperativeLevel", "DirectSound::Compact", "DirectSound::GetSpeakerConfig",
        "DirectSound::SetSpeakerConfig", "DirectSound::Initialize" };
    static const X86Fn bf[] = { s_b_QueryInterface, s_b_AddRef, l_b_Release, s_b_GetCaps, l_b_GetCurrentPosition, s_b_GetFormat,
        s_b_GetVolume, s_b_GetPan, s_b_GetFrequency, l_b_GetStatus, s_b_Initialize, l_b_Lock, l_b_Play, l_b_SetCurrentPosition,
        l_b_SetFormat, s_b_SetVolume, s_b_SetPan, l_b_SetFrequency, l_b_Stop, l_b_Unlock, s_b_Restore };
    static const char *const bfn[] = { "SoundBuffer::QueryInterface", "SoundBuffer::AddRef", "SoundBuffer::Release",
        "SoundBuffer::GetCaps", "SoundBuffer::GetCurrentPosition", "SoundBuffer::GetFormat", "SoundBuffer::GetVolume",
        "SoundBuffer::GetPan", "SoundBuffer::GetFrequency", "SoundBuffer::GetStatus", "SoundBuffer::Initialize",
        "SoundBuffer::Lock", "SoundBuffer::Play", "SoundBuffer::SetCurrentPosition", "SoundBuffer::SetFormat",
        "SoundBuffer::SetVolume", "SoundBuffer::SetPan", "SoundBuffer::SetFrequency", "SoundBuffer::Stop",
        "SoundBuffer::Unlock", "SoundBuffer::Restore" };
    static uint32_t obj;
    if (!obj) {
        g_vt_ds = vtable(ds, dsn, 11); g_vt_buf = vtable(bf, bfn, 21);
        obj = galloc(8); ST32(obj, g_vt_ds);
    }
    API_TRACE("DirectSoundCreate");
    ST32(ARG(1), obj);
    RET(3, DS_OK);
}
API(DirectSoundCaptureCreate) { if (ARG(1)) ST32(ARG(1), 0); RET(3, DSERR_NODRIVER); }

const HleEntry hle_dsound[] = {
    {"DSOUND", "ord1", s_DirectSoundCreate}, {"DSOUND", "ord6", s_DirectSoundCaptureCreate}, {NULL, NULL, NULL}
};
