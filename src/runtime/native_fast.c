/* Routines of the game a race calls most, written by hand for the consoles: the same results, bit for bit
 * (tools/tests/native_fast_check.py compares memory and registers with the translated code). What they
 * save is mostly the PPU's load-hit-store stalls: a float is byte-swapped in an integer register and gets
 * there only through memory, so values go through it in groups, all stores before the first load.
 * A native returns 1 with the return address popped, or 0 to have the translated routine run. */
#include <string.h>
#include "x86.h"

typedef union { uint32_t u; float f; } W;
#if defined(__GNUC__)
#define THROUGH_MEM(a) __asm__ volatile("" : "+m"(a))   /* the compiler may not pair the group's stores and loads */
#else
#define THROUGH_MEM(a) ((void)0)
#endif

#if defined(HOTSTAT) && defined(__PPU__)
uint64_t x86_hs[HS_N][3];
#endif
static int apart(uint32_t a, uint32_t an, uint32_t b, uint32_t bn) { return a + an <= b || b + bn <= a; }

/* 0x5B0730 (flags, count, source, destination): the points through the matrix at [0x5DEA58], 1/z after
 * them, and each one's clip flags to the list at [0x69E0D0]. The routine that stores a point comes from
 * the table at 0x5DFB80; only the usual one, 0x5B05C0, is written out here. */
int native_005b0730(Cpu *c) {
    HOT(HS_TRANSFORM, LD32(ESP + 8));
    uint32_t flags = LD32(ESP + 4), n = LD32(ESP + 8), src = LD32(ESP + 12), dst = LD32(ESP + 16);
    uint32_t out = LD32(0x5DFB80u + 4u * (flags >> 8 & 3)), clip = LD32(0x69E0D0u), mp = LD32(0x5DEA58u);
    uint32_t ss = LD32(0x5DEA64u), ds = LD32(0x5DEA68u), cs = LD32(0x5DEA6Cu);
    uint32_t znear = LD32(0x5DEA70u), zfar = LD32(0x5DEA74u), last = clip, i, j, k;
    const int four = !(flags & 2);              /* the fourth coordinate is read, else it is 1 */
    const uint32_t words = four ? 4 : 3;
    W m[13], v[8][4], o[8][4];
    double m0, m1, m2, m4, m5, m6, m8, m9, m10, m12, m13, m14, one;
    if (out != 0x5B05C0u || n - 1u >= 0x10000u || ss - 12u > 0x1000u || ds - 16u > 0x1000u || cs - 4u > 0x1000u) return 0;
    if (!(apart(src, n * ss + 16, dst, n * ds) || (src == dst && ss == ds)) || !apart(src, n * ss + 16, clip, n * cs) ||
        !apart(dst, n * ds, clip, n * cs) || !apart(mp, 64, dst, n * ds) || !apart(mp, 64, clip, n * cs) ||
        !apart(0x5DEA50u, 0x1300u, dst, n * ds) || !apart(0x5DEA50u, 0x1300u, clip, n * cs) || !apart(0x5DFC9Cu, 12, src, n * ss + 16) ||
        !apart(ESP - 64, 96, dst, n * ds) || !apart(ESP - 64, 96, clip, n * cs) || !apart(ESP - 64, 96, src, n * ss + 16) ||
        !apart(0x69E0D0u, 4, dst, n * ds) || !apart(0x69E0D0u, 4, clip, n * cs)) return 0;
    for (k = 0; k < 12; k++) m[k].u = LD32(mp + 16u * (k >> 2) + 4u * (k & 3));
    m[12].u = LD32(0x5DFC90u);
    THROUGH_MEM(m);
    m0 = m[0].f; m1 = m[1].f; m2 = m[2].f; m4 = m[4].f; m5 = m[5].f; m6 = m[6].f;
    m8 = m[8].f; m9 = m[9].f; m10 = m[10].f; one = m[12].f;
    /* row 3 */
    m[0].u = LD32(mp + 48); m[1].u = LD32(mp + 52); m[2].u = LD32(mp + 56);
    THROUGH_MEM(m);
    m12 = m[0].f; m13 = m[1].f; m14 = m[2].f;
    ST32(0x5DFC94u, out);
    ST16(0x5DFCA8u, c->fcw);
    ST16(0x5DFCAAu, (uint16_t)((c->fcw & 0xFCFFu) | 0x3Fu));
    for (i = n; i; i -= j) {
        const uint32_t g = i < 8 ? i : 8;
        for (j = 0; j < g; j++) for (k = 0; k < words; k++) v[j][k].u = LD32(src + j * ss + 4 * k);
        THROUGH_MEM(v);
        for (j = 0; j < g; j++) {
            const double x = v[j][0].f, y = v[j][1].f, z = v[j][2].f;
            double a = x * m0 + y * m4, b = x * m1 + y * m5, d = x * m2 + y * m6;
            a += z * m8; b += z * m9; d += z * m10;
            if (four) { const double w = v[j][3].f; a += w * m12; b += w * m13; d += w * m14; }
            else { a += m12; b += m13; d += m14; }
            o[j][0].f = (float)a; o[j][1].f = (float)b; o[j][2].f = (float)d; o[j][3].f = (float)(one / d);
        }
        THROUGH_MEM(o);
        for (j = 0; j < g; j++) {
            const uint32_t x = o[j][0].u, y = o[j][1].u, z = o[j][2].u, az = z & 0x7FFFFFFFu, p = dst + j * ds;
            uint32_t f = (x >> 29 & 4) | (y >> 30 & 2) | z >> 31;
            f |= ((az - (x & 0x7FFFFFFFu)) >> 27 & 0x10) | ((az - (y & 0x7FFFFFFFu)) & 0x80000000u) >> 28;
            f = LD32(0x5DFB90u + 4u * f) | ((zfar - z) & ~z & 0x80000000u) >> 30 | ((z - znear) | z) >> 31;
            ST32(p, x); ST32(p + 4, y); ST32(p + 8, z); ST32(p + 12, o[j][3].u);
            last = clip + j * cs;
            ST32(last, f);
        }
        src += g * ss; dst += g * ds; clip += g * cs;
    }
    j = (n - 1) & 7;
    ST32(0x5DFC9Cu, o[j][0].u); ST32(0x5DFCA0u, o[j][1].u); ST32(0x5DFCA4u, o[j][2].u);
    ST32(0x5DFC98u, clip);
    ST32(ESP + 8, 0); ST32(ESP + 12, src); ST32(ESP + 16, dst);     /* its arguments, as it leaves them */
    EAX = src; ECX = last; EDX = 0;
    ESP += 4;
    return 1;
}

/* 0x5398B0 (a, b, out): the 4x4 product a b. The game adds each element's four products in an order of
 * its own, kept here (the sums are rounded). Left to the translated routine where out overlaps a or b. */
int native_005398b0(Cpu *c) {
    HOT(HS_MAT, 1);
    const uint32_t a = LD32(ESP + 4), b = LD32(ESP + 8), out = LD32(ESP + 12);
    W va[16], vb[16], r[16];
    uint32_t i;
    if (!apart(a, 64, out, 64) || !apart(b, 64, out, 64) || !apart(ESP - 64, 96, out, 64)) return 0;
    for (i = 0; i < 16; i++) va[i].u = LD32(a + 4 * i);
    for (i = 0; i < 16; i++) vb[i].u = LD32(b + 4 * i);
    THROUGH_MEM(va); THROUGH_MEM(vb);
#define P(k, n) ((double)va[4 * i + (k)].f * (double)vb[4 * (k) + (n)].f)
    i = 0;
    r[0].f = (float)(P(0, 0) + P(2, 0) + P(1, 0) + P(3, 0));
    r[1].f = (float)(P(2, 1) + P(0, 1) + P(1, 1) + P(3, 1));
    r[2].f = (float)(P(0, 2) + P(2, 2) + P(1, 2) + P(3, 2));
    r[3].f = (float)(P(3, 3) + P(1, 3) + P(0, 3) + P(2, 3));
    for (i = 1; i < 4; i++) {
        r[4 * i].f = (float)(P(1, 0) + P(3, 0) + P(2, 0) + P(0, 0));
        r[4 * i + 1].f = (float)(P(1, 1) + P(0, 1) + P(3, 1) + P(2, 1));
        r[4 * i + 2].f = (float)(P(1, 2) + P(3, 2) + P(2, 2) + P(0, 2));
        r[4 * i + 3].f = (float)(P(0, 3) + P(3, 3) + P(2, 3) + P(1, 3));
    }
#undef P
    THROUGH_MEM(r);
    for (i = 0; i < 16; i++) ST32(out + 4 * i, r[i].u);
    EAX = b; ECX = a; EDX = out;
    ESP += 4;
    return 1;
}

/* 0x53D920 (table, key): the 11-byte record whose first 16 bits are key, sorted, or 0: first where it would
 * be with no gaps from key 0x20 on, then by halving (0x53D970). */
int native_0053d920(Cpu *c) {
    uint32_t t = LD32(ESP + 4), key = LD32(ESP + 8), n = LD32(t + 0x1C), base = LD32(t + 0x28), at = 0, i = key - 0x20;
    if ((int32_t)i < (int32_t)n) {
        at = base + i * 11u;
        if (LD16(at) == key) { EAX = at; ESP += 4; return 1; }
    }
    if ((int32_t)n < 0) return 0;
    for (; n; n = (uint32_t)((int32_t)n >> 1)) {
        uint32_t p = base + (n >> 1) * 11u, v = LD16(p);
        if (v == key) { EAX = p; ESP += 4; return 1; }
        if ((int32_t)(key - v) > 0) { base = p + 11u; n--; }
    }
    EAX = 0;
    ESP += 4;
    return 1;
}

/* 0x53C490, 0x53C530 (count, a, b, out): a list of points with a weight, plus or minus the one point b, which
 * is scaled by the weights' ratio where they differ (a's weight stays). 0x53C5D0 (count, a, scale, out): the points scaled. */
static int list_ok(uint32_t a, uint32_t out, uint32_t n) { return a == out || apart(a, 16 * n, out, 16 * n); }
static int add_sub(Cpu *c, int sub) {
    uint32_t n = LD32(ESP + 4), a = LD32(ESP + 8), b = LD32(ESP + 12), out = LD32(ESP + 16), g, j, k;
    W va[8][4], vb[4], r[8][3], h[2];
    double t, w, bx, by, bz, bw;
    if (n - 1u >= 0x10000u || !list_ok(a, out, n) || !apart(b, 16, out, 16 * n) || !apart(ESP - 64, 96, out, 16 * n)) return 0;
    h[0].u = LD32(0x5B23F8u); h[1].u = LD32(0x5B24A8u); va[0][3].u = LD32(a + 12);
    for (k = 0; k < 4; k++) vb[k].u = LD32(b + 4 * k);
    THROUGH_MEM(vb); THROUGH_MEM(h); THROUGH_MEM(va);
    bx = vb[0].f; by = vb[1].f; bz = vb[2].f; bw = vb[3].f;
    t = h[0].f; w = (double)va[0][3].f - h[1].f;
    for (; n; n -= g) {
        g = n < 8 ? n : 8;
        for (j = 0; j < g; j++) for (k = 0; k < 4; k++) va[j][k].u = LD32(a + 16 * j + 4 * k);
        THROUGH_MEM(va);
        for (j = 0; j < g; j++) {
            const double aw = va[j][3].f;
            double x = bx, y = by, z = bz;
            if (bw < aw || bw > aw) {
                if (w < aw || w > aw) { t = aw / bw; w = aw; }
                x *= t; y *= t; z *= t;
            }
            if (sub) { r[j][0].f = (float)(va[j][0].f - x); r[j][1].f = (float)(va[j][1].f - y); r[j][2].f = (float)(va[j][2].f - z); }
            else { r[j][0].f = (float)(x + va[j][0].f); r[j][1].f = (float)(y + va[j][1].f); r[j][2].f = (float)(z + va[j][2].f); }
        }
        THROUGH_MEM(r);
        for (j = 0; j < g; j++, a += 16, out += 16) {
            ST32(out, r[j][0].u); ST32(out + 4, r[j][1].u); ST32(out + 8, r[j][2].u); ST32(out + 12, va[j][3].u);
            EAX = va[j][3].u;
        }
    }
    ECX = a; EDX = out;
    ESP += 4;
    return 1;
}
int native_0053c490(Cpu *c) { return add_sub(c, 0); }
int native_0053c530(Cpu *c) { return add_sub(c, 1); }
int native_0053c5d0(Cpu *c) {
    uint32_t n = LD32(ESP + 4), a = LD32(ESP + 8), out = LD32(ESP + 16), g, j, k;
    W va[8][4], r[8][3], s;
    if (n - 1u >= 0x10000u || !list_ok(a, out, n) || !apart(ESP - 64, 96, out, 16 * n)) return 0;
    s.u = LD32(ESP + 12);
    for (; n; n -= g) {
        g = n < 8 ? n : 8;
        for (j = 0; j < g; j++) for (k = 0; k < 4; k++) va[j][k].u = LD32(a + 16 * j + 4 * k);
        THROUGH_MEM(va); THROUGH_MEM(s);
        for (j = 0; j < g; j++) for (k = 0; k < 3; k++) r[j][k].f = (float)((double)s.f * va[j][k].f);
        THROUGH_MEM(r);
        for (j = 0; j < g; j++, a += 16, out += 16) {
            ST32(out, r[j][0].u); ST32(out + 4, r[j][1].u); ST32(out + 8, r[j][2].u); ST32(out + 12, va[j][3].u);
        }
    }
    EAX = a; ECX = out; EDX = 0;
    ESP += 4;
    return 1;
}

/* ---- text ------------------------------------------------------------------------------------------
 * 0x53DAB0 (font, vertices, x, y, text, end x or 0, least x or 0): a string's glyphs as quads of 32-byte
 * vertices, returning their number; with it 0x53DD20, which makes one glyph's quad (and with bit 1 of
 * font + 0xBC drops it outside the font's clip box, or has 0x53DF90 cut it at the edge). A race draws near
 * 1,000 glyphs a frame. Each value is rounded to float exactly where the game stores it. */
static uint32_t call2(Cpu *c, uint32_t fn, uint32_t a, uint32_t b, uint32_t d, int n) {     /* cdecl, n arguments */
    /* EBX, EBP, ESI and EDI come back as they were: a translated routine leaves them changed where none of its
     * own callers reads them, and this one's callers may */
    const uint32_t sp = ESP, bx = EBX, bp = EBP, si = ESI, di = EDI;
    if (n > 2) PUSH32(c, d);
    if (n > 1) PUSH32(c, b);
    PUSH32(c, a);
    PUSH32(c, 0x53DAB0u);
    x86_icall(c, fn);
    ESP = sp; EBX = bx; EBP = bp; ESI = si; EDI = di;
    return EAX;
}
static uint32_t glyph_rec(uint32_t base, uint32_t count, uint32_t key) {        /* as native_0053d920 */
    uint32_t i = key - 0x20, n = count;
    if ((int32_t)i < (int32_t)n && LD16(base + i * 11u) == key) return base + i * 11u;
    for (; n; n = (uint32_t)((int32_t)n >> 1)) {
        uint32_t p = base + (n >> 1) * 11u, v = LD16(p);
        if (v == key) return p;
        if ((int32_t)(key - v) > 0) { base = p + 11u; n--; }
    }
    return 0;
}
static uint32_t other_case(uint32_t ch) {               /* 0x53E270 (Latin-1), 0 if there is none */
    int32_t v = (int32_t)ch;
    if ((v >= 0x41 && v <= 0x5A) || (v >= 0xC0 && v <= 0xD6) || (v >= 0xD8 && v <= 0xDE)) return ch + 0x20;
    if ((v >= 0x61 && v <= 0x7A) || (v >= 0xE0 && v <= 0xF6) || (v >= 0xF8 && v <= 0xFE)) return ch - 0x20;
    return 0;
}
typedef union { int64_t i; double d; } I64;
#define S8(a) ((int64_t)(int8_t)LD8(a))
enum { F_B0, F_B4, F_B8, F_C0, F_C4, F_C8, F_CC, F_D0, F_D4, F_D8, F_DC, F_N };
int native_0053dab0(Cpu *c) {
    static const uint8_t at[F_N] = {0xB0, 0xB4, 0xB8, 0xC0, 0xC4, 0xC8, 0xCC, 0xD0, 0xD4, 0xD8, 0xDC};
    const uint32_t font = LD32(ESP + 4), pend = LD32(ESP + 24), pleast = LD32(ESP + 28), sp = ESP;
    const uint32_t reader = LD32(font + 0x30), nrec = LD32(font + 0x1C), recs = LD32(font + 0x28), mode = LD8(font + 0xBC);
    const uint32_t kern = LD32(font + 0x38), tabs = LD32(font + 0x40), space_drawn = LD32(font + 0x60) & 0xFF000000u;
    const uint32_t zb = LD32(font + 0xE0), wb = LD32(font + 0xE4), c0 = LD32(font + 0x4C), c1 = LD32(font + 0x50),
                   c2 = LD32(font + 0x54), c3 = LD32(font + 0x58);
    uint32_t out = LD32(ESP + 8), str = LD32(ESP + 20), count = 0, prev, ch = 0, rec, cell, k;
    W f[F_N], a[3], o[2];
    volatile int64_t q[4];
    double b0, b4, b8, ntop, x, y, x0, least, line, asc, space = 0;
    if ((int32_t)nrec < 0 || !apart(font, 0x100, sp - 0x100, 0x100)) return 0;
    for (k = 0; k < F_N; k++) f[k].u = LD32(font + at[k]);
    a[0].u = LD32(ESP + 12); a[1].u = LD32(ESP + 16); a[2].u = LD32(0x5B2428u);
    rec = glyph_rec(recs, nrec, 0x20);
    q[0] = (int32_t)LD32(font + 4); q[1] = (int32_t)LD32(font + 8); q[2] = (int32_t)LD32(font + 0x14);
    q[3] = rec ? S8(rec + 8) : 0;
    ntop = (double)(int32_t)LD32(font + 0xC);
    THROUGH_MEM(f); THROUGH_MEM(a);
    b0 = f[F_B0].f; b4 = f[F_B4].f; b8 = f[F_B8].f;
    x0 = (float)(double)x87_toint(c, a[0].f, 32);
    least = (float)((double)a[0].f + a[2].f);
    x = (float)((double)q[0] * b4 + a[0].f);
    y = (float)((double)q[1] * b4 + a[1].f);
    line = (double)q[2] * b8;
    space = (double)q[3] * b4;
    asc = ntop * b8;
    cell = sp - 0x40;
    ST32(cell, str);
    ESP = sp - 0x60;
    for (;;) {
        prev = ch;
        if (reader == 0x573AB0u) ch = LD8(str++);       /* bytes */
        else if (reader == 0x573A90u) { ch = LD16(str); str += 2; }
        else ch = call2(c, reader, cell, 0, 0, 1);      /* 0x573AE0: one or two bytes */
        if ((int32_t)ch < 0x20 || (ch == 0x20 && !space_drawn)) {
            if (!ch) break;
            if (least >= x) least = x;
            if (ch == 10) { x = x0; y = (float)(line + y); }
            else if (tabs && ch == 9) {
                int32_t n = (int32_t)LD32(font + 0x3C), i;
                for (i = 0; i < n; i++) {
                    double t = (double)(int32_t)LD32(tabs + 4u * (uint32_t)i);
                    if (t > x) { x = (float)t; break; }
                }
            } else x = (float)(space + x);
            continue;
        }
        rec = glyph_rec(recs, nrec, ch);
        if (!rec) {
            ch = other_case(ch);
            if (!ch || !(rec = glyph_rec(recs, nrec, ch))) continue;
        }
        if ((mode & 4) && kern) x = (float)((double)(int32_t)call2(c, 0x53E220u, font, ch, prev, 3) * b4 + x);
        {
            const int64_t w = LD8(rec + 2), h = LD8(rec + 3), u = LD16(rec + 4), v = LD16(rec + 6);
            I64 n[9];
            W r[10];
            double wf, hf, dx, dy, A, B, X, Yt, C, x0f, x1, x2, x3, y1, y2;
            uint32_t made = 4;
            n[0].i = w; n[1].i = h; n[2].i = S8(rec + 9); n[3].i = S8(rec + 10); n[4].i = S8(rec + 8);
            n[5].i = u; n[6].i = v; n[7].i = u + w; n[8].i = v + h;
            THROUGH_MEM(n);
            wf = (float)((double)n[0].i * b4); hf = (float)((double)n[1].i * b8);
            dx = (float)((double)n[2].i * b4); dy = (float)((double)n[3].i * b8);
            A = asc - dy;
            X = (double)(float)(b0 * A) + f[F_D8].f + x;
            B = (hf - A) * -b0 + f[F_D8].f + x;
            x0f = (float)X; x1 = (float)(X + dx); x3 = (float)(B + dx);
            Yt = y + f[F_DC].f;
            y1 = (float)(Yt + dy);
            x2 = (float)(x0f + wf + dx);
            C = B + wf + dx;
            y2 = (float)((double)(float)Yt + hf + dy);
            r[0].f = (float)x1; r[1].f = (float)y1; r[2].f = (float)x2; r[3].f = (float)C; r[4].f = (float)y2; r[5].f = (float)x3;
            r[6].f = (float)((double)n[5].i + f[F_D0].f); r[7].f = (float)((double)n[6].i + f[F_D4].f);
            r[8].f = (float)((double)n[7].i + f[F_D0].f); r[9].f = (float)((double)n[8].i + f[F_D4].f);
            THROUGH_MEM(r);
#define VERT(o, X_, Y_, C_, U_, V_) \
            ST32(out + (o), X_); ST32(out + (o) + 4, Y_); ST32(out + (o) + 8, zb); ST32(out + (o) + 12, wb); \
            ST32(out + (o) + 16, C_); ST32(out + (o) + 20, 0); ST32(out + (o) + 24, U_); ST32(out + (o) + 28, V_)
            VERT(0x00, r[0].u, r[1].u, c0, r[6].u, r[7].u);
            VERT(0x20, r[2].u, r[1].u, c1, r[8].u, r[7].u);
            VERT(0x40, r[3].u, r[4].u, c2, r[8].u, r[9].u);
            VERT(0x60, r[5].u, r[4].u, c3, r[6].u, r[9].u);
#undef VERT
            if (mode & 2) {
                const double l = f[F_C0].f, rt = f[F_C4].f, tp = f[F_C8].f, bt = f[F_CC].f;
                if (C > rt || x2 > rt || !(y1 >= tp) || !(x1 >= l) || !(x3 >= l) || y2 > bt) {
                    if (!(C > l) || !(x2 > l) || y1 >= bt || x1 >= rt || x3 >= rt || !(y2 > tp)) made = 0;
                    else call2(c, 0x53DF90u, font, out, 0, 2);
                }
            }
            out += made * 32; count += made;
            x = (float)((double)n[4].i * b4 + x);
        }
    }
    o[0].f = (float)x; o[1].f = (float)least;
    THROUGH_MEM(o);
    if (pend) ST32(pend, o[0].u);
    if (pleast) ST32(pleast, o[1].u);
    ESP = sp + 4;
    EAX = count;
    return 1;
}

/* ---- loops inside translated routines (tools/lifter/emit.py: XFORM) ----------------------------------
 * x = x a0 w + b0, y = y a1 w + b1, z = (z a2 + b2) w + g over last + 1 vertices, each result a float. */
int x86_xform_loop(uint32_t a, uint32_t b, uint32_t g, uint32_t src, uint32_t dst, uint32_t step, uint32_t last) {
    HOT(HS_XFORM, last + 1u);
    const uint32_t n = last + 1u;
    uint32_t i, j, k;
    double a0, a1, a2, b0, b1, b2, gg;
    W h[7], v[8][4], o[8][3];
    if (n - 1u >= 0x10000u || step - 12u > 0x1000u) return 0;
    k = n * step + 16;
    if (!(src == dst || apart(src, k, dst, k)) || !apart(a, 12, dst, k) || !apart(b, 12, dst, k) || !apart(g, 4, dst, k)) return 0;
    for (k = 0; k < 3; k++) { h[k].u = LD32(a + 4 * k); h[3 + k].u = LD32(b + 4 * k); }
    h[6].u = LD32(g);
    THROUGH_MEM(h);
    a0 = h[0].f; a1 = h[1].f; a2 = h[2].f; b0 = h[3].f; b1 = h[4].f; b2 = h[5].f; gg = h[6].f;
    for (i = n; i; i -= k) {
        k = i < 8 ? i : 8;
        for (j = 0; j < k; j++, src += step) {
            v[j][0].u = LD32(src); v[j][1].u = LD32(src + 4); v[j][2].u = LD32(src + 8); v[j][3].u = LD32(src + 12);
        }
        THROUGH_MEM(v);
#if defined(__GNUC__) && __GNUC__ >= 8
#pragma GCC unroll 4
#endif
        for (j = 0; j < k; j++) {
            const double w = v[j][3].f, x = v[j][0].f * a0, y = v[j][1].f * a1, z = v[j][2].f * a2 + b2;
            o[j][0].f = (float)(x * w + b0); o[j][1].f = (float)(y * w + b1); o[j][2].f = (float)(z * w + gg);
        }
        THROUGH_MEM(o);
        for (j = 0; j < k; j++, dst += step) { ST32(dst, o[j][0].u); ST32(dst + 4, o[j][1].u); ST32(dst + 8, o[j][2].u); }
    }
    return 1;
}

/* 0x449539: per byte of the list (idx to [ebp + 8]) a colour from cols to the running place col, and a
 * 16-byte vertex from verts to [ebp - 8], [ebp - 0x14] apart. The loop keeps both places in its frame. */
int x86_pick_loop(uint32_t bp, uint32_t col, uint32_t idx, uint32_t cols, uint32_t verts) {
    HOT(HS_PICK, LD32(bp + 8u) - idx);
    const uint32_t end = LD32(bp + 8), step = LD32(bp - 0x14u), n = end - idx;
    uint32_t dst = LD32(bp - 8u), dn, i;
    if (n - 1u >= 0x10000u || step - 16u > 0x1000u) return 0;
    dn = n * step + 16;
    if (!apart(dst, dn, col, 4 * n) || !apart(dst, dn, idx, n) || !apart(col, 4 * n, idx, n) || !apart(dst, dn, cols, 1024) ||
        !apart(col, 4 * n, cols, 1024) || !apart(dst, dn, verts, 4096) || !apart(col, 4 * n, verts, 4096) ||
        !apart(dst, dn, bp - 0x20u, 0x40) || !apart(col, 4 * n, bp - 0x20u, 0x40)) return 0;
    for (i = 0; i < n; i++, dst += step) {
        const uint32_t k = LD8(idx + i), v = verts + 16 * k;
        const uint32_t p = LD32(cols + 4 * k), x = LD32(v), y = LD32(v + 4), z = LD32(v + 8), w = LD32(v + 12);
        ST32(col + 4 * i, p);
        ST32(dst, x); ST32(dst + 4, y); ST32(dst + 8, z); ST32(dst + 12, w);
    }
    ST32(bp - 8u, dst); ST32(bp - 0x10u, col + 4 * n);
    return 1;
}

/* The loop at 0x43E315 (ESP; two shapes of n points, the result): each point part of the way from one shape to
 * the other, out = from + (to - from) * [ESP + 28], w = 1. The game calls 0x53C530, 0x53C5D0 and 0x53C490 for
 * every point; those also scale points whose w differ, which is left to them (0: run the loop as it stands). */
int x86_blend_loop(uint32_t sp, uint32_t from, uint32_t to, uint32_t out, uint32_t n) {
    HOT(HS_BLEND, n);
    uint32_t i, j, k, g;
    W a[8][3], b[8][3], s[1];
    if (n - 1u >= 0x10000u || !apart(out, 16 * n, from, 16 * n) || !apart(out, 16 * n, to, 16 * n) ||
        !apart(out, 16 * n, sp - 0x80u, 0x100) || !apart(from, 16 * n, sp - 0x80u, 0x100) || !apart(to, 16 * n, sp - 0x80u, 0x100)) return 0;
    for (i = 0; i < n; i++) if (LD32(from + 16 * i + 12) != LD32(to + 16 * i + 12)) return 0;
    s[0].u = LD32(sp + 0x28);
    for (; n; n -= g, from += 16 * g, to += 16 * g, out += 16 * g) {
        g = n < 8 ? n : 8;
        for (j = 0; j < g; j++) for (k = 0; k < 3; k++) { a[j][k].u = LD32(from + 16 * j + 4 * k); b[j][k].u = LD32(to + 16 * j + 4 * k); }
        THROUGH_MEM(a); THROUGH_MEM(b); THROUGH_MEM(s);
        for (j = 0; j < g; j++) for (k = 0; k < 3; k++)
            a[j][k].f = (float)((double)(float)((double)s[0].f * (float)((double)b[j][k].f - a[j][k].f)) + a[j][k].f);
        THROUGH_MEM(a);
        for (j = 0; j < g; j++) {
            for (k = 0; k < 3; k++) ST32(out + 16 * j + 4 * k, a[j][k].u);
            ST32(out + 16 * j + 12, 0x3F800000u);
        }
    }
    return 1;
}

/* 0x446530's four loops, from 0x44689E (EBP) to 0x446E55: a colour for each vertex from its normal, at +10 of the
 * vertex. The light's direction, colour and the ambient part are in the frame; a normal turned away gets the
 * ambient colour. The normals are the vertices' own, or picked by a list of bytes with the colours kept at
 * 0x611618 (stamp, colour). Groups marked at +11000 are left out. */
typedef struct { W dir[3], col[3], amb[3], magic, last[3]; uint32_t dark; int lit; } Light;
static void light_some(Light *l, const uint32_t *at, uint32_t n, uint32_t *out) {      /* n <= 8 normals */
    W v[8][3], r[8][4];
    uint32_t j, k;
    for (j = 0; j < n; j++) for (k = 0; k < 3; k++) v[j][k].u = LD32(at[j] + 4 * k);
    THROUGH_MEM(v);
    for (j = 0; j < n; j++) {
        const float d = (float)((double)l->dir[2].f * v[j][2].f + (double)l->dir[1].f * v[j][1].f + (double)l->dir[0].f * v[j][0].f);
        for (k = 0; k < 3; k++) r[j][k].f = (float)((double)l->col[k].f * d + l->amb[k].f + l->magic.f);
        r[j][3].f = d;
    }
    THROUGH_MEM(r);
    for (j = 0; j < n; j++) {
        uint32_t c[3];
        if (r[j][3].u >> 31) { out[j] = l->dark; continue; }
        for (k = 0; k < 3; k++) { l->last[k].u = r[j][k].u; c[k] = r[j][k].u & 0x3FFFFFu; if (c[k] > 0xFFu) c[k] = 0xFFu; }
        l->lit = 1;
        out[j] = 0xFF000000u | c[0] << 16 | c[1] << 8 | c[2];
    }
}
int x86_light_loop(uint32_t bp) {
    HOT(HS_LIGHT, 1);
    enum { TAB = 0x611618 };
    const uint32_t s = LD32(bp - 0x10u), group = LD32(bp - 8u), step = LD32(bp - 0x2Cu), count = LD32(s + 4), norm = LD32(bp - 0x50u), list = LD32(bp - 4u);
    const int skips = !(LD32(s + 0x117E4) & 0x100) && group != 1;
    uint32_t out = LD32(bp + 8), mark = s + 0x11000, idx = 0, known = 0, stamp = 0, i, j, k, n, at[8], to[8], col[8];
    Light l;
    if (count - 1u >= 0x800u || step - 0x14u >= 0x100u || (skips && (group - 1u >= 8u || count % group))) return 0;
    if (list) {
        const uint32_t o = LD32(bp - 0xCu);
        idx = LD32(LD32(LD32(list + 0x20) + 8) + 8 * LD32(list + 0x1C) + 4);
        if (!skips) known = LD32(LD32(LD32(o + 0x20) + 8) + 8 * LD32(o + 0x1C)) >> 4;
        if (known > 256 || !apart(out, count * step, idx, count) || !apart(TAB, 0x800, idx, count)) return 0;
    }
    n = list ? 256 : count;
    if (!apart(out, count * step, norm, 16 * n) || !apart(out, count * step, TAB, 0x800) || !apart(TAB, 0x800, norm, 16 * n) ||
        !apart(out, count * step, bp - 0xA0u, 0x100) || !apart(out, count * step, 0x6B0094u, 12) || (skips && !apart(out, count * step, mark, 8 * count))) return 0;
    for (k = 0; k < 3; k++) { l.dir[k].u = LD32(bp - 0x60u + 4 * k); l.col[k].u = LD32(bp - 0x3Cu + 4 * k); l.amb[k].u = LD32(bp - 0x1Cu + 4 * k); }
    l.magic.u = LD32(0x5CDE94u); l.dark = LD32(bp - 0x44u); l.lit = 0;
    THROUGH_MEM(l);
    if (list && !skips) {                               /* every colour the list can name, then the list */
        for (i = 0; i < known; i += n) {
            n = known - i < 8 ? known - i : 8;
            for (j = 0; j < n; j++) at[j] = norm + 16 * (i + j);
            light_some(&l, at, n, col);
            for (j = 0; j < n; j++) ST32(TAB + 4 + 8 * (i + j), col[j]);
        }
        for (i = 0; i < count; i++) ST32(out + step * i + 0x10, LD32(TAB + 4 + 8 * LD8(idx + i)));
    } else {
        if (list) { stamp = LD32(0x613DE8u) + 1; ST32(0x613DE8u, stamp); }
        for (n = 0, i = 0; i < count; i++) {
            if (skips && LD32(mark + 8 * (i / group))) { i += group - 1; continue; }
            if (list) {
                k = LD8(idx + i);
                if (LD32(TAB + 8 * k) == stamp) continue;
                ST32(TAB + 8 * k, stamp);
                at[n] = norm + 16 * k; to[n++] = TAB + 4 + 8 * k;
            } else { at[n] = norm + 16 * i; to[n++] = out + step * i + 0x10; }
            if (n == 8) { light_some(&l, at, n, col); for (j = 0; j < n; j++) ST32(to[j], col[j]); n = 0; }
        }
        if (n) { light_some(&l, at, n, col); for (j = 0; j < n; j++) ST32(to[j], col[j]); }
        if (list) for (i = 0; i < count; i++) {
            if (LD32(mark + 8 * (i / group))) { i += group - 1; continue; }
            ST32(out + step * i + 0x10, LD32(TAB + 4 + 8 * LD8(idx + i)));
        }
    }
    if (l.lit) for (k = 0; k < 3; k++) ST32(0x6B0094u + 4 * k, l.last[k].u);
    return 1;
}

/* 0x449390's four loops: which polygons face away from the viewer? One plane (normal, distance) for every STEP
 * vertices; the mark is -1, and the byte at ANY becomes 1. */
int x86_plane_loop(uint32_t plane, uint32_t mark, uint32_t eye, uint32_t count, uint32_t step, uint32_t any) {
    HOT(HS_PLANE, count);
    W p[8][4], e[3], r[8];
    uint32_t n = count / step, g, j, k, some = 0;
    if (!count || count > 0x2000u || count % step || !apart(mark, 8 * n, plane, 16 * n) || !apart(mark, 8 * n, eye, 12) || !apart(mark, 8 * n, any, 1)) return 0;
    for (k = 0; k < 3; k++) e[k].u = LD32(eye + 4 * k);
    THROUGH_MEM(e);
    for (; n; n -= g, plane += 16 * g, mark += 8 * g) {
        g = n < 8 ? n : 8;
        for (j = 0; j < g; j++) for (k = 0; k < 4; k++) p[j][k].u = LD32(plane + 16 * j + 4 * k);
        THROUGH_MEM(p);
        for (j = 0; j < g; j++) r[j].f = (float)((double)p[j][2].f * e[2].f + ((double)p[j][1].f * e[1].f + (double)p[j][0].f * e[0].f) - p[j][3].f);
        THROUGH_MEM(r);
        for (j = 0; j < g; j++) if (r[j].u >> 31) { ST32(mark + 8 * j, 0xFFFFFFFFu); some = 1; }
    }
    if (some) ST8(any, 1);
    return 1;
}

/* 0x543AE0's loops over triangles, at 0x543F1A (16-bit indices) and, WIDE, at 0x54467C (32-bit): the triangles
 * wholly in view are scaled and moved to the screen where they are, as x86_xform_loop does, and their indices
 * written; those marked out are passed. At one to be clipped it stops, with the loop's place in the frame, and
 * the game's own code goes on (0); 1: no triangle is left. */
int x86_tris_loop(uint32_t bp, int wide) {
    HOT(HS_TRIS, LD32(bp + 0x14));
    enum { T = 3 };
    const uint32_t scale = bp - (wide ? 0x34u : 0x44u), move = bp - (wide ? 0x44u : 0x34u), g = bp - (wide ? 0x28u : 0x48u);
    const uint32_t f_first = bp - (wide ? 0x48u : 0xCu), f_idx = wide ? bp + 0x1Cu : bp - 8u, f_count = wide ? bp - 0x10u : bp + 0x1Cu;
    const int place = LD32(bp - (wide ? 0x1Cu : 0x18u)) != 0;
    uint32_t vert = LD32(bp + 8), mark = LD32(bp - 4u), left = LD32(bp + 0x14), first, idx, drawn, at[3 * T], n = 0, i, k, stop = 0;
    double a0, a1, a2, b0, b1, b2, gg;
    W h[7], v[3 * T][4], o[3 * T][3];
    if (left - 1u >= 0x1000u || (LD32(mark + 4) && !LD32(mark))) return 0;         /* the first is to be clipped */
    first = LD32(f_first); idx = LD32(f_idx); drawn = LD32(f_count);
    k = 0x60 * left;
    if (!apart(vert, k, bp - 0xA0u, 0x100) || !apart(vert, k, mark, 8 * left) || !apart(vert, k, idx, 12 * left) || !apart(idx, 12 * left, mark, 8 * left) ||
        !apart(idx, 12 * left, bp - 0xA0u, 0x100)) return 0;
    for (k = 0; k < 3; k++) { h[k].u = LD32(scale + 4 * k); h[3 + k].u = LD32(move + 4 * k); }
    h[6].u = LD32(g);
    THROUGH_MEM(h);
    a0 = h[0].f; a1 = h[1].f; a2 = h[2].f; b0 = h[3].f; b1 = h[4].f; b2 = h[5].f; gg = h[6].f;
    while (left && !stop) {
        const uint32_t out = LD32(mark), cut = LD32(mark + 4);
        if (!out && cut) stop = 1;
        else {
            if (!out && place) {
                for (k = 0; k < 3; k++) at[n++] = vert + 0x20 * k;
                if (wide) { ST32(idx, first - 2); ST32(idx + 4, first - 1); ST32(idx + 8, first); idx += 12; }
                else { ST16(idx, first); ST16(idx + 2, first + 1); ST16(idx + 4, first + 2); idx += 6; }
                drawn++;
            }
            vert += 0x60; mark += 8; first += 3; left--;
        }
        if (n == 3 * T || (n && (stop || !left))) {
            for (i = 0; i < n; i++) for (k = 0; k < 4; k++) v[i][k].u = LD32(at[i] + 4 * k);
            THROUGH_MEM(v);
            for (i = 0; i < n; i++) {
                const double w = v[i][3].f, x = v[i][0].f * a0, y = v[i][1].f * a1, z = v[i][2].f * a2 + b2;
                o[i][0].f = (float)(x * w + b0); o[i][1].f = (float)(y * w + b1); o[i][2].f = (float)(z * w + gg);
            }
            THROUGH_MEM(o);
            for (i = 0; i < n; i++) for (k = 0; k < 3; k++) ST32(at[i] + 4 * k, o[i][k].u);
            n = 0;
        }
    }
    ST32(bp + 8, vert); ST32(bp - 4u, mark); ST32(bp + 0x14, left); ST32(f_first, first); ST32(f_idx, idx); ST32(f_count, drawn);
    return !left;
}

/* The same routine's loops at 0x543C40, 0x543CD4 (a colour a vertex) and 0x543D74 (PAIRS: two coordinates), n
 * triangles; those with a mark (from [EBP + 1C], which moves on) are left out. */
int x86_tricopy_loop(uint32_t bp, uint32_t src, uint32_t dst, uint32_t n, int pairs) {
    HOT(HS_TRICOPY, n);
    uint32_t mark = LD32(bp + 0x1C), k;
    if (n - 1u >= 0x1000u || !apart(dst - 0x20u, 0x60 * n + 0x40, bp + 0x1C, 4)) return 0;
    for (; n; n--, mark += 8, dst += 0x60, src += pairs ? 0x18 : 0xC) {
        if (LD32(mark)) continue;
        if (pairs) for (k = 0; k < 3; k++) { const uint32_t x = LD32(src - 8u + 8 * k), y = LD32(src - 4u + 8 * k); ST32(dst - 4u + 0x20 * k, x); ST32(dst + 0x20 * k, y); }
        else { const uint32_t x = LD32(src - 8u), y = LD32(src - 4u), z = LD32(src); ST32(dst - 0x20u, x); ST32(dst, y); ST32(dst + 0x20, z); }
    }
    ST32(bp + 0x1C, mark);
    return 1;
}

/* 0x488B50 (this: +28 count, +2C areas of 1C bytes (flag, x, z, width, depth), +30 a byte each: leave out; from,
 * to, only flagged ones?): does the line cross the diagonal of one of the areas? 0x489CC0, the crossing of
 * two lines, is worked in: about 600 areas a frame. AL is the answer. */
int native_00488b50(Cpu *c) {
    enum { N = 16 };
    const uint32_t self = ECX, sp = ESP, from = LD32(sp + 4), to = LD32(sp + 8), count = LD32(self + 0x28);
    const uint32_t areas = LD32(self + 0x2C), skip = LD32(self + 0x30);
    const int flagged = LD8(sp + 12) != 0;
    W a[6], r[N][4];
    double px, pz, sx, sz, zero, one;
    uint32_t i = 0, k, n, hit = 0;
    a[0].u = LD32(from); a[1].u = LD32(from + 8); a[2].u = LD32(to); a[3].u = LD32(to + 8);
    a[4].u = LD32(0x5B23F8u); a[5].u = LD32(0x5B24A8u);
    THROUGH_MEM(a);
    px = a[0].f; pz = a[1].f; zero = a[4].f; one = a[5].f;
    sx = (double)(float)((double)(float)(a[2].f - px) + px) - px;       /* the line's end is worked out again from its length */
    sz = (double)(float)((double)(float)(a[3].f - pz) + pz) - pz;
    while (i < count && !hit) {
        for (n = 0; i < count && n < N; i++) {
            const uint32_t t = areas + 0x1C * i;
            if (LD8(skip + i) || (flagged && !LD8(t))) continue;
            r[n][0].u = LD32(t + 4); r[n][1].u = LD32(t + 8); r[n][2].u = LD32(t + 12); r[n][3].u = LD32(t + 16);
            n++;
        }
        THROUGH_MEM(r);
        for (k = 0; k < n; k++) {
            const double x = r[k][0].f, z = r[k][1].f;
            const double rx = (float)((double)(float)(r[k][2].f + x) - x), rz = (float)((double)(float)(r[k][3].f + z) - z);
            const double d = rx * sz - sx * rz, df = (float)d;
            const double dz = (float)(z - pz), dx = (float)(x - px);
            double t;
            if (!(d < zero || d > zero)) continue;
            t = (float)((dz * sx - dx * sz) / df);
            if (!(t >= zero) || t > one) continue;
            t = (dz * rx - dx * rz) / df;
            if (!(t >= zero) || t > one) continue;
            hit = 1;
            break;
        }
    }
    EAX = hit;
    ESP = sp + 16;
    return 1;
}

/* 0x486090 (this: +8 which way round, +C, +10, +14 corners; point): is the point (x, z) in the triangle? The
 * game compares the products' bits as integers, and leaves the last one at 0x6B0068. AL is the answer. */
int native_00486090(Cpu *c) {
    const uint32_t self = ECX, sp = ESP, p = LD32(sp + 4);
    const int way = LD8(self + 8) != 0;
    W a[8], r[3];
    uint32_t i, v, in = 1;
    for (i = 0; i < 3; i++) { v = LD32(self + 0xC + 4 * i); a[2 * i].u = LD32(v); a[2 * i + 1].u = LD32(v + 8); }
    a[6].u = LD32(p); a[7].u = LD32(p + 8);
    THROUGH_MEM(a);
    for (i = 0; i < 3; i++) {
        const W *e = a + 2 * i, *f = a + (i == 2 ? 0 : 2 * i + 2);
        r[i].f = (float)(((double)e[0].f - f[0].f) * ((double)a[7].f - f[1].f) - ((double)e[1].f - f[1].f) * ((double)a[6].f - f[0].f));
    }
    THROUGH_MEM(r);
    for (i = 0; i < 3; i++) {
        const int32_t s = (int32_t)r[i].u;
        v = r[i].u;
        if (way ? s > 0 : s < 0) { in = 0; break; }
    }
    ST32(0x6B0068u, v);
    EAX = in;
    ESP = sp + 8;
    return 1;
}

/* 0x5731E0 (point, 4x4 matrix, result): the point through the matrix, without w. */
int native_005731e0(Cpu *c) {
    const uint32_t sp = ESP, p = LD32(sp + 4), m = LD32(sp + 8), out = LD32(sp + 12);
    W a[3], b[4][3], r[3];
    double x, y, z;
    uint32_t i, k;
    for (i = 0; i < 3; i++) a[i].u = LD32(p + 4 * i);
    for (i = 0; i < 4; i++) for (k = 0; k < 3; k++) b[i][k].u = LD32(m + 16 * i + 4 * k);
    THROUGH_MEM(a); THROUGH_MEM(b);
    x = a[0].f; y = a[1].f; z = a[2].f;
    for (k = 0; k < 3; k++) r[k].f = (float)(x * b[0][k].f + y * b[1][k].f + z * b[2][k].f + b[3][k].f);
    THROUGH_MEM(r);
    for (k = 0; k < 3; k++) ST32(out + 4 * k, r[k].u);
    EAX = p; ECX = m; EDX = out;
    ESP = sp + 4;
    return 1;
}

/* 0x47F310 (this; x, y, z, radius, any of it in?, crosses the edge?): a ball against a round area (centre at 0,
 * radius +9C) and, unless +A8 says it is a full circle, the two lines at +AC. The distance is the game's
 * shift of the float's bits. */
int native_0047f310(Cpu *c) {
    const uint32_t self = ECX, sp = ESP, pin = LD32(sp + 20), pedge = LD32(sp + 24);
    W a[11], q[1];
    double ux, uz, dx, dz, r, zero;
    int i, n, in = 1, edge = 0;
    if (pin == pedge) return 0;
    a[0].u = LD32(sp + 4); a[1].u = LD32(sp + 12); a[2].u = LD32(sp + 16);
    a[3].u = LD32(self); a[4].u = LD32(self + 8); a[5].u = LD32(self + 0x9C);
    a[6].u = LD32(self + 0xAC); a[7].u = LD32(self + 0xB4); a[8].u = LD32(self + 0xBC); a[9].u = LD32(self + 0xC4);
    a[10].u = LD32(0x5B23F8u);
    n = LD8(self + 0xA8) ? 1 : 3;
    THROUGH_MEM(a);
    r = a[2].f; zero = a[10].f;
    ux = (double)a[0].f - a[3].f; dx = (float)ux;
    uz = (double)a[1].f - a[4].f; dz = (float)uz;
    q[0].f = (float)(uz * dz + dx * dx);
    THROUGH_MEM(q);
    q[0].u = (uint32_t)((int32_t)q[0].u >> 1) + 0x1FC00000u;
    THROUGH_MEM(q);
    for (i = 0; i < n && in; i++) {
        const double v = i ? dz * a[5 + 2 * i].f + dx * a[4 + 2 * i].f : (double)q[0].f - a[5].f;
        if (v > zero) { if (v > r) in = 0; else edge = 1; }
        else if (v > -r) edge = 1;
    }
    ST8(pin, (uint8_t)in); ST8(pedge, (uint8_t)edge);
    ESP = sp + 28;
    return 1;
}

/* ---- what is in view -----------------------------------------------------------------------------------
 * 0x47F400 (this, as 0x47F310's; node, look at it?): walks the scenery's tree (+0 bit 0: has children, +2 how
 * many things, +8 level and place, +10 four children) and appends the nodes in view that hold anything to the
 * list at this+A4. The box of a node (0x47C2C0) and its test (0x47F310) are worked in, for the four children
 * together. Nothing is written before the walk is over: a list without room is left to the translated routine. */
typedef struct {
    W f[8], size[16], k[3];                         /* the area; box sizes by level; 0.5, 0, origin x and z in o */
    W o[2];
    double diag;
    int planes;
    uint32_t n, node[1024];
} View;
static void view_test(const View *V, const uint32_t *place, int n, uint8_t *in, uint8_t *edge) {
    I64 at[8];
    W q[4];
    double dx[4], dz[4], r[4];
    const double half = V->k[0].f, zero = V->k[1].f, ox = V->o[0].f, oz = V->o[1].f;
    int i, j;
    for (i = 0; i < n; i++) {
        const uint32_t p = place[i], sh = (14u - (p >> 28)) & 31u;
        at[2 * i].i = (int64_t)((p & 0x3FFFu) >> sh);
        at[2 * i + 1].i = (int64_t)((p >> 14 & 0x3FFFu) >> sh);
    }
    THROUGH_MEM(at);
    for (i = 0; i < n; i++) {
        const double size = V->size[place[i] >> 28].f;
        const float lx = (float)((double)at[2 * i].i * size + ox), lz = (float)((double)at[2 * i + 1].i * size + oz);
        const float hx = (float)(size + lx), hz = (float)(size + lz);
        const double w = (double)hx - lx;
        const double ux = (double)(float)(((double)hx + lx) * half) - V->f[0].f, uz = (double)(float)(((double)hz + lz) * half) - V->f[1].f;
        r[i] = (float)((w < 0 ? -w : w) * V->diag);
        dx[i] = (float)ux; dz[i] = (float)uz;
        q[i].f = (float)(uz * dz[i] + dx[i] * dx[i]);
    }
    THROUGH_MEM(q);
    for (i = 0; i < n; i++) q[i].u = (uint32_t)((int32_t)q[i].u >> 1) + 0x1FC00000u;
    THROUGH_MEM(q);
    for (i = 0; i < n; i++) {
        in[i] = 1; edge[i] = 0;
        for (j = 0; j < V->planes && in[i]; j++) {
            const double v = j ? dz[i] * V->f[2 + 2 * j].f + dx[i] * V->f[1 + 2 * j].f : (double)q[i].f - V->f[2].f;
            if (v > zero) { if (v > r[i]) in[i] = 0; else edge[i] = 1; }
            else if (v > -r[i]) edge[i] = 1;
        }
        if ((place[i] & 0xF0000000u) > 0x80000000u) edge[i] = 0;
    }
}
static int view_walk(View *V, uint32_t node, int look, int depth) {     /* a node in view; 0: too much for it */
    uint32_t kid[4], place[4], k;
    uint8_t in[4], edge[4];
    int i, n = 0;
    if (LD16(node + 2)) { if (V->n >= 1024) return 0; V->node[V->n++] = node; }
    if (!(LD8(node) & 1)) return 1;
    if (depth > 16) return 0;
    for (i = 0; i < 4; i++) if ((k = LD32(node + 0x10 + 4 * i)) != 0) { kid[n] = k; place[n] = look ? LD32(k + 8) : 0; n++; }
    if (look) view_test(V, place, n, in, edge);
    for (i = 0; i < n; i++) if (!look || in[i]) if (!view_walk(V, kid[i], look && edge[i], depth + 1)) return 0;
    return 1;
}
int native_0047f400(Cpu *c) {
    static const uint16_t at[8] = { 0, 8, 0x9C, 0xAC, 0xB4, 0xBC, 0xC4, 0xC4 };
    const uint32_t self = ECX, sp = ESP, node = LD32(sp + 4), list = LD32(self + 0xA4), grid = LD32(LD32(0x628960u) + 0x10);
    const int look = LD8(sp + 8) != 0;
    const uint32_t cur = LD32(list + 4), room = (LD32(list + 8) - cur) >> 2;
    I64 g[1];
    View V;
    uint32_t i;
    V.n = 0;
    if (look) {
        uint32_t place = LD32(node + 8);
        uint8_t in, edge;
        for (i = 0; i < 8; i++) V.f[i].u = LD32(self + at[i]);
        for (i = 0; i < 16; i++) V.size[i].u = LD32(grid + 0x10 + 4 * i);
        V.k[0].u = LD32(0x5B23F0u); V.k[1].u = LD32(0x5B23F8u);
        V.o[0].u = LD32(grid + 4); V.o[1].u = LD32(grid + 12);
        g[0].i = (int64_t)LD64(0x5B47B0u);
        V.planes = LD8(self + 0xA8) ? 1 : 3;
        THROUGH_MEM(V); THROUGH_MEM(g);
        V.diag = g[0].d;
        view_test(&V, &place, 1, &in, &edge);
        if (in && !view_walk(&V, node, edge, 0)) return 0;
    } else if (!view_walk(&V, node, 0, 0)) return 0;
    if (V.n && (!cur || V.n > room)) return 0;
    for (i = 0; i < V.n; i++) ST32(cur + 4 * i, V.node[i]);
    if (V.n) ST32(list + 4, cur + 4 * V.n);
    ESP = sp + 12;
    return 1;
}

/* 0x53A6C0 (matrix, n): its determinant, along the first row; the rows are four words apart whatever n is. The
 * game calls itself for the smaller ones and copies each of them; here they are picked by column numbers.
 * Every sum is rounded to a float, as there. */
static inline double det2(const W *p, const W *q, int a, int b) {
    const float s = (float)((double)q[b].f * p[a].f + 0.0);
    return (float)((double)q[a].f * p[b].f * -1.0 + s);
}
static double det3(const W m[4][4], int a, int b, int d) {      /* rows 1 to 3 */
    float s = (float)(det2(m[2], m[3], b, d) * m[1][a].f + 0.0);
    s = (float)(det2(m[2], m[3], a, d) * m[1][b].f * -1.0 + s);
    return (float)(det2(m[2], m[3], a, b) * m[1][d].f + s);
}
int native_0053a6c0(Cpu *c) {
    const uint32_t sp = ESP, p = LD32(sp + 4), n = LD32(sp + 8);
    W m[4][4];
    double r;
    uint32_t i, k;
    if (n < 2 || n > 4) return 0;
    for (i = 0; i < n; i++) for (k = 0; k < n; k++) m[4 - n + i][k].u = LD32(p + 16 * i + 4 * k);
    THROUGH_MEM(m);
    if (n == 2) r = det2(m[2], m[3], 0, 1);
    else if (n == 3) r = det3(m, 0, 1, 2);
    else {
        float s = (float)(det3(m, 1, 2, 3) * m[0][0].f + 0.0);
        s = (float)(det3(m, 0, 2, 3) * m[0][1].f * -1.0 + s);
        s = (float)(det3(m, 0, 1, 3) * m[0][2].f + s);
        r = (float)(det3(m, 0, 1, 2) * m[0][3].f * -1.0 + s);
    }
    FPUSH(c, r);
    EAX = p + 4 * n; ECX = 1; EDX = sp - 0x40u - 0x68u * (n - 2u);       /* as its innermost call leaves them */
    ESP = sp + 4;
    return 1;
}
/* 0x532910 (a, b): the product of two vectors, a . b. */
int native_00532910(Cpu *c) {
    const uint32_t sp = ESP, a = LD32(sp + 4), b = LD32(sp + 8);
    W v[6];
    uint32_t i;
    for (i = 0; i < 3; i++) { v[i].u = LD32(a + 4 * i); v[3 + i].u = LD32(b + 4 * i); }
    THROUGH_MEM(v);
    FPUSH(c, (double)v[0].f * v[3].f + (double)v[1].f * v[4].f + (double)v[2].f * v[5].f);
    EAX = a; ECX = a; EDX = b;
    ESP = sp + 4;
    return 1;
}

/* ---- clipping a triangle ------------------------------------------------------------------------------
 * 0x54C030 (three vertex numbers, planes, k, vertices, colour?, second colour?, texture?, second texture?, near,
 * far, where the result goes, its count): one plane after the other (near, far, y < kz, -y < kz, -x < kz,
 * x < kz), from one of the buffers 0x6BC400 and 0x6BC540 to the other. The buffers are kept as the game
 * leaves them, words it does not write included; its scratch at 0x6BC900 is not. */
typedef struct { double add[3]; int col, spec, uv; } ClipK;
static uint32_t clip_mix(uint32_t e, uint32_t p, double t, const ClipK *K) {        /* colours: p + (e - p) t, by channel */
    W r[4];
    I64 v[4];
    int i;
    v[0].i = (int64_t)(int32_t)((e >> 24) - (p >> 24));
    v[1].i = (int64_t)(int32_t)((e & 0xFF0000u) - (p & 0xFF0000u));
    v[2].i = (int64_t)(int32_t)((e & 0xFF00u) - (p & 0xFF00u));
    v[3].i = (int64_t)(int32_t)((e & 0xFFu) - (p & 0xFFu));
    THROUGH_MEM(v);
    for (i = 0; i < 4; i++) r[i].f = (float)((double)v[i].i * t + K->add[i == 3 ? 0 : i]);
    THROUGH_MEM(r);
    return ((p >> 24) + r[0].u) << 24 | (((p >> 16 & 0xFFu) + r[1].u) & 0xFFu) << 16 | (((p >> 8 & 0xFFu) + r[2].u) & 0xFFu) << 8 | (((p & 0xFFu) + r[3].u) & 0xFFu);
}
int native_0054c030(Cpu *c) {
    HOT(HS_CLIP, 1);
    enum { MAXV = 10 };
    const uint32_t sp = ESP, base = LD32(sp + 0x18), planes = LD32(sp + 0x10), pout = LD32(sp + 0x34), pcount = LD32(sp + 0x38);
    W poly[2][MAXV][8], a[8];
    ClipK K;
    double k, lim[2], one;
    uint32_t i, j, n = 3, side = 0, pl;             /* side: which buffer holds the polygon */
    if (LD32(sp + 0x28)) return 0;                  /* a second texture's coordinates do not fit the 32 bytes */
    for (i = 0; i < 3; i++) if (!apart(base + 32 * LD32(sp + 4 + 4 * i), 32, 0x6BC400u, 0x510)) return 0;
    if (!apart(pout, 4, 0x6BC400u, 0x510) || !apart(pcount, 4, 0x6BC400u, 0x510)) return 0;
    K.col = LD32(sp + 0x1C) != 0; K.spec = LD32(sp + 0x20) != 0; K.uv = LD32(sp + 0x24) != 0;
    a[0].u = LD32(sp + 0x14); a[1].u = LD32(sp + 0x2C); a[2].u = LD32(sp + 0x30); a[3].u = LD32(0x5B24A8u);
    a[4].u = LD32(0x5DED80u); a[5].u = LD32(0x5DED7Cu); a[6].u = LD32(0x5DED78u);
    for (i = 0; i < 3; i++) {
        const uint32_t v = base + 32 * LD32(sp + 4 + 4 * i);
        for (j = 0; j < 8; j++) { const uint32_t w = LD32(v + 4 * j); poly[0][i][j].u = w; ST32(0x6BC400u + 32 * i + 4 * j, w); }
    }
    THROUGH_MEM(a); THROUGH_MEM(poly);
    k = a[0].f; lim[0] = a[1].f; lim[1] = a[2].f; one = a[3].f;
    K.add[0] = a[4].f; K.add[1] = a[5].f; K.add[2] = a[6].f;
    for (pl = 0; pl < 6 && n; pl++) {
        W (*s)[8] = poly[side], (*o)[8] = poly[side ^ 1];
        const uint32_t dst = side ? 0x6BC400u : 0x6BC540u;
        const int ax = pl >= 4 ? 0 : 1;             /* the coordinate a side plane bounds */
        uint32_t m = 0, prev = n - 1;
        if (!(planes >> pl & 1)) continue;
        for (i = 0; i < n; prev = i++) {
            const W *e = s[i], *p = s[prev];
            double A, B, Ap, Bp;                    /* inside: A > B */
            int in, cut;
            switch (pl) {
            case 0: A = e[2].f; B = lim[0]; Ap = p[2].f; Bp = lim[0]; break;
            case 1: A = lim[1]; B = e[2].f; Ap = lim[1]; Bp = p[2].f; break;
            case 2: case 5: A = k * e[2].f; B = e[ax].f; Ap = k * p[2].f; Bp = p[ax].f; break;
            default: A = k * e[2].f; B = -(double)e[ax].f; Ap = k * p[2].f; Bp = -(double)p[ax].f; break;
            }
            /* what is not a number: planes 1, 3 and 4 take it as inside, the others as outside; the one
             * before it is taken as on the other side only where the game's test says so */
            if (pl == 1 || pl == 3 || pl == 4) {
                in = !(B >= A); cut = in ? Bp > Ap : (B > A || !(B <= A)) && !(Bp >= Ap);
            } else {
                in = A > B; cut = in ? !(Ap >= Bp) : !(A >= B) && Ap > Bp;
            }
            if (cut) {
                W *r = o[m];
                double t;
                if (m >= MAXV) return 0;
                if (pl < 2) {
                    t = (float)((lim[pl] - p[2].f) / ((double)e[2].f - p[2].f));
                    r[2].u = LD32(sp + (pl ? 0x30 : 0x2C));
                    r[3].f = (float)(one / lim[pl]);
                    r[0].f = (float)(((double)e[0].f - p[0].f) * t + p[0].f);
                    r[1].f = (float)(((double)e[1].f - p[1].f) * t + p[1].f);
                } else {
                    const double dz = (double)e[2].f - p[2].f;
                    double z;
                    float zf;
                    if (pl == 2 || pl == 5) t = (float)((Ap - p[ax].f) / (((double)e[ax].f - p[ax].f) - dz * k));
                    else t = (float)((Ap + p[ax].f) / (((double)p[2].f - e[2].f) * k + ((double)p[ax].f - e[ax].f)));
                    z = dz * t + p[2].f;
                    zf = (float)z;
                    r[2].f = zf;
                    r[3].f = (float)(one / z);
                    r[ax].f = (float)(pl == 2 || pl == 5 ? k * zf : -(k * zf));
                    r[ax ^ 1].f = (float)(((double)e[ax ^ 1].f - p[ax ^ 1].f) * t + p[ax ^ 1].f);
                }
                r[4].u = K.col ? clip_mix(e[4].u, p[4].u, t, &K) : LD32(dst + 32 * m + 16);
                r[5].u = K.spec ? clip_mix(e[5].u, p[5].u, t, &K) : LD32(dst + 32 * m + 20);
                if (K.uv) {
                    r[6].f = (float)(((double)e[6].f - p[6].f) * t + p[6].f);
                    r[7].f = (float)(((double)e[7].f - p[7].f) * t + p[7].f);
                } else { r[6].u = LD32(dst + 32 * m + 24); r[7].u = LD32(dst + 32 * m + 28); }
                m++;
            }
            if (in || (pl == 1 || pl == 3 || pl == 4 ? B == A : A == B)) {
                if (m >= MAXV) return 0;
                memcpy(o[m++], e, 32);
            }
        }
        THROUGH_MEM(poly);
        for (i = 0; i < m; i++) for (j = 0; j < 8; j++) ST32(dst + 32 * i + 4 * j, o[i][j].u);
        n = m; side ^= 1;
    }
    ST32(pout, side ? 0x6BC540u : 0x6BC400u);
    ST32(pcount, n);
    ESP = sp + 4;
    return 1;
}

/* 0x53E2E0 (font, text): the number of characters before the terminator; the text argument is left past it. */
int native_0053e2e0(Cpu *c) {
    const uint32_t reader = LD32(LD32(ESP + 4) + 0x30);
    uint32_t s = LD32(ESP + 8), n = 0;
    if (reader == 0x573AB0u) while (LD8(s++)) n++;
    else if (reader == 0x573A90u) { while (LD16(s)) { s += 2; n++; } s += 2; }
    else return 0;
    ST32(ESP + 8, s);
    EAX = n;
    ESP += 4;
    return 1;
}

/* 0x53ECE0 (font, text, left, top, width, height; the last four may be 0): a text's box, from its laid-out
 * vertices. The game keeps the four running bounds in memory; here they stay in registers. */
int native_0053ece0(Cpu *c) {
    const uint32_t sp = ESP, font = LD32(sp + 4), text = LD32(sp + 8);
    uint32_t res[4], old, t, n, v, k, i;
    W q[8][2], e[2], lim[2], o[4];
    double minx = 10000.0, miny = 10000.0, maxx = -10000.0, maxy = -10000.0;
    for (k = 0; k < 4; k++) res[k] = LD32(sp + 12 + 4 * k);
    lim[0].u = LD32(0x5B2764u); lim[1].u = LD32(0x5B2760u);
    if (LD8(text)) {
        ESP = sp - 0x20;
        old = call2(c, 0x53E9C0u, font, 6, 0, 2);
        call2(c, 0x53E5C0u, font, 6, 0, 3);
        PUSH32(c, text);
        t = call2(c, 0x53E360u, font, 0, 0, 3);
        ESP += 4;
        call2(c, 0x53E5C0u, font, 6, old, 3);
        n = LD32(t + 4); v = LD32(t + 8);
        for (i = (int32_t)n > 0 ? n : 0; i; i -= k) {
            const uint32_t g = i < 8 ? i : 8;
            for (k = 0; k < g; k++, v += 0x20) { q[k][0].u = LD32(v); q[k][1].u = LD32(v + 4); }
            THROUGH_MEM(q);
            for (k = 0; k < g; k++) {           /* the comparisons as written, for what is not a number */
                const double x = q[k][0].f, y = q[k][1].f;
                if (!(x > minx)) minx = x;
                if (!(y > miny)) miny = y;
                if (!(maxx > x)) maxx = x;
                if (y >= maxy) maxy = y;
            }
        }
        e[0].u = LD32(t + 0x18); e[1].u = LD32(t + 0x1C);
        THROUGH_MEM(e);
        if (!(maxx > e[0].f)) maxx = e[0].f;
        if (!(e[1].f > minx)) minx = e[1].f;
        call2(c, 0x53E540u, t, 0, 0, 1);
        ESP = sp;
        THROUGH_MEM(lim);
        if (!(minx < lim[0].f || minx > lim[0].f)) minx = 0;
    } else { THROUGH_MEM(lim); minx = 0; }
    if (!(miny < lim[0].f || miny > lim[0].f)) miny = 0;
    if (!(maxx < lim[1].f || maxx > lim[1].f)) maxx = 0;
    if (!(maxy < lim[1].f || maxy > lim[1].f)) maxy = 0;
    o[0].f = (float)minx; o[1].f = (float)miny; o[2].f = (float)(maxx - minx); o[3].f = (float)(maxy - miny);
    THROUGH_MEM(o);
    for (k = 0; k < 4; k++) if (res[k]) ST32(res[k], o[k].u);
    EAX = res[3];
    ESP = sp + 4;
    return 1;
}

/* 0x44A220 (this in ECX; key): a parameter's place in the list at this + 0x28, or -1: keys below 0x10000 are
 * places in it, others are looked up by halving (0x44C3F0). 0x44A580 (key, value, size) stores there. */
static uint32_t param_at(uint32_t self, uint32_t key) {
    const uint32_t base = LD32(self + 0x28);
    uint32_t p = base, end;
    int32_t n;
    if (key < 0x10000u) return LD32(base + key * 8 + 4);
    end = base + LD32(self + 0x18) * 8;
    for (n = (int32_t)(end - base) >> 3; n > 0;) {
        const int32_t h = n >> 1;
        if (LD32(p + (uint32_t)h * 8) < key) { p += (uint32_t)h * 8 + 8; n -= h + 1; } else n = h;
    }
    return p < end && LD32(p) == key ? LD32(p + 4) : 0xFFFFFFFFu;
}
int native_0044a220(Cpu *c) {
    EAX = param_at(ECX, LD32(ESP + 4));
    ESP += 8;
    return 1;
}
int native_0044a580(Cpu *c) {
    const uint32_t self = ECX, i = param_at(self, LD32(ESP + 4));
    if (i != 0xFFFFFFFFu) {
        const uint32_t value = LD32(ESP + 8), size = LD32(ESP + 12), t = LD32(self + 0x2C) + i * 8;
        ST32(t, size); ST32(t + 4, value);
    }
    EAX = i;
    ESP += 16;
    return 1;
}

/* ---- small blocks of memory -----------------------------------------------------------------------------
 * The game's containers get blocks of up to 256 bytes from lists by size (in steps of 8), a set of lists for
 * each of two uses, each set under a lock: a lock's address, then from +0xC the lists' heads; a free block's
 * next is at its +4. A menu page builds its controls from some 300,000 of these. The lock is taken and given
 * back within the routine, so with nobody holding it there is nothing to do for it; an empty list, a larger
 * block, a lock that is held (or the mixing thread, whose locks are noted) goes to the translated routine. */
int rt_mixing(Cpu *c);                      /* sched.c */
static uint32_t small_list(Cpu *c, uint32_t size, uint32_t use) {       /* where the list's head is, 0: not here */
    const uint32_t set = LD32(0x5E4FE8u) - 140 * use + 0x28;
    if (size - 1 >= 0x100 || LD32(LD32(set) + 12) || rt_mixing(c)) return 0;
    return set + 0xC + (size - 1) / 8 * 4;
}
static uint32_t small_take(Cpu *c, uint32_t size, uint32_t use) {
    const uint32_t l = small_list(c, size, use), p = l ? LD32(l) : 0;
    if (p) ST32(l, LD32(p + 4));
    return p;
}
static int small_give(Cpu *c, uint32_t p, uint32_t size, uint32_t use) {
    const uint32_t l = small_list(c, size, use);
    if (!l) return 0;
    ST32(p + 4, LD32(l)); ST32(l, p);
    return 1;
}
int native_004211d0(Cpu *c) {               /* (size, use): a block */
    const uint32_t p = small_take(c, LD32(ESP + 4), LD32(ESP + 8));
    if (!p) return 0;
    EAX = p; ESP += 4;
    return 1;
}
int native_004237d0(Cpu *c) {               /* (block, size, use): back to its list */
    if (!small_give(c, LD32(ESP + 4), LD32(ESP + 8), LD32(ESP + 12))) return 0;
    ESP += 4;
    return 1;
}
int native_00429840(Cpu *c) {               /* a string (this in ECX: begin, end, end of the block) gives its block back */
    const uint32_t p = LD32(ECX), size = LD32(ECX + 8) - p;
    if (p && size && !small_give(c, p, size, 0)) return 0;
    ESP += 4;
    return 1;
}
int native_00403520(Cpu *c) {               /* (size): a string (ECX) gets a block of that size */
    const uint32_t s = ECX, n = LD32(ESP + 4), p = small_take(c, n, 0);
    if (!p) return 0;
    ST32(s, p); ST32(s + 4, p); ST32(s + 8, p + n);
    EAX = p + n; ESP += 8;
    return 1;
}
int native_00403470(Cpu *c) {               /* (unused, size): the same, a new string */
    const uint32_t s = ECX, n = LD32(ESP + 8), p = small_take(c, n, 0);
    if (!p) return 0;
    ST32(s, p); ST32(s + 4, p); ST32(s + 8, p + n);
    EAX = s; ESP += 12;
    return 1;
}
