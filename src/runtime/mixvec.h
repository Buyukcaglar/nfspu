/* The sound mixer's inner loops for a vector unit (native.c uses them on the PPU; tools/tests/mixvec_test.c
 * checks them against the scalar ones). Samples are little-endian floats in guest memory. On the PPU a
 * scalar float reaches or leaves a float register byte-swapped only through memory, and each such round
 * trip stalls the thread (load-hit-store); the vector unit swaps while it loads and stores.
 * Pointers are host addresses, a multiple of 4. */
#ifndef MIXVEC_H
#define MIXVEC_H
#include <stdint.h>
#include <string.h>
typedef float mv_f __attribute__((vector_size(16)));
typedef uint32_t mv_u __attribute__((vector_size(16)));
#ifdef __ALTIVEC__
#include <altivec.h>
#undef vector
#undef pixel
#undef bool
static const __vector unsigned char mv_swap = {3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12};
static inline mv_f mv_ld(const uint8_t *p) {        /* four floats from any address */
    __vector unsigned char s = vec_lvsl(0, p);
    s = vec_perm(s, s, mv_swap);
    return (mv_f)vec_perm(vec_ld(0, p), vec_ld(15, p), s);
}
static inline void mv_st(uint8_t *p, mv_f v) {      /* p a multiple of 16 */
    __vector unsigned char b = (__vector unsigned char)v;
    vec_st(vec_perm(b, b, mv_swap), 0, p);
}
#define mv_madd(a, b, c) ((mv_f)vec_madd((__vector float)(a), (__vector float)(b), (__vector float)(c)))
#define mv_ctf(u) ((mv_f)vec_ctf((__vector unsigned int)(u), 0))
#define mv_hi(a, b) ((mv_f)vec_mergeh((__vector float)(a), (__vector float)(b)))
#define mv_lo(a, b) ((mv_f)vec_mergel((__vector float)(a), (__vector float)(b)))
/* the driver's triangles (thrash.c) */
static const __vector unsigned char mv_yx_p = {4, 5, 6, 7, 0, 1, 2, 3, 12, 13, 14, 15, 8, 9, 10, 11};
#define mv_yx(a) ((mv_f)vec_perm((__vector unsigned char)(a), (__vector unsigned char)(a), mv_yx_p))    /* neighbours swapped */
#define mv_put(p, v) vec_st((__vector unsigned char)(v), 0, (unsigned char *)(p))                        /* host order, p a multiple of 16 */
/* written out: GCC 13 makes vec_splat a store, a load, a store and a load (two load-hit-stores) */
static inline __vector float mv_first(__vector float a) { __vector float r; __asm__("vspltw %0,%1,0" : "=v"(r) : "v"(a)); return r; }
#define mv_first_ge(a, k) vec_all_ge(mv_first((__vector float)(a)), (__vector float)(k))                /* a[0] >= k (all of k alike) */
#define mv_first_gt(a, k) vec_all_gt(mv_first((__vector float)(a)), (__vector float)(k))
#else
#define mv_yx(a) __builtin_shuffle(a, (mv_u){1, 0, 3, 2})
#define mv_put(p, v) do { mv_f v_ = (v); memcpy(p, &v_, 16); } while (0)
#define mv_first_ge(a, k) ((a)[0] >= (k)[0])
#define mv_first_gt(a, k) ((a)[0] > (k)[0])
static inline mv_f mv_ld(const uint8_t *p) { mv_f v; memcpy(&v, p, 16); return v; }
static inline void mv_st(uint8_t *p, mv_f v) { memcpy(p, &v, 16); }
static inline mv_f mv_ctf(mv_u u) { mv_f r; int i; for (i = 0; i < 4; i++) r[i] = (float)u[i]; return r; }
#define mv_madd(a, b, c) ((a) * (b) + (c))
#define mv_hi(a, b) __builtin_shuffle(a, b, (mv_u){0, 4, 1, 5})
#define mv_lo(a, b) __builtin_shuffle(a, b, (mv_u){2, 6, 3, 7})
#endif
#define MV_ALL(x) ((mv_f){x, x, x, x})

/* dst[i] += src[i] * gain for n samples, n a multiple of 4, dst a multiple of 16; gain: four copies */
static inline void mv_mix(uint8_t *dst, const uint8_t *src, mv_f gain, int n) {
    for (; n >= 16; n -= 16, dst += 64, src += 64) {
        mv_f a = mv_ld(src), b = mv_ld(src + 16), c = mv_ld(src + 32), d = mv_ld(src + 48);
        a = mv_madd(a, gain, mv_ld(dst)); b = mv_madd(b, gain, mv_ld(dst + 16));
        c = mv_madd(c, gain, mv_ld(dst + 32)); d = mv_madd(d, gain, mv_ld(dst + 48));
        mv_st(dst, a); mv_st(dst + 16, b); mv_st(dst + 32, c); mv_st(dst + 48, d);
    }
    for (; n > 0; n -= 4, dst += 16, src += 16) mv_st(dst, mv_madd(mv_ld(src), gain, mv_ld(dst)));
}

/* n Catmull-Rom samples (a multiple of 4) to dst (a multiple of 16), from src at *idx + *frac / 65536 on */
static inline void mv_resample(uint8_t *dst, const uint8_t *src, uint32_t *idx, uint32_t *frac, uint32_t step, int n) {
    uint32_t i = *idx, f = *frac;
    uint32_t s2 = step + step, s4 = s2 + s2;
    mv_u vf = {f, f + step, f + s2, f + s2 + step}, vs = {s4, s4, s4, s4};
    const mv_u low = {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
    const mv_f half = MV_ALL(0.5f), three = MV_ALL(3.0f), five = MV_ALL(5.0f), zero = MV_ALL(-0.0f);
    const mv_f k = MV_ALL(0.000015258f);            /* the game's 1/65536, as it stores it */
    for (; n > 0; n -= 4, dst += 16) {
        mv_f a, b, c, d, ac, bd, ac2, bd2, sm, s0, s1, sp, t, c3, c2, c1;
#define MV_TAP(v) v = mv_ld(src + (intptr_t)(int32_t)(i * 4u) - 4); f += step; i += f >> 16; f &= 0xFFFF
        MV_TAP(a); MV_TAP(b); MV_TAP(c); MV_TAP(d);
#undef MV_TAP
        ac = mv_hi(a, c); bd = mv_hi(b, d); ac2 = mv_lo(a, c); bd2 = mv_lo(b, d);
        sm = mv_hi(ac, bd); s0 = mv_lo(ac, bd); s1 = mv_hi(ac2, bd2); sp = mv_lo(ac2, bd2);
        t = mv_madd(mv_ctf(vf & low), k, zero);
        vf += vs;
        c3 = mv_madd(mv_madd(s0 - s1, three, sp - sm), half, zero);
        c2 = (s1 + s1 + sm) - mv_madd(mv_madd(s0, five, sp), half, zero);
        c1 = mv_madd(s1 - sm, half, zero);
        mv_st(dst, mv_madd(mv_madd(mv_madd(c3, t, c2), t, c1), t, s0));
    }
    *idx = i; *frac = f;
}
#endif
