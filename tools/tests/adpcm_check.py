"""The sound decoder's two forms in native.c (0x59A5A0: the PS3's, grouped, and the plain one) against each other,
bit for bit, on random blocks. Both are cut out of the source, so this tests what is built.

  python tools/tests/adpcm_check.py [GCC]"""
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HEAD = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t M[2][0x4000];
static uint8_t *m;
static uint32_t LD32(uint32_t a) { uint32_t v; memcpy(&v, m + a, 4); return v; }
static void ST32(uint32_t a, uint32_t v) { memcpy(m + a, &v, 4); }
static double LDF32(uint32_t a) { float f; memcpy(&f, m + a, 4); return f; }
static void STF32(uint32_t a, float f) { memcpy(m + a, &f, 4); }
#define LD8(a) m[a]
'''
MAIN = r'''
static void setf(uint32_t a, double v) { float f = (float)v; memcpy(M[0] + a, &f, 4); }
int main(void) {
    static const double A[4] = {0, 0.9375, 1.796875, 1.53125}, B[4] = {0, 0, -0.8125, -0.859375};
    int t, k, bad = 0, loud = 0;
    srand(7);
    for (t = 0; t < 200000; t++) {
        const int real = t & 1, f = rand() & 3, shift = rand() % 13;
        const double a = real ? A[f] : rand() / 9000.0 - 1.8, b = real ? B[f] : rand() / 9000.0 - 1.8;
        for (k = 0; k < 16; k++) setf(0x100 + 4 * k, real ? (double)((int32_t)((uint32_t)k << 28) >> (shift + 8)) / 256.0 : rand() - 16000.5);
        for (k = 0; k < 2; k++) setf(0x1000 - 8 + 4 * k, (rand() % 65536 - 32768) * (real ? 1.0 : 1e-3));
        for (k = 0; k < 15; k++) M[0][0x200 + k] = (uint8_t)(rand() >> 3);
        memset(M[0] + 0x1000, 0x55, 256);
        memcpy(M[1], M[0], sizeof M[0]);
        m = M[0]; grouped(0x200, 0x1000, 0x100, (float)a, (float)b);
        m = M[1]; plain(0x200, 0x1000, 0x100, (float)a, (float)b);
        bad += memcmp(M[0], M[1], sizeof M[0]) != 0;
        loud += LDF32(0x1000 + 108) != 0;
    }
    printf("sound decoder: %d blocks, %d differ (%d end on a sample other than 0)\n", t, bad, loud);
    return bad != 0;
}
'''


def main():
    src = open(os.path.join(ROOT, 'src/runtime/native.c'), encoding='utf-8').read()
    body = src[src.index('int native_0059a5a0(Cpu *c) {'):]
    new, old = re.search(r'#ifdef __PPU__\n(.*?)#else\n(.*?)#endif', body, re.S).groups()
    sig = 'static __attribute__((noinline)) void %s(uint32_t in, uint32_t out, uint32_t tab, double a, double b) {\n    uint32_t i;\n%s}\n'
    with tempfile.TemporaryDirectory() as d:
        c, exe = os.path.join(d, 'adpcm.c'), os.path.join(d, 'adpcm.exe')
        open(c, 'w').write(HEAD + sig % ('grouped', new) + sig % ('plain', old) + MAIN)
        subprocess.run([sys.argv[1] if len(sys.argv) > 1 else 'gcc', '-O2', '-ffp-contract=off', '-fno-strict-aliasing', c, '-o', exe], check=True)
        return subprocess.run([exe]).returncode


if __name__ == '__main__':
    sys.exit(main())
