/* Force-included into all lifted code: every guest function entry records itself for crash
 * reports and is a scheduling point for guest threads (runtime/sched.c). Required, not optional.
 * The common case is inline: one store into the trace ring and one test. Every 64th entry, or
 * every entry while a debug aid needs them (profiler, NFS5_WATCH), goes to x86_enter_slow. */
#ifndef X86_TRACE_H
#define X86_TRACE_H
struct Cpu;
#define X86_TRACE_N 64u
extern unsigned int x86_trace_ring[X86_TRACE_N];
extern unsigned int x86_trace_pos;
extern volatile int x86_enter_all;
void x86_enter_slow(struct Cpu *c, unsigned int addr);
void x86_trace_enter(struct Cpu *c, unsigned int addr);   /* the same, as a function (natives) */
#define X86_ENTER(a) do {                                                                  \
        unsigned int p_ = ++x86_trace_pos;                                                 \
        x86_trace_ring[p_ & (X86_TRACE_N - 1u)] = (a);                                     \
        if (__builtin_expect(x86_enter_all | !(p_ & 63u), 0)) x86_enter_slow(c, (a));      \
    } while (0)
/* Hooks at the entry of guest functions: the list of screen sizes on the PS3 (thrash.c, #8; on the PC for tests).
 * The address is a constant at each entry, so only these functions have a call. Functions whose ECX is a parameter
 * hand it over; the r_ecx here lets the others compile. */
/* The HUD's size as the menus and the race give it (native.c, #13). */
void rt_hud_size(unsigned int esp);
#define X86_ENTER_HUD(a) do { if (__builtin_constant_p(a) && (a) == 0x41e170u) rt_hud_size(r_esp); } while (0)
#if !defined(__vita__)
static const unsigned int r_ecx __attribute__((unused)) = 0;
void rt_list_text(struct Cpu *c, unsigned int ecx);
void rt_list_load(unsigned int ecx);
void rt_size_send(unsigned int ecx);
#define X86_ENTER_HOOK(a) do {                                                              \
        if (__builtin_constant_p(a) && (a) == 0x4b8b70u) { c->r[4] = r_esp; rt_list_text(c, r_ecx); } \
        if (__builtin_constant_p(a) && (a) == 0x4b8e00u) rt_list_load(r_ecx);               \
        if (__builtin_constant_p(a) && (a) == 0x4bc850u) rt_size_send(r_ecx);               \
        X86_ENTER_HUD(a);                                                                   \
    } while (0)
#else
#define X86_ENTER_HOOK(a) X86_ENTER_HUD(a)
#endif
/* The form for translated functions, whose ESP is a local. On the PS3 the entry is only a test of the
 * flag: a host thread sets it twice a millisecond (plat_ps3.c), which paces the scheduling points,
 * and the ring holds only the entries that took the slow path. */
#if defined(__PPU__) && !defined(X86_PROF_BUILD)
#ifdef X86_CODE_PF                      /* tools/ps3/codepf.py: a routine called a few times a frame asks for its next code lines */
static inline __attribute__((always_inline)) void x86_code_pf(int n) {
    unsigned long at;
    int k;
    __asm__ volatile("lis %0,0f@ha\n\taddi %0,%0,0f@l\n0:" : "=b"(at));
#if __GNUC__ >= 8
#pragma GCC unroll 8
#endif
    for (k = 1; k <= n; k++) __asm__ volatile("dcbt 0,%0" : : "r"(at + 128u * (unsigned long)k));
}
#include "nfs5_codepf.h"
#define X86_PF(a) X86_PF_##a
#else
#define X86_PF(a)
#endif
#define X86_ENTERR(a) do { X86_ENTER_HOOK(a); X86_PF(a) if (__builtin_expect(x86_enter_all, 0)) { c->r[4] = r_esp; x86_enter_paced(c, (a)); } } while (0)
void x86_enter_paced(struct Cpu *c, unsigned int addr);
#else
#define X86_ENTERR(a) do {                                                                 \
        X86_ENTER_HOOK(a);                                                                 \
        unsigned int p_ = ++x86_trace_pos;                                                 \
        x86_trace_ring[p_ & (X86_TRACE_N - 1u)] = (a);                                     \
        if (__builtin_expect(x86_enter_all | !(p_ & 63u), 0)) { c->r[4] = r_esp; x86_enter_slow(c, (a)); } \
    } while (0)
#endif
#endif
