/* native_fast.c as a DLL for native_fast_check.py: check_run as in lift_shim.c; -1: the native declined. */
#include <string.h>
#include "x86.h"
uint8_t *x86_mem;
X86Fn *x86_imports;
volatile int x86_prof_on, x86_enter_all;
int x86_det;
unsigned int x86_trace_ring[64], x86_trace_pos;
void x86_det_tick(Cpu *c) { (void)c; }
void x86_prof_ret(Cpu *c) { (void)c; }
void x86_enter_slow(Cpu *c, unsigned int a) { (void)c; (void)a; }
void x86_trap(Cpu *c, uint32_t a, const char *what) { (void)c; (void)a; (void)what; }
void x86_rdtsc(Cpu *c) { (void)c; }
void x86_cpuid(Cpu *c) { (void)c; }
static int (*g_run)(uint8_t *, uint32_t, uint32_t *, uint32_t, double *, uint32_t *);
__declspec(dllexport) void set_run(void *p) { g_run = p; }          /* the translated program's check_run, for what a native calls */
void x86_icall(Cpu *c, uint32_t t) { double st; uint32_t top; g_run(x86_mem, t, c->r, c->fs_base, &st, &top); }
int native_005b0730(Cpu *), native_0053d920(Cpu *), native_0053c490(Cpu *), native_0053c530(Cpu *), native_0053c5d0(Cpu *), native_0053dab0(Cpu *), native_005398b0(Cpu *),
    native_0053e2e0(Cpu *), native_0053ece0(Cpu *), native_0044a220(Cpu *), native_0044a580(Cpu *), native_0054c030(Cpu *), native_00488b50(Cpu *), native_00486090(Cpu *), native_005731e0(Cpu *), native_0047f310(Cpu *), native_0047f400(Cpu *), native_0053a6c0(Cpu *), native_00532910(Cpu *);
int native_004211d0(Cpu *), native_004237d0(Cpu *), native_00429840(Cpu *), native_00403520(Cpu *), native_00403470(Cpu *);
int rt_mixing(Cpu *c) { (void)c; return 0; }
__declspec(dllexport) int check_run(uint8_t *mem, uint32_t addr, uint32_t *r, uint32_t fs, double *st, uint32_t *top) {
    static Cpu c;
    int ok;
    x86_mem = mem;
    memset(&c, 0, sizeof c);
    memcpy(c.r, r, 32);
    c.fs_base = fs;
    x87_fninit(&c);
    c.fcw = 0x27F;
    ok = addr == 0x4211d0 ? native_004211d0(&c) : addr == 0x4237d0 ? native_004237d0(&c) : addr == 0x429840 ? native_00429840(&c) :
         addr == 0x403520 ? native_00403520(&c) : addr == 0x403470 ? native_00403470(&c) : addr == 0x5b0730 ? native_005b0730(&c) : addr == 0x53d920 ? native_0053d920(&c) : addr == 0x53c490 ? native_0053c490(&c) :
         addr == 0x53c530 ? native_0053c530(&c) : addr == 0x53dab0 ? native_0053dab0(&c) : addr == 0x5398b0 ? native_005398b0(&c) :
         addr == 0x53e2e0 ? native_0053e2e0(&c) : addr == 0x54c030 ? native_0054c030(&c) : addr == 0x488b50 ? native_00488b50(&c) : addr == 0x486090 ? native_00486090(&c) :
         addr == 0x5731e0 ? native_005731e0(&c) : addr == 0x47f310 ? native_0047f310(&c) : addr == 0x47f400 ? native_0047f400(&c) : addr == 0x53a6c0 ? native_0053a6c0(&c) : addr == 0x532910 ? native_00532910(&c) : addr == 0x53ece0 ? native_0053ece0(&c) : addr == 0x44a220 ? native_0044a220(&c) : addr == 0x44a580 ? native_0044a580(&c) : native_0053c5d0(&c);
    if (!ok) return -1;
    memcpy(r, c.r, 32);
    *top = c.ftop & 7;
    *st = *top ? c.st[*top] : 0;
    return 0;
}
