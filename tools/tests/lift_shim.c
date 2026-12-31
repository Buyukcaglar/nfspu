/* Host side of tools/tests/lift_check.py: the lifted program as a DLL, one function run at a time. */
#include <setjmp.h>
#include <stdint.h>
#include <string.h>

#include "x86.h"
#include "x86_module.h"

extern const X86Module nfs5_module;
uint8_t *x86_mem;
X86Fn *x86_imports;
volatile int x86_prof_on, x86_enter_all = 1;
int x86_det;
unsigned int x86_trace_ring[64], x86_trace_pos;
static jmp_buf g_jb;
static uint32_t g_left, g_trap;
static const char *g_what;

static void stop(int code) { longjmp(g_jb, code); }
void x86_det_tick(Cpu *c) { (void)c; }
void x86_prof_ret(Cpu *c) { (void)c; }
void x86_preserve_fail(Cpu *c, uint32_t m) { (void)c; g_trap = m; stop(5); }
void x86_enter_slow(Cpu *c, unsigned int a) { (void)c; (void)a; if (!g_left--) stop(3); }
void x86_trace_enter(Cpu *c, unsigned int a) { x86_enter_slow(c, a); }
void x86_trap(Cpu *c, uint32_t a, const char *what) { (void)c; g_trap = a; g_what = what; stop(2); }
void x86_rdtsc(Cpu *c) { (void)c; stop(4); }
void x86_cpuid(Cpu *c) { (void)c; stop(4); }
void x86_icall(Cpu *c, uint32_t t) {
    const X86Module *m = &nfs5_module;
    uint32_t lo = 0, hi = m->nfuncs;
    while (lo < hi) { uint32_t k = (lo + hi) / 2; if (m->funcs[k].addr < t) lo = k + 1; else hi = k; }
    if (lo < m->nfuncs && m->funcs[lo].addr == t) { m->funcs[lo].fn(c); return; }
    g_trap = t;
    stop(6);
}
/* a free lock, taken and given back: nothing to do; the other imports have no place here */
static void imp_lock(Cpu *c) { c->r[4] += 8; }
static void imp_none(Cpu *c) { (void)c; stop(6); }
static void imports_init(void) {
    static X86Fn t[1024];
    uint32_t i;
    if (x86_imports) return;
    for (i = 0; i < 1024; i++) t[i] = imp_none;
    for (i = 0; i < nfs5_module.nimports && i < 1024; i++)
        if (!strcmp(nfs5_module.imports[i].name, "EnterCriticalSection") || !strcmp(nfs5_module.imports[i].name, "LeaveCriticalSection")) t[i] = imp_lock;
    x86_imports = t;
}
__declspec(dllexport) uint32_t check_count(void) { return nfs5_module.nfuncs; }
__declspec(dllexport) uint32_t check_addr(uint32_t i) { return nfs5_module.funcs[i].addr; }
__declspec(dllexport) const char *check_what(uint32_t *at) { *at = g_trap; return g_what ? g_what : ""; }
/* 0 returned; 2 trap, 3 too long, 4 rdtsc or cpuid, 5 preserve proof, 6 call outside the program */
__declspec(dllexport) int check_run(uint8_t *mem, uint32_t addr, uint32_t *r, uint32_t fs, double *st, uint32_t *top) {
    static Cpu c;
    int k;
    imports_init();
    x86_mem = mem;
    memset(&c, 0, sizeof c);
    memcpy(c.r, r, 32);
    c.fs_base = fs;
    x87_fninit(&c);
    c.fcw = 0x27F;
    g_left = 200000;
    if ((k = setjmp(g_jb)) != 0) return k;
    x86_icall(&c, addr);
    memcpy(r, c.r, 32);
    *top = c.ftop & 7;
    *st = c.st[c.ftop & 7];
    return 0;
}
