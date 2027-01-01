/* Native versions of, and wrappers around, a few of the game's functions (tools/lifter/emit.py, NATIVE).
 * Each returns 1 when it has done the call, 0 to let the translated function run.
 *
 * The HUD's size. The game draws the HUD's pictures pixel for pixel, made for screens of 480 to 768
 * lines; on a 4K screen they were specks in the corners. The HUD takes the screen's size from two
 * variables, for its layout and for the 2D camera it draws with, so while it sets up and draws they hold
 * a smaller screen of the same shape: the camera then enlarges everything to the real one. Views into the
 * world set up in between (the mirror's, the map's) need the real size, and text, which is placed by the
 * camera but drawn at its own scale, is enlarged here. */
#include <math.h>
#include <stdlib.h>
#include "nfs5_lifted.h"
#include "rt.h"

#define SCREEN_W 0x619784u
#define SCREEN_H 0x619788u

static uint32_t hud_real_w, hud_real_h;     /* the real size while the HUD's is in place, else 0 */

static int hud_lines(void) {                /* the HUD's screen height; port.txt hud_size = 50..200 percent */
    static int lines;
    if (!lines) {
        int pct = rt_cfg_int("hud_size", 100);
        lines = 60000 / (pct < 50 ? 50 : pct > 200 ? 200 : pct);
    }
    return lines;
}

/* The race's pointer and its dialogs' buttons (the pause menu) are the HUD's: their places count on its
 * screen, so a pointer position on the real one is made smaller by this. */
float hud_pointer_scale(void) {
    uint32_t h = hud_real_h ? hud_real_h : LD32(SCREEN_H);
    return h > (uint32_t)hud_lines() ? (float)hud_lines() / (float)h : 1.0f;
}

static uint32_t hud_width(uint32_t w, uint32_t h, int lines) { return (uint32_t)lround((double)w * lines / h); }

/* The HUD's settings are kept for each screen size (savedata/<player>1.hud and 2.hud). The race asks for
 * them while the HUD's size is in place, the options' display page with the race's real size: what was
 * changed there went into an entry the race never read (#13). 0x41E170 takes the size, at ESP + 12. */
void rt_hud_size(unsigned int esp) {
    uint32_t w = LD32(esp + 12), h = LD32(esp + 16);
    int lines = hud_lines();
    if (h <= (uint32_t)lines) return;
    ST32(esp + 12, hud_width(w, h, lines)); ST32(esp + 16, (uint32_t)lines);
}

static void hud_call(Cpu *c, void (*f)(Cpu *)) {
    int lines = hud_lines();
    uint32_t w = LD32(SCREEN_W), h = LD32(SCREEN_H);
    if (hud_real_w || h <= (uint32_t)lines) { f(c); return; }
    hud_real_w = w; hud_real_h = h;
    ST32(SCREEN_W, hud_width(w, h, lines)); ST32(SCREEN_H, (uint32_t)lines);
    f(c);
    ST32(SCREEN_W, hud_real_w); ST32(SCREEN_H, hud_real_h);
    hud_real_w = hud_real_h = 0;
}

static void real_call(Cpu *c, void (*f)(Cpu *)) {
    uint32_t w = LD32(SCREEN_W), h = LD32(SCREEN_H);
    if (!hud_real_w) { f(c); return; }
    ST32(SCREEN_W, hud_real_w); ST32(SCREEN_H, hud_real_h);
    f(c);
    ST32(SCREEN_W, w); ST32(SCREEN_H, h);
}

int native_00424460(Cpu *c) { hud_call(c, nfs5_00424460_lifted); return 1; }    /* HUD: set up */
int native_00425950(Cpu *c) { hud_call(c, nfs5_00425950_lifted); return 1; }    /* HUD: gauges, map, lists */
int native_00425810(Cpu *c) { hud_call(c, nfs5_00425810_lifted); return 1; }    /* HUD: messages */
int native_00466f30(Cpu *c) { real_call(c, nfs5_00466f30_lifted); return 1; }   /* a 3D view's viewport */
int native_00466eb0(Cpu *c) { real_call(c, nfs5_00466eb0_lifted); return 1; }
int native_004672f0(Cpu *c) { real_call(c, nfs5_004672f0_lifted); return 1; }   /* a new view */

int native_00536a60(Cpu *c) {               /* draw a text (ECX: the text; +4 its font, scales at +0xB4, +0xB8) */
    uint32_t font = LD32(ECX + 4), sx, sy;
    float k;
    if (!hud_real_w || !font) return 0;
    k = (float)hud_real_h / (float)LD32(SCREEN_H);
    sx = LD32(font + 0xB4); sy = LD32(font + 0xB8);
    STF32(font + 0xB4, LDF32(font + 0xB4) * k); STF32(font + 0xB8, LDF32(font + 0xB8) * k);
    nfs5_00536a60_lifted(c);
    ST32(font + 0xB4, sx); ST32(font + 0xB8, sy);
    return 1;
}

/* ---- the pad in the game's controls ---------------------------------------------------------------- */
/* 0x412E70 reads both players' controls from the binding table (0x5E9668: 80 slots a player, then 48
 * race functions), each binding through its device's reader. For the actions the pad has a default for
 * (dinput_action), the binding is swapped for a marker while it runs; the keyboard's reader then gives
 * the larger of the real binding's value and the pad's. A binding to the joystick in the game's menu
 * keeps its action, and the pad input it uses, for itself. */
#define BINDINGS 0x5E9668u
#define MARK 0x4000u
uint32_t dinput_action_src(int slot);
int dinput_action(int pad, int slot);
void rt_input_tick(void);
uint32_t dinput_joy_sources(uint32_t binding, int pad);
static uint32_t g_saved[208];
static uint8_t g_mark_pad[208];

static int is_joy(uint32_t b) { uint32_t d = b & 0xFF; return d == 1 || d == 2 || d == 5; }

int native_00412e70(Cpu *c) {
    int p, s, n = 0, list[64];
    for (p = 0; p < 2; p++) {
        uint32_t taken = 0;
        int lo = 80 * p, hi = p ? 160 : 208;
        for (s = lo; s < hi; s++) if (s < lo + 80 || s >= 160) taken |= dinput_joy_sources(LD32(BINDINGS + 4u * (uint32_t)s), p);
        for (s = lo; s < hi; s++) {
            int rel = s < 160 ? s - lo : s, k;
            uint32_t b, src = dinput_action_src(rel);
            if (s >= lo + 80 && s < 160) continue;
            if (!src || (src & taken) || is_joy(b = LD32(BINDINGS + 4u * (uint32_t)s)) || n == 64) continue;
            if (b && rel < 80) {                /* a long press bound to the same key: leave it as it is */
                for (k = 8; k < 26 && LD32(BINDINGS + 4u * (uint32_t)(lo + k)) != b; k++) ;
                if (k < 26) continue;
            }
            g_saved[s] = b; g_mark_pad[s] = (uint8_t)p;
            ST32(BINDINGS + 4u * (uint32_t)s, (MARK | (uint32_t)s) << 8 | 3u);
            list[n++] = s;
        }
    }
    nfs5_00412e70_lifted(c);
    while (n--) ST32(BINDINGS + 4u * (uint32_t)list[n], g_saved[list[n]]);
#if !defined(__PPU__) && !defined(__vita__)
    rt_input_tick();                        /* dinput.c: an H-shifter, rev lights */
#endif
    return 1;
}

int native_00411c20(Cpu *c) {               /* the keyboard's reader: key code (with modifiers) -> 0..255 */
    uint32_t code = LD32(ESP + 4), s, b;
    int pad, rel, v;
    if ((code & ~0x3FFFu) != MARK || (s = code & 0x3FFF) >= 208) return 0;
    b = g_saved[s]; pad = g_mark_pad[s]; rel = s < 160 ? (int)s - 80 * pad : (int)s;
    ST32(ESP + 4, (uint32_t)((int32_t)b >> 8));
    if ((b & 0xFF) == 4) nfs5_00411c80(c); else nfs5_00411c20_lifted(c);
    ST32(ESP + 4, code);
    if (!b) EAX = 0;
    v = dinput_action(pad, rel);
    if ((int)EAX < v) EAX = (uint32_t)v;
    return 1;
}

#ifdef __ALTIVEC__
#include "mixvec.h"
#define MV(a) (x86_mem + (uint32_t)(a))
#endif
/* ---- the sound mixer's resampler ----------------------------------------------------------------- */
/* 0x59CC60 (cdecl): resample one voice into float output with a Catmull-Rom curve, stepping a 16.16
 * position. Arguments: count, the source samples (floats), the output, the sample index (in/out), its
 * fraction (in/out, kept in the high half between calls), the step's whole part, its fraction (high
 * half). A third of the PS3's time in a race went here and below it, in x87 code that translates
 * poorly; this is the same arithmetic, in the same order, in doubles as the x87 had them (checked against
 * the translated function on every call of a race, on PC and PS3). */
int native_0059cc60(Cpu *c) {
    int32_t n = (int32_t)LD32(ESP + 4);
    uint32_t src = LD32(ESP + 8), dst = LD32(ESP + 12), pidx = LD32(ESP + 16), pfrac = LD32(ESP + 20);
    uint32_t step = LD32(ESP + 24) << 16 | LD32(ESP + 28) >> 16, frac = LD32(pfrac) >> 16, idx = LD32(pidx);
    const double k = (double)0.000015258f;  /* the game's 1/65536, as it stores it */
#ifdef __ALTIVEC__
    int vec = !(((uintptr_t)MV(src) | (uintptr_t)MV(dst)) & 3);
#endif
    for (; n > 0; n--) {
        uint32_t a = src + idx * 4u;
#ifdef __ALTIVEC__
        if (vec && n >= 4 && !((uintptr_t)MV(dst) & 15)) {      /* four at a time (mixvec.h), in single precision */
            int m = n & ~3;
            mv_resample(MV(dst), MV(src), &idx, &frac, step, m);
            ST32(pidx, idx);
            dst += 4u * (uint32_t)m; n -= m - 1;                /* the loop takes one off */
            continue;
        }
#endif
        double t = (double)frac * k, t2 = t * t;
        double sm = LDF32(a - 4), s0 = LDF32(a), s1 = LDF32(a + 4), s2 = LDF32(a + 8);
        double v = ((s0 - s1) * 3.0 - sm + s2) * 0.5 * (t2 * t);
        v += ((s1 + s1 + sm) - (s0 * 5.0 + s2) * 0.5) * t2;
        v += (s1 - sm) * 0.5 * t;
        v += s0;
        frac += step;
        idx += frac >> 16;
        frac &= 0xFFFF;
        ST32(pidx, idx);
        STF32(dst, (float)v);
        dst += 4;
    }
    ST32(pfrac, frac << 16);
    EAX = frac << 16; ECX = src; EDX = frac;
    ESP += 4;                               /* its ret: a native that does not call the translated function pops the return address itself */
    return 1;
}

/* 0x59A5A0 (cdecl, one argument, every register kept): decode EA ADPCM. The state: +0 bytes of output
 * still to make (28 samples a block, 0x1C taken off each), +4/+8 the last two samples (float bits), +0xC
 * the input (15-byte blocks: a byte of filter (high nibble) and shift (low), then 28 nibbles, high
 * first), +0x10 the output (floats, the two samples before it hold the history). The filter's two
 * coefficients come from 0x5E3B28/0x5E3B38, each nibble's value at its shift from the table at 0x6B04C0
 * (16 a shift). The same arithmetic in the same order as the x87 code, each sample rounded to float as
 * it is stored. */
extern uint32_t g_arena_size;
static int mix_natives(int bit) {          /* port.txt native_mix: 1 the decoder, 2 the mix (0: both translated, to compare) */
    static int on = -1;
    if (on < 0) on = rt_cfg_int("native_mix", 3);
    return on & bit;
}
int native_0059a5a0(Cpu *c) {
    if (!mix_natives(1)) return 0;
    uint32_t st = LD32(ESP + 4), out = LD32(st + 0x10), in = LD32(st + 0xC), last;
    int ran = 0;
    ST32(out - 4, LD32(st + 4));
    ST32(out - 8, LD32(st + 8));
    while ((int32_t)LD32(st) > 0) {
        uint32_t h = LD8(in), f = h >> 4, tab = 0x6B04C0u + ((h & 0xF) << 6), i;
        double a = LDF32(0x5E3B28u + 4 * f), b = LDF32(0x5E3B38u + 4 * f);
        ST32(st, LD32(st) - 0x1C);
#ifdef __PPU__
        {   /* the same, with every value through memory once, far from its use: a float written and
             * read back at once, or byte-swapped on its own, stalls the PPU each time */
            union { uint32_t u[28]; float f[28]; } q, o;
            double p1, p2;
            union { uint32_t u; float f; } h1, h2;
            h1.u = LD32(out - 4); h2.u = LD32(out - 8);
            for (i = 0; i < 14; i++) {
                uint32_t by = LD8(in + 1 + i);
                q.u[2 * i] = LD32(tab + 4 * (by >> 4)); q.u[2 * i + 1] = LD32(tab + 4 * (by & 0xF));
            }
            __asm__ volatile("" : "+m"(q), "+m"(h1), "+m"(h2));
            p1 = h1.f; p2 = h2.f;
            for (i = 0; i < 28; i++) {
                float s = (float)(p1 * a + q.f[i] + p2 * b);
                o.f[i] = s; p2 = p1; p1 = s;
            }
            __asm__ volatile("" : "+m"(o));
            for (i = 0; i < 28; i++) ST32(out + 4 * i, o.u[i]);
        }
#else
        for (i = 0; i < 14; i++) {
            uint32_t by = LD8(in + 1 + i), o = out + 8 * i;
            double p1 = LDF32(o - 4), p2 = LDF32(o - 8), s;
            STF32(o, (float)(p1 * a + LDF32(tab + 4 * (by >> 4)) + p2 * b));
            s = LDF32(o);
            STF32(o + 4, (float)(s * a + LDF32(tab + 4 * (by & 0xF)) + p1 * b));
        }
#endif
        in += 15; out += 0x70; ran = 1;
    }
    /* With nothing to do, the code reads the history back at out + 8 * (the caller's ECX): mostly some
     * pointer, far outside the game's memory, which stops the PS3's audio thread for good (the
     * translated code never met that case; with this one's timing it came at a race's start). Read
     * there only inside the game's memory; otherwise the history stays as it was. */
    last = ran ? out : out + 8 * ECX;
    if (ran || (last >= 8 && last <= g_arena_size)) {
        ST32(st + 4, LD32(last - 4));
        ST32(st + 8, LD32(last - 8));
    }
    ST32(st + 0x10, out);                   /* the input pointer is not written back */
    ESP += 4;
    return 1;
}

/* 0x59BA70 (cdecl; ECX, ESI, EDI kept): mix one voice in, dst[i] += src[i] * gain, for count samples,
 * from the end: one at a time down to a multiple of four, then four at a time (with count 0 that is the
 * four before the start, as the code does). */
int native_0059ba70(Cpu *c) {
    if (!mix_natives(2)) return 0;
    int32_t n = (int32_t)LD32(ESP + 4);
    double g = LDF32(ESP + 8);
    uint32_t src = LD32(ESP + 12), dst = LD32(ESP + 16);
#ifdef __ALTIVEC__
    if (n >= 8 && !(((uintptr_t)MV(src) | (uintptr_t)MV(dst) | (uintptr_t)MV(ESP)) & 3) &&
        (dst + 4u * (uint32_t)n <= src || src + 4u * (uint32_t)n <= dst)) {
        int i = 0, m;                       /* apart, so the order does not matter: from the start, four at a time */
        mv_f gain = (mv_f)vec_splat((__vector float)mv_ld(MV(ESP + 8)), 0);
        for (; (uintptr_t)MV(dst + 4u * (uint32_t)i) & 15; i++)
            STF32(dst + 4u * (uint32_t)i, (float)(LDF32(src + 4u * (uint32_t)i) * g + LDF32(dst + 4u * (uint32_t)i)));
        m = (n - i) & ~3;
        mv_mix(MV(dst + 4u * (uint32_t)i), MV(src + 4u * (uint32_t)i), gain, m);
        for (i += m; i < n; i++)
            STF32(dst + 4u * (uint32_t)i, (float)(LDF32(src + 4u * (uint32_t)i) * g + LDF32(dst + 4u * (uint32_t)i)));
        ESP += 4;
        return 1;
    }
#endif
    while (n & 3) {
        uint32_t k = 4u * (uint32_t)(n - 1);
        STF32(dst + k, (float)(LDF32(src + k) * g + LDF32(dst + k)));
        if (--n == 0) { ESP += 4; return 1; }
    }
    do {
        int j;
        float v[4];
        for (j = 0; j < 4; j++) {
            uint32_t k = 4u * (uint32_t)(n - 4 + j);
            v[j] = (float)(LDF32(src + k) * g + LDF32(dst + k));
        }
        for (j = 0; j < 4; j++) STF32(dst + 4u * (uint32_t)(n - 4 + j), v[j]);
        n -= 4;
    } while (n > 0);
    ESP += 4;
    return 1;
}

/* 0x598940: mix every playing voice into the next block. With rt_par_sound (PS3: port.txt parsound, on; Vita: USER/parsound, off;
 * NFS5_PAR_SOUND=1) the run token goes to another thread meanwhile, so the mixing runs beside the
 * game thread (sched.c rt_par_begin; never in deterministic mode).
 * The sound thread mixes inside the game's sound lock (0x6B1800), and the mixer reaches the game's
 * file streaming, which has a lock of its own; the game thread takes the two the other way round
 * while loading, and the first version deadlocked there. So the scheduler learns the locks the mixer
 * takes while it still runs under the token, and a region starts only with all of them in hand
 * (rt_mix_lock): the mixer then never waits for a lock inside it. When another thread holds one, or
 * none is known yet, the block is mixed under the token as before. */
int rt_no_mix;                          /* USER/nomix (measurement only): what the frame costs without any mixing; the sound is wrong */
int native_00598940(Cpu *c) {
    int par;
    if (rt_no_mix) { ESP += 4; return 1; }
    if (!rt_par_sound) return 0;
    par = rt_mix_lock(c);
    if (par) rt_par_begin(c);
    nfs5_00598940_lifted(c);
    if (par) rt_par_end(c);
    rt_mix_unlock(c);
    return 1;
}

/* Cross-play: network races always use the "positional" data exchange. The game's other mode,
 * "input exchange" (COMM_MODE 0, its default), runs every machine in step with the host: a console
 * (the Vita about 50 ms a frame, the PS3 about 40) falls behind in the first seconds and the game
 * drops it from the race. Positional (COMM_MODE 1) sends each car's position instead, and a slower
 * machine races to the end. The setting is the front end's COMM_MODE (0x657408, in the table of
 * named settings at 0x5D1E48); 0x6573E8 is 3 in a network race (0 in single-player races,
 * which keep their own value). Every machine running the port sets it, whatever the host's lobby
 * chose, so they all agree. Called from the scheduler's checks (the run-token holder). */
void rt_game_tick(void) {
    static int told;
    if (LD32(0x6573E8u) == 3u && LD32(0x657408u) != 1u) {
        if (!told) { told = 1; rt_log("net: network race in input-exchange mode: switched to positional, so consoles can race PCs"); }
        ST32(0x657408u, 1u);
    }
}
