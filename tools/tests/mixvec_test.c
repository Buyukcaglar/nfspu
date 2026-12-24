/* mixvec.h against the scalar loops of native.c: largest difference in units of a 16-bit sample.
 *   gcc -O2 -I src/runtime tools/tests/mixvec_test.c -o mixvec_test && ./mixvec_test */
#include "mixvec.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define W(u) __builtin_bswap32(u)
#else
#define W(u) (u)
#endif
static float rd(const uint8_t *p) { uint32_t u; float f; memcpy(&u, p, 4); u = W(u); memcpy(&f, &u, 4); return f; }
static void wr(uint8_t *p, float f) { uint32_t u; memcpy(&u, &f, 4); u = W(u); memcpy(p, &u, 4); }
static uint8_t S[80000] __attribute__((aligned(16))), A[8192] __attribute__((aligned(16))), B[8192] __attribute__((aligned(16)));
int main(void) {
    double worst[2] = {0, 0}, d;
    int r, k, bad = 0;
    srand(5);
    for (r = 0; r < 20000; r++) {
        int n = 4 * (1 + rand() % 60), off = 4 * (rand() % 4) + 64;
        float g = (float)(rand() % 2000) / 1000.0f;
        uint8_t gb[32] __attribute__((aligned(16)));
        for (k = 0; k < 4; k++) wr(gb + 4 * k, g);
        for (k = 0; k < 20000 && (r % 100) == 0; k++) wr(S + 4 * k, (float)(rand() % 65536 - 32768));
        for (k = 0; k < n + 8; k++) { wr(A + 4 * k, (float)(rand() % 65536 - 32768)); memcpy(B + 4 * k, A + 4 * k, 4); }
        if (r & 1) {
            mv_mix(A + 16, S + off, mv_ld(gb), n);
            for (k = 0; k < n; k++) wr(B + 16 + 4 * k, (float)((double)rd(S + off + 4 * k) * g + rd(B + 16 + 4 * k)));
        } else {
            uint32_t step = (uint32_t)(rand() % 0x30000), i0 = 1 + rand() % 50, f0 = (uint32_t)rand() & 0xFFFF, i = i0, f = f0;
            const double c = (double)0.000015258f;
            mv_resample(A + 16, S + off, &i0, &f0, step, n);
            for (k = 0; k < n; k++) {
                const uint8_t *a = S + off + 4 * i;
                double t = f * c, t2 = t * t, sm = rd(a - 4), s0 = rd(a), s1 = rd(a + 4), s2 = rd(a + 8);
                double v = ((s0 - s1) * 3.0 - sm + s2) * 0.5 * (t2 * t);
                v += ((s1 + s1 + sm) - (s0 * 5.0 + s2) * 0.5) * t2; v += (s1 - sm) * 0.5 * t; v += s0;
                f += step; i += f >> 16; f &= 0xFFFF;
                wr(B + 16 + 4 * k, (float)v);
            }
            if (i != i0 || f != f0) bad++;
        }
        for (k = 0; k < n + 8; k++) {
            d = fabs((double)rd(A + 4 * k) - rd(B + 4 * k));
            if (d > worst[r & 1]) worst[r & 1] = d;
            if ((k < 4 || k >= n + 4) && d != 0) bad++;
        }
    }
    printf("resample: largest difference %g, mix: %g (samples are +-32768); position or bounds errors: %d\n", worst[0], worst[1], bad);
    return bad || worst[0] > 1.0 || worst[1] > 0.01;
}
