/* The Windows functions this game needs beyond those of the first port: what its Microsoft C runtime
 * calls at start, version and drive queries, the cursor, and small DLLs that have nothing behind them. */
#include <math.h>
#include <stdlib.h>
#include <time.h>

#include "input.h"
#include "plat.h"
#include "rt.h"

#define API(name) static void n_##name(Cpu *c)
#define FIXED(name, nargs, value) API(name) { API_TRACE(#name); RET(nargs, value); }

/* ---- C runtime start --------------------------------------------------------------- */
API(HeapCreate) { RET(3, 0x00020000u); }                    /* every heap is the one guest heap */
FIXED(HeapDestroy, 1, 1)
API(SetHandleCount) { RET(1, ARG(0)); }
API(GetEnvironmentStringsW) { RET(0, 0); }                  /* the runtime then takes the ANSI ones */
FIXED(FreeEnvironmentStringsW, 1, 1)
API(GetStartupInfoA) {
    uint32_t p = ARG(0);
    memset(X86_PTR(p), 0, 68);
    ST32(p, 68);
    RET(1, 0);
}
API(GetVersionExA) {                                        /* Windows XP, as GetVersion */
    uint32_t p = ARG(0);
    ST32(p + 4, 5); ST32(p + 8, 1); ST32(p + 12, 2600); ST32(p + 16, 2);
    ST8(p + 20, 0);
    RET(1, 1);
}

static uint32_t ctype1(uint32_t ch) {                       /* CT_CTYPE1 of a Latin-1 character */
    uint32_t t = 0;
    if ((ch >= 'A' && ch <= 'Z') || (ch >= 0xC0 && ch <= 0xDE && ch != 0xD7)) t |= 0x101;
    if ((ch >= 'a' && ch <= 'z') || (ch >= 0xDF && ch <= 0xFF && ch != 0xF7)) t |= 0x102;
    if (ch >= '0' && ch <= '9') t |= 4;
    if (ch == ' ' || (ch >= 9 && ch <= 13) || ch == 0xA0) t |= 8;
    if ((ch >= 33 && ch <= 47) || (ch >= 58 && ch <= 64) || (ch >= 91 && ch <= 96) || (ch >= 123 && ch <= 126) ||
        (ch >= 0xA1 && ch <= 0xBF) || ch == 0xD7 || ch == 0xF7) t |= 0x10;
    if (ch < 32 || (ch >= 127 && ch < 0xA0)) t |= 0x20;
    if (ch == ' ' || ch == 9 || ch == 0xA0) t |= 0x40;
    if ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')) t |= 0x80;
    return t;
}
static uint32_t change_case(uint32_t flags, uint32_t ch) {
    if ((flags & 0x100) && (ctype1(ch) & 1)) return ch + 32;                          /* LCMAP_LOWERCASE */
    if ((flags & 0x200) && (ctype1(ch) & 2) && ch != 0xDF && ch != 0xFF) return ch - 32;   /* LCMAP_UPPERCASE */
    return ch;
}
/* strings of 1 (A) or 2 (W) bytes a character */
static uint32_t ch_at(uint32_t p, uint32_t i, int wide) { return wide ? LD16(p + 2 * i) : LD8(p + i); }
static uint32_t str_len(uint32_t p, uint32_t n, int wide) {
    if ((int32_t)n >= 0) return n;
    for (n = 0; ch_at(p, n, wide); n++) {}
    return n + 1;
}
static uint32_t string_type(uint32_t type, uint32_t src, uint32_t n, uint32_t out, int wide) {
    uint32_t i;
    n = str_len(src, n, wide);
    for (i = 0; i < n; i++) ST16(out + 2 * i, type == 1 ? ctype1(ch_at(src, i, wide) & 0xFF) : 0);
    return 1;
}
static uint32_t lcmap(uint32_t flags, uint32_t src, uint32_t n, uint32_t dst, uint32_t room, int wide) {
    uint32_t i;
    n = str_len(src, n, wide);
    if (!room) return n;
    if (n > room) { rt_last_error(122); return 0; }
    for (i = 0; i < n; i++) {
        uint32_t ch = change_case(flags, ch_at(src, i, wide));
        if (wide) ST16(dst + 2 * i, ch); else ST8(dst + i, ch);
    }
    return n;
}
static uint32_t compare(uint32_t flags, uint32_t a, uint32_t na, uint32_t b, uint32_t nb, int wide) {
    uint32_t i;
    na = str_len(a, na, wide); nb = str_len(b, nb, wide);
    for (i = 0; i < na && i < nb; i++) {
        uint32_t x = ch_at(a, i, wide), y = ch_at(b, i, wide);
        if (flags & 1) { x = change_case(0x100, x); y = change_case(0x100, y); }      /* NORM_IGNORECASE */
        if (x != y) return x < y ? 1 : 3;
    }
    return na < nb ? 1 : na > nb ? 3 : 2;
}
API(GetStringTypeW) { RET(4, string_type(ARG(0), ARG(1), ARG(2), ARG(3), 1)); }
API(GetStringTypeA) { RET(5, string_type(ARG(1), ARG(2), ARG(3), ARG(4), 0)); }
API(LCMapStringW) { RET(6, lcmap(ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), 1)); }
API(LCMapStringA) { RET(6, lcmap(ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), 0)); }
API(CompareStringW) { RET(6, compare(ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), 1)); }
API(CompareStringA) { RET(6, compare(ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), 0)); }

/* ---- process ------------------------------------------------------------------------- */
API(RaiseException) { rt_fatal(c, "the program raised exception %08x", ARG(0)); }
API(RtlUnwind) { rt_fatal(c, "RtlUnwind: exception unwinding is not supported"); }
API(TerminateProcess) { rt_log("TerminateProcess(%u)", ARG(1)); if (rt_exit_hook) rt_exit_hook((int)ARG(1)); exit((int)ARG(1)); }
API(CreateProcessA) { rt_log("CreateProcessA(%s, %s) refused", ARG(0) ? gstr(ARG(0)) : "", ARG(1) ? gstr(ARG(1)) : ""); rt_last_error(2); RET(10, 0); }
FIXED(DisableThreadLibraryCalls, 1, 1)
API(VirtualProtect) { if (ARG(3)) ST32(ARG(3), 4); RET(4, 1); }
API(IsBadCodePtr) { RET(1, ARG(0) < 0x10000u); }
API(LocalFree) { if (ARG(0)) gfree(ARG(0)); RET(1, 0); }
API(FormatMessageA) {                                       /* flags, source, id, language, buffer, size, args */
    char s[64];
    uint32_t n = (uint32_t)snprintf(s, sizeof s, "Windows error %u", ARG(2));
    if (ARG(0) & 0x100) { uint32_t p = gstrdup(s); ST32(ARG(4), p); RET(7, n); }      /* ALLOCATE_BUFFER */
    if (n >= ARG(5)) RET(7, 0);
    memcpy(X86_PTR(ARG(4)), s, n + 1);
    RET(7, n);
}
API(InterlockedIncrement) { uint32_t v = LD32(ARG(0)) + 1; ST32(ARG(0), v); RET(1, v); }
API(InterlockedDecrement) { uint32_t v = LD32(ARG(0)) - 1; ST32(ARG(0), v); RET(1, v); }
API(OpenFileMappingA) {                 /* access, inherit, name: one the game made itself */
    void *m = named_find(H_MAPPING, ARG(2) ? gstr(ARG(2)) : NULL);
    API_TRACE("OpenFileMappingA(%s) -> %s", ARG(2) ? gstr(ARG(2)) : "", m ? "found" : "none");
    if (!m) { rt_last_error(2); RET(3, 0); }
    RET(3, handle_new(H_MAPPING, m));
}

/* ---- time ------------------------------------------------------------------------------ */
API(QueryPerformanceFrequency) { ST32(ARG(0), 1000000); ST32(ARG(0) + 4, 0); RET(1, 1); }
API(QueryPerformanceCounter) {
    uint64_t t;
    rt_yield(c);
    t = rt_fixclock ? (uint64_t)rt_guest_ms() * 1000u : plat_ticks_us();
    ST32(ARG(0), (uint32_t)t); ST32(ARG(0) + 4, (uint32_t)(t >> 32));
    RET(1, 1);
}
API(GetSystemTime) {
    uint32_t p = ARG(0);
    time_t t = x86_det ? (time_t)946728000 : time(NULL);
    struct tm *tm = gmtime(&t);
    ST16(p, (uint16_t)(tm->tm_year + 1900)); ST16(p + 2, (uint16_t)(tm->tm_mon + 1));
    ST16(p + 4, (uint16_t)tm->tm_wday); ST16(p + 6, (uint16_t)tm->tm_mday);
    ST16(p + 8, (uint16_t)tm->tm_hour); ST16(p + 10, (uint16_t)tm->tm_min);
    ST16(p + 12, (uint16_t)tm->tm_sec); ST16(p + 14, 0);
    RET(1, 0);
}

/* ---- drives: C: holds the game, D: is its disc (the same folder, win_kernel.c) ------------- */
static int drive_letter(uint32_t p) { int ch = p ? LD8(p) : 'c'; return ch >= 'A' && ch <= 'Z' ? ch + 32 : ch; }
API(GetDriveTypeA) { int d = drive_letter(ARG(0)); RET(1, d == 'c' ? 3 : d == 'd' ? 5 : 1); }
API(GetLogicalDrives) { RET(0, 4u | 8u); }
API(GetLogicalDriveStringsA) {
    static const char s[] = "C:\\\0D:\\\0";
    if (ARG(0) < sizeof s - 1) RET(2, sizeof s);
    memcpy(X86_PTR(ARG(1)), s, sizeof s);
    RET(2, sizeof s - 1);
}
API(GetVolumeInformationA) {                                /* root, name, size, serial, longest name, flags, fs name, size */
    const char *fs = drive_letter(ARG(0)) == 'd' ? "CDFS" : "FAT32";
    if (ARG(1) && ARG(2)) ST8(ARG(1), 0);
    if (ARG(3)) ST32(ARG(3), 0x4E465335u);
    if (ARG(4)) ST32(ARG(4), 255);
    if (ARG(5)) ST32(ARG(5), 6);
    if (ARG(6) && ARG(7) > strlen(fs)) memcpy(X86_PTR(ARG(6)), fs, strlen(fs) + 1);
    RET(8, 1);
}
API(GetShortPathNameA) {
    const char *s = gstr(ARG(0));
    uint32_t n = (uint32_t)strlen(s);
    if (n >= ARG(2)) RET(3, n + 1);
    memmove(X86_PTR(ARG(1)), s, n + 1);
    RET(3, n);
}
API(CopyFileA) {
    char a[1200], b[1200], buf[8192];
    FILE *in, *out;
    size_t n;
    if (!rt_host_path(gstr(ARG(0)), a, sizeof a) || !rt_host_path(gstr(ARG(1)), b, sizeof b)) RET(3, 0);
    if (ARG(2) && plat_is_dir(b) >= 0) { rt_last_error(80); RET(3, 0); }
    rt_host_path_w(gstr(ARG(1)), b, sizeof b, 0);
    if (!(in = fopen(a, "rb"))) { rt_last_error(2); RET(3, 0); }
    if (!(out = fopen(b, "wb"))) { fclose(in); rt_last_error(5); RET(3, 0); }
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
    fclose(in); fclose(out);
    RET(3, 1);
}

/* ---- windows, cursor --------------------------------------------------------------------- */
FIXED(ReleaseDC, 2, 1) FIXED(UnregisterClassA, 2, 1) FIXED(AdjustWindowRectEx, 4, 1) FIXED(ScreenToClient, 2, 1)
API(GetForegroundWindow) { RET(0, 0x00010020u); }           /* the game's first window (win_user.c) */
API(GetCursorPos) {
    float u, v;
    static int32_t x, y;
    if (input_mouse_pos(&u, &v)) { x = (int32_t)(u * (float)rt_screen_w); y = (int32_t)(v * (float)rt_screen_h); }
    ST32(ARG(0), (uint32_t)x); ST32(ARG(0) + 4, (uint32_t)y);
    RET(1, 1);
}
API(GetWindowRect) { uint32_t p = ARG(1); ST32(p, 0); ST32(p + 4, 0); ST32(p + 8, rt_screen_w); ST32(p + 12, rt_screen_h); RET(2, 1); }
API(GetWindowPlacement) {
    uint32_t p = ARG(1);
    memset(X86_PTR(p), 0, 44);
    ST32(p, 44); ST32(p + 8, 1); ST32(p + 36, rt_screen_w); ST32(p + 40, rt_screen_h);
    RET(2, 1);
}
FIXED(SetWindowPlacement, 2, 1)

/* ---- nothing behind these ------------------------------------------------------------------- */
FIXED(joyGetNumDevs, 0, 0) FIXED(joyGetPosEx, 2, 165) FIXED(joyGetDevCapsA, 3, 165)
FIXED(GetFileVersionInfoSizeA, 2, 0) FIXED(GetFileVersionInfoA, 4, 0) FIXED(VerQueryValueA, 4, 0)
FIXED(DirectDrawEnumerateA, 2, 0) FIXED(DirectDrawCreate, 3, 0x88760000u + 251u)
/* mrbupd.dll, EA's web updater (cdecl): there is never an update */
API(mrb) { RET_CDECL(0); }

/* nfs5.dll's own export: the program imports it only so that Windows loads the DLL */
FIXED(GetVersion, 0, 0)

/* ---- MSVCRT, for nfs5.dll (cdecl) ------------------------------------------------------------- */
API(_CItan) { double a = ST(0); FPOP(c); FPUSH(c, tan(a)); ESP += 4; }
API(_CIatan2) { double x = ST(0), y = ST(1); FPOP(c); FPOP(c); FPUSH(c, atan2(y, x)); ESP += 4; }
API(strrchr) { uint32_t s = ARG(0); const char *b = gstr(s), *p = strrchr(b, (int)ARG(1)); RET_CDECL(p ? s + (uint32_t)(p - b) : 0); }
API(strchr) { uint32_t s = ARG(0); const char *b = gstr(s), *p = strchr(b, (int)ARG(1)); RET_CDECL(p ? s + (uint32_t)(p - b) : 0); }
API(_stricmp) {
    uint32_t a = ARG(0), b = ARG(1), i, x, y;
    for (i = 0;; i++) {
        x = LD8(a + i); y = LD8(b + i);
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y || !x) RET_CDECL(x - y);
    }
}

const HleEntry hle_win2[] = {
#define F(dll, n) {dll, #n, n_##n}
#define K(n) F("KERNEL32", n)
#define U(n) F("USER32", n)
    K(HeapCreate), K(HeapDestroy), K(SetHandleCount), K(GetEnvironmentStringsW), K(FreeEnvironmentStringsW), K(GetStartupInfoA),
    K(GetVersionExA), K(GetStringTypeW), K(GetStringTypeA), K(LCMapStringW), K(LCMapStringA), K(CompareStringW), K(CompareStringA),
    K(RaiseException), K(RtlUnwind), K(TerminateProcess), K(CreateProcessA), K(DisableThreadLibraryCalls), K(VirtualProtect),
    K(IsBadCodePtr), K(LocalFree), K(FormatMessageA), K(InterlockedIncrement), K(InterlockedDecrement), K(OpenFileMappingA),
    K(QueryPerformanceFrequency), K(QueryPerformanceCounter), K(GetSystemTime), K(GetDriveTypeA), K(GetLogicalDrives),
    K(GetLogicalDriveStringsA), K(GetVolumeInformationA), K(GetShortPathNameA), K(CopyFileA),
    U(ReleaseDC), U(UnregisterClassA), U(AdjustWindowRectEx), U(ScreenToClient), U(GetForegroundWindow), U(GetCursorPos),
    U(GetWindowRect), U(GetWindowPlacement), U(SetWindowPlacement),
    F("WINMM", joyGetNumDevs), F("WINMM", joyGetPosEx), F("WINMM", joyGetDevCapsA),
    F("VERSION", GetFileVersionInfoSizeA), F("VERSION", GetFileVersionInfoA), F("VERSION", VerQueryValueA),
    F("DDRAW", DirectDrawEnumerateA), F("DDRAW", DirectDrawCreate),
    {"MRBUPD", "mrbInitUpdate", n_mrb}, {"MRBUPD", "mrbIsRepairNeeded", n_mrb}, {"MRBUPD", "mrbIsUpdateAvailable", n_mrb},
    {"MRBUPD", "mrbIsPrepareNeeded", n_mrb}, {"MRBUPD", "mrbTermUpdate", n_mrb},
    F("MSVCRT", _CItan), F("MSVCRT", _CIatan2), F("MSVCRT", strrchr), F("MSVCRT", strchr), F("MSVCRT", _stricmp),
    F("NFS5", GetVersion),
    {NULL, NULL, NULL}
};
