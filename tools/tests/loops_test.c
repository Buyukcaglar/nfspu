/* native_fast.c's loop helpers against the original instructions, one by one on a small x87 stack.
 * gcc -O1 -fno-strict-aliasing -fwrapv -ffp-contract=off -Isrc/x86 tools/tests/loops_test.c src/runtime/native_fast.c src/x86/x86.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x86.h"
uint8_t *x86_mem; X86Fn *x86_imports; volatile int x86_prof_on, x86_enter_all; int x86_det; unsigned x86_trace_ring[64], x86_trace_pos;
void x86_det_tick(Cpu *c) { (void)c; } void x86_prof_ret(Cpu *c) { (void)c; } void x86_enter_slow(Cpu *c, unsigned a) { (void)c; (void)a; }
void x86_trap(Cpu *c, uint32_t a, const char *w) { (void)c; (void)a; (void)w; } void x86_rdtsc(Cpu *c) { (void)c; } void x86_cpuid(Cpu *c) { (void)c; }
void x86_icall(Cpu *c, uint32_t t) { (void)c; (void)t; }
static double st[8]; static int sp;
static double rd(uint32_t a) { union { uint32_t u; float f; } w; w.u = LD32(a); return w.f; }
static void wr(uint32_t a, double v) { union { uint32_t u; float f; } w; w.f = (float)v; ST32(a, w.u); }
#define fld(a) (st[++sp] = rd(a))
#define fmul(a) (st[sp] *= rd(a))
#define fadd(a) (st[sp] += rd(a))
#define fxch(i) do { double t_ = st[sp]; st[sp] = st[sp - (i)]; st[sp - (i)] = t_; } while (0)
#define fstp(a) wr(a, st[sp--])
static void xform(uint32_t A, uint32_t B, uint32_t G, uint32_t esi, uint32_t edi, uint32_t edx, uint32_t ecx) {
    do {
        fld(esi); fmul(A); fld(esi + 8); fmul(A + 8); fld(esi + 4); fmul(A + 4); fxch(2); fmul(esi + 12); fxch(1);
        fadd(B + 8); fxch(2); fmul(esi + 12); fxch(1); fadd(B); fxch(2); fmul(esi + 12); fxch(1); fadd(B + 4);
        fxch(1); fadd(G); fxch(2); fstp(edi); fstp(edi + 4); fstp(edi + 8);
        esi += edx; edi += edx; ecx -= 1;
    } while (!(ecx >> 31));
}
static void pick(uint32_t ebp, uint32_t esi, uint32_t edx, uint32_t ebx, uint32_t edi) {
    uint32_t eax, ecx;
    goto in;
again: esi = LD32(ebp - 0x10);
in: esi += 4; eax = LD8(edx); ST32(ebp - 0x10, esi); edx++; ecx = LD32(ebx + eax * 4); eax <<= 4; ST32(esi - 4, ecx);
    ecx = LD32(ebp - 8); eax += edi; esi = LD32(eax); ST32(ecx, esi); esi = LD32(eax + 4); ST32(ecx + 4, esi); esi = LD32(eax + 8); ST32(ecx + 8, esi);
    esi = LD32(ebp - 8); eax = LD32(eax + 12); ST32(ecx + 12, eax); ecx = LD32(ebp - 0x14); eax = LD32(ebp + 8); esi += ecx;
    ST32(ebp - 8, esi);
    if (edx < eax) goto again;
}
int native_0053c490(Cpu *), native_0053c530(Cpu *), native_0053c5d0(Cpu *);
static Cpu cpu;
static void call4(int (*f)(Cpu *), uint32_t *esp, uint32_t x, uint32_t y, uint32_t z) {     /* the arguments stay, as in the game's loop */
    *esp -= 20; ST32(*esp, 0); ST32(*esp + 4, 1); ST32(*esp + 8, x); ST32(*esp + 12, y); ST32(*esp + 16, z);
    cpu.r[4] = *esp;
    if (!f(&cpu)) printf("a routine declined\n");
    *esp += 4;
}
static void blend(uint32_t F, uint32_t esi, uint32_t edi, uint32_t ebp, uint32_t ebx) {
    do {
        uint32_t esp = F;
        call4(native_0053c530, &esp, edi + esi, esi, F + 0x30);
        call4(native_0053c5d0, &esp, F + 0x30, LD32(F + 0x28), F + 0x40);
        call4(native_0053c490, &esp, esi, F + 0x40, ebp);
        ST32(ebp + 12, 0x3f800000u);
        esi += 16; ebp += 16;
    } while (--ebx);
}
static uint32_t r32(void) { return (uint32_t)rand() << 17 ^ (uint32_t)rand() << 5 ^ (uint32_t)rand(); }
#define N 0x20000
int main(void) {
    static uint8_t a[N], b[N], m[N];
    int t, k, bad = 0, ran[2] = {0, 0}, left[2] = {0, 0};
    srand(5);
    for (t = 0; t < 40000; t++) {
        const int which = t & 1, n = 1 + rand() % (t % 7 ? 12 : 90);
        uint32_t src = 0x1000 + 4 * (rand() % 64), dst = rand() % 3 ? src : rand() % 4 ? 0x8000 + 4 * (rand() % 64) : src + 4 * (rand() % 40), step = rand() % 5 ? 32 : 16 + 4 * (rand() % 6);
        int ok;
        for (k = 0; k < 0x6000; k += 4) {
            union { uint32_t u; float f; } w;
            w.f = (float)((rand() % 20001 - 10000) * (rand() % 3 ? 0.01 : 3.7)); if (rand() % 50 == 0) w.u = r32();
            memcpy(m + 0x1000 + k, &w, 4);
        }
        x86_mem = m;
        for (k = 0; k < 0x100; k += 4) { union { uint32_t u; float f; } w; w.f = (float)((rand() % 2001 - 1000) * 0.013); memcpy(m + 0x10000 + k, &w, 4); }
        if (which) {
            const uint32_t bp = 0x10040;
            for (k = 0; k < n; k++) m[0x11000 + k] = (uint8_t)rand();
            ST32(bp + 8, 0x11000 + n); ST32(bp - 0x14, step); ST32(bp - 8, 0x14000);
            memcpy(a, m, N); memcpy(b, m, N);
            x86_mem = a; pick(bp, 0x12000, 0x11000, 0x1000, 0x2000);
            x86_mem = b; ok = x86_pick_loop(bp, 0x12000, 0x11000, 0x1000, 0x2000);
        } else {
            memcpy(a, m, N); memcpy(b, m, N);
            x86_mem = a; xform(0x10000, 0x10010, 0x10020, src, dst, step, (uint32_t)n - 1);
            x86_mem = b; ok = x86_xform_loop(0x10000, 0x10010, 0x10020, src, dst, step, (uint32_t)n - 1);
        }
        if (!ok) { left[which]++; continue; }
        ran[which]++;
        if (memcmp(a, b, N)) { if (!bad++) for (k = 0; k < N; k++) if (a[k] != b[k]) { printf("first: trial %d kind %d n %d at %x: %02x %02x\n", t, which, n, k, a[k], b[k]); break; } }
    }
    static uint8_t big[2][0x600000];        /* the three routines read 0.0 and 1.0 at 0x5B23F8 and 0x5B24A8 */
    for (k = 0; k < 2; k++) { x86_mem = big[k]; ST32(0x5B23F8, 0); ST32(0x5B24A8, 0x3f800000u); }
    for (t = 0, k = 0; t < 20000; t++) {
        const uint32_t n = 1 + (uint32_t)rand() % (t % 7 ? 12 : 90), F = 0x18000, src = 0x1000 + 4 * (uint32_t)(rand() % 64), to = 0x3000 + 4 * (uint32_t)(rand() % 64), out = 0x6000 + 4 * (uint32_t)(rand() % 64);
        uint32_t i;
        int ok;
        x86_mem = m;
        for (i = 0; i < 0x6000; i += 4) { union { uint32_t u; float f; } w; w.f = (float)((rand() % 20001 - 10000) * (rand() % 3 ? 0.01 : 3.7)); if (rand() % 500 == 0) w.f = 0; memcpy(m + 0x1000 + i, &w, 4); }
        for (i = 0; i < n; i++) { ST32(src + 16 * i + 12, 0x3f800000u); ST32(to + 16 * i + 12, t % 50 ? 0x3f800000u : 0x3f000000u); }
        { union { uint32_t u; float f; } w; w.f = (float)(rand() % 1001 / 1000.0); ST32(F + 0x28, w.u); }
        memcpy(big[0], m, N); memcpy(big[1], m, N);
        x86_mem = big[1]; ok = x86_blend_loop(F, src, to, out, n);
        if (!ok) { k++; continue; }
        x86_mem = big[0]; blend(F, src, to - src, out, n);
        for (i = 0; i < 2; i++) { memset(big[i] + F - 0x80, 0, 0x80); memset(big[i] + F + 0x30, 0, 0x20); }    /* its stack */
        bad += memcmp(big[0], big[1], N) != 0;
    }
    printf("blending loop: %d by the helper, %d left; ", 20000 - k, k);
    printf("vertex loop: %d by the helper, %d left; pick loop: %d, %d left; %d differ\n", ran[0], left[0], ran[1], left[1], bad);
    return bad != 0;
}
