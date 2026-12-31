/* KERNEL32 replacements. Each function reads stdcall arguments from the guest stack. */
#include <ctype.h>
#include <stdlib.h>
#include <time.h>

#include "plat.h"
#include "rt.h"

#define API(name) static void k_##name(Cpu *c)
#define INVALID 0xFFFFFFFFu

/* ---- handles ---------------------------------------------------------------------- */
#define MAX_HANDLES 512
static Handle g_handles[MAX_HANDLES];

uint32_t handle_new(int kind, void *p) {
    int i;
    for (i = 1; i < MAX_HANDLES; i++)
        if (g_handles[i].kind == H_FREE) {
            g_handles[i].kind = kind; g_handles[i].p = p; g_handles[i].a = g_handles[i].b = 0;
            return 0x100u + (uint32_t)i * 4u;
        }
    rt_fatal(NULL, "out of handles");
    return 0;
}
Handle *handle_get(uint32_t h, int kind) {
    uint32_t i = (h - 0x100u) / 4u;
    if (h < 0x100u || (h & 3) || i >= MAX_HANDLES || g_handles[i].kind == H_FREE) return NULL;
    if (kind && g_handles[i].kind != kind) return NULL;
    return &g_handles[i];
}
#define MAX_NAMED 64
static struct { int kind; char name[96]; void *p; } g_named[MAX_NAMED];
static int g_nnamed;
void *named_find(int kind, const char *name) {
    int i;
    if (!name || !*name) return NULL;
    for (i = 0; i < g_nnamed; i++)
        if (g_named[i].kind == kind && !strcmp(g_named[i].name, name)) return g_named[i].p;
    return NULL;
}
void named_add(int kind, const char *name, void *p) {
    if (!name || !*name || g_nnamed == MAX_NAMED) return;
    g_named[g_nnamed].kind = kind;
    snprintf(g_named[g_nnamed].name, sizeof g_named[0].name, "%s", name);
    g_named[g_nnamed++].p = p;
}
void handle_free(uint32_t h) {
    Handle *x = handle_get(h, 0);
    if (x) x->kind = H_FREE;
}

/* ---- paths ------------------------------------------------------------------------ */
static int ieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return *a == *b;
}

static void guest_full(const char *in, char *out, size_t outsz) {
    /* absolute guest path with backslashes, '.' and '..' resolved */
    char tmp[600];
    char *parts[64];
    int n = 0, i;
    char *tok;
    if ((in[0] == 'd' || in[0] == 'D') && in[1] == ':')    /* the disc: the game folder itself */
        snprintf(tmp, sizeof tmp, GUEST_ROOT "\\%s", in + 2);
    else if (in[0] && in[1] == ':') snprintf(tmp, sizeof tmp, "%s", in);
    else if (in[0] == '\\' || in[0] == '/') snprintf(tmp, sizeof tmp, "C:%s", in);
    else snprintf(tmp, sizeof tmp, "%s\\%s", g_guest_cwd, in);
    for (tok = strtok(tmp + 2, "\\/"); tok; tok = strtok(NULL, "\\/")) {
        if (!strcmp(tok, ".")) continue;
        if (!strcmp(tok, "..")) { if (n) n--; continue; }
        if (n < 64) parts[n++] = tok;
    }
    snprintf(out, outsz, "C:");
    for (i = 0; i < n; i++) {
        size_t l = strlen(out);
        snprintf(out + l, outsz - l, "\\%s", parts[i]);
    }
    if (!n) { size_t l = strlen(out); snprintf(out + l, outsz - l, "\\"); }
}

/* Windows file names ignore case; console file systems do not. Where a path component does
 * not exist as spelled, use the directory entry that matches without regard to case.
 *
 * The names of each folder read are kept. Every file the game opens is looked for in the user folder and
 * then in the game folder, and reading a folder anew for each took up to 45 ms on the PS3. The game folder
 * never changes while the game runs (all writes go to the user folder), so its names are the answer; the
 * user folder's are forgotten at each write (rt_host_path_w), and a name they lack is asked for once more. */
typedef struct DirNames { struct DirNames *next; uint32_t len; char *names, path[1]; } DirNames;     /* names: each with its 0 */
static DirNames *g_dirs;
static int game_fixed(const char *host) {       /* below the game folder, and nothing is written there */
    size_t n = strlen(g_host_root);
    return g_user_root[0] && !strncmp(host, g_host_root, n) && (!host[n] || host[n] == '/') &&
           strncmp(host, g_user_root, strlen(g_user_root));
}
static void dirs_forget(void) {
    DirNames **p = &g_dirs, *d;
    while ((d = *p) != NULL) {
        if (game_fixed(d->path)) { p = &d->next; continue; }
        *p = d->next;
        free(d->names); free(d);
    }
}
static const DirNames *dir_names(const char *path) {
    DirNames *d;
    PlatDir *h;
    char name[260];
    uint32_t cap = 0;
    for (d = g_dirs; d; d = d->next) if (!strcmp(d->path, path)) return d;
    if (!(d = (DirNames *)calloc(1, sizeof *d + strlen(path)))) return NULL;
    strcpy(d->path, path);
    if ((h = plat_opendir(path)) != NULL) {
        while (plat_readdir(h, name, sizeof name, NULL, NULL)) {
            uint32_t n = (uint32_t)strlen(name) + 1;
            if (d->len + n > cap) {
                char *q = (char *)realloc(d->names, cap = cap * 2 + 1024);
                if (!q) break;
                d->names = q;
            }
            memcpy(d->names + d->len, name, n);
            d->len += n;
        }
        plat_closedir(h);
    }
    d->next = g_dirs;
    return g_dirs = d;
}
static int fix_case(char *host, size_t root) {      /* 0: no such file */
    const int fixed = game_fixed(host);
    char *comp = host + root;
    if (!fixed && plat_is_dir(host) >= 0) return 1;
    while (*comp == '/') {
        const DirNames *d;
        const char *q, *hit = NULL;
        char *end;
        size_t n;
        comp++;
        end = strchr(comp, '/');
        if (!end) end = comp + strlen(comp);
        if (end == comp) return 1;
        n = (size_t)(end - comp);
        comp[-1] = 0;                               /* parent directory */
        d = dir_names(host);
        comp[-1] = '/';
        for (q = d ? d->names : NULL; q && q < d->names + d->len; q += strlen(q) + 1) {
            size_t i;
            if (strlen(q) != n) continue;
            if (!memcmp(q, comp, n)) { hit = q; break; }
            for (i = 0; i < n && tolower((unsigned char)q[i]) == tolower((unsigned char)comp[i]); i++) ;
            if (i == n && !hit) hit = q;
        }
        if (!hit) return 0;                         /* new file or missing path: leave as given */
        memcpy(comp, hit, n);
        comp = end;
    }
    return 1;
}

/* Everything the game writes (settings, players, saved cars, replays, records) goes to the user folder,
 * at the same place as in the game folder; reading prefers the user folder's copy. The game folder is
 * never changed, so reinstalling the game files keeps it all. */
static void make_parents(const char *path) {
    char a[1200];
    size_t i;
    snprintf(a, sizeof a, "%s", path);
    for (i = 1; a[i]; i++)
        if (a[i] == '/' || a[i] == '\\') { char k = a[i]; a[i] = 0; if (a[i - 1] != ':') plat_mkdir(a); a[i] = k; }
}

/* path below the game folder ("" or "\\..."), 0 when outside it */
static int guest_rel(const char *guest, char *rel, size_t relsz) {
    char full[600];
    size_t rl = strlen(GUEST_ROOT);
    if (!guest || !*guest) return 0;
    guest_full(guest, full, sizeof full);
    if (strlen(full) < rl || (full[rl] && full[rl] != '\\')) return 0;
    snprintf(rel, relsz, "%s", full + rl);
    full[rl] = 0;
    return ieq(full, GUEST_ROOT);
}
static int host_join(const char *root, const char *rel, char *out, size_t outsz) {
    char *p;
    snprintf(out, outsz, "%s%s", root, rel);
    for (p = out; *p; p++) if (*p == '\\') *p = '/';
    return fix_case(out, strlen(root));
}

/* where a file is read from */
int rt_host_path(const char *guest, char *out, size_t outsz) {
    char rel[600];
    if (!guest_rel(guest, rel, sizeof rel)) return 0;
    if (g_user_root[0] && rel[0]) {
        if (host_join(g_user_root, rel, out, outsz) && plat_is_dir(out) >= 0) return 1;
    }
    host_join(g_host_root, rel, out, outsz);
    if (ieq(rel, "\\fe.txt") && g_user_root[0] && plat_is_dir(out) < 0) {
        /* The disc's settings file, easily left out when the game is copied. Its "fe=1" is what starts
         * the menus: without it the game went straight to a race with no track and quit (#4). The
         * rest of it are values the game has defaults for, so this line stands in for a missing one. */
        static int told;
        FILE *f;
        host_join(g_user_root, "\\port_fe.txt", out, outsz);
        if (plat_is_dir(out) < 0 && (f = fopen(out, "wb")) != NULL) { fputs("fe=1\r\n", f); fclose(f); }
        if (!told) { told = 1; rt_log("files: no fe.txt in the game folder: the port's own (fe=1) is used"); }
    }
    return 1;
}

/* where a file is written to; keep: its present contents matter, so the game folder's copy comes along */
int rt_host_path_w(const char *guest, char *out, size_t outsz, int keep) {
    char rel[600], from[1200], buf[4096];
    FILE *in, *o;
    size_t n;
    if (!guest_rel(guest, rel, sizeof rel)) return 0;
    if (!g_user_root[0]) { host_join(g_host_root, rel, out, outsz); dirs_forget(); return 1; }
    host_join(g_user_root, rel, out, outsz);
    dirs_forget();                                  /* the caller makes, renames or deletes it */
    if (plat_is_dir(out) >= 0) return 1;
    host_join(g_host_root, rel, from, sizeof from);
    make_parents(out);
    dirs_forget();
    if (keep && plat_is_dir(from) == 0 && (in = fopen(from, "rb")) != NULL) {
        if ((o = fopen(out, "wb")) != NULL) {
            while ((n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, o);
            fclose(o);
        }
        fclose(in);
    }
    return 1;
}

/* ---- process, environment --------------------------------------------------------- */
static uint32_t g_cmdline, g_cmdline_w, g_env;

API(GetVersion) { RET(0, 0x0A280105u); }             /* Windows XP 5.1.2600 */
API(GetCommandLineA) {
    if (!g_cmdline) g_cmdline = gstrdup(GUEST_ROOT "\\nfs5.exe");
    RET(0, g_cmdline);
}
API(GetCommandLineW) {
    if (!g_cmdline_w) {
        const char *s = GUEST_ROOT "\\nfs5.exe";
        uint32_t i, n = (uint32_t)strlen(s);
        g_cmdline_w = galloc(2 * n + 2);
        for (i = 0; i < n; i++) ST16(g_cmdline_w + 2 * i, (uint8_t)s[i]);
    }
    RET(0, g_cmdline_w);
}
API(GetModuleFileNameA) {
    const char *s = GUEST_ROOT "\\nfs5.exe";
    uint32_t buf = ARG(1), size = ARG(2), n = (uint32_t)strlen(s);
    if (n >= size) n = size ? size - 1 : 0;
    memcpy(X86_PTR(buf), s, n);
    ST8(buf + n, 0);
    RET(3, n);
}
API(GetModuleFileNameW) {
    const char *s = GUEST_ROOT "\\nfs5.exe";
    uint32_t buf = ARG(1), size = ARG(2), n = (uint32_t)strlen(s), i;
    if (n >= size) n = size ? size - 1 : 0;
    for (i = 0; i < n; i++) ST16(buf + 2 * i, (uint8_t)s[i]);
    ST16(buf + 2 * n, 0);
    RET(3, n);
}
API(GetEnvironmentStrings) {
    if (!g_env) g_env = galloc(16);
    RET(0, g_env);
}
API(FreeEnvironmentStringsA) { RET(1, 1); }
API(SetEnvironmentVariableA) { API_TRACE("SetEnvironmentVariableA(%s=%s)", gstr(ARG(0)), ARG(1) ? gstr(ARG(1)) : ""); RET(2, 1); }
API(SetEnvironmentVariableW) { RET(2, 1); }
API(GetStdHandle) { RET(1, 0x10u + (ARG(0) & 3u)); }  /* -10,-11,-12 -> 0x12,0x11,0x10 */
API(SetStdHandle) { RET(2, 1); }
API(GetFileType) {
    uint32_t h = ARG(0);
    RET(1, (h >= 0x10 && h < 0x14) ? 2 : handle_get(h, H_FILE) ? 1 : 0);
}
API(GetConsoleMode) { RET(2, 0); }
API(SetConsoleMode) { RET(2, 0); }
API(SetConsoleCtrlHandler) { RET(2, 1); }
/* No console: no input events. The count must be written: the Watcom runtime's kbhit (called on the
 * way out of the game) leaves it uninitialised and, reading stack garbage as "an event waits", read
 * and peeked again for ever (the hang after Quit to System). */
API(PeekConsoleInputA) { if (ARG(3)) ST32(ARG(3), 0); RET(4, 1); }
API(ReadConsoleInputA) { if (ARG(3)) ST32(ARG(3), 0); RET(4, 1); }
API(WriteConsoleA) { RET(5, 0); }
API(GetACP) { RET(0, 1252); }
API(GetOEMCP) { RET(0, 437); }
API(GetCPInfo) {
    uint32_t p = ARG(1);
    memset(X86_PTR(p), 0, 20);
    ST32(p, 1);
    ST8(p + 4, '?');
    RET(2, 1);
}
API(MultiByteToWideChar) {
    uint32_t src = ARG(2), dst = ARG(4), dstlen = ARG(5), i;
    int32_t srclen = (int32_t)ARG(3);
    uint32_t n = srclen < 0 ? (uint32_t)strlen(gstr(src)) + 1 : (uint32_t)srclen;
    if (!dstlen) RET(6, n);
    if (n > dstlen) n = dstlen;
    for (i = 0; i < n; i++) ST16(dst + 2 * i, LD8(src + i));
    RET(6, n);
}
API(WideCharToMultiByte) {
    uint32_t src = ARG(2), dst = ARG(4), dstlen = ARG(5), i, n;
    int32_t srclen = (int32_t)ARG(3);
    if (srclen < 0) { n = 0; while (LD16(src + 2 * n)) n++; n++; } else n = (uint32_t)srclen;
    if (!dstlen) RET(8, n);
    if (n > dstlen) n = dstlen;
    for (i = 0; i < n; i++) { uint16_t w = LD16(src + 2 * i); ST8(dst + i, w < 256 ? (uint8_t)w : '?'); }
    RET(8, n);
}
API(SetUnhandledExceptionFilter) { RET(1, 0); }
API(UnhandledExceptionFilter) { RET(1, 0); }
API(SetErrorMode) { RET(1, 0); }
API(GetLastError) { RET(0, rt_get_last_error()); }
API(SetLastError) { rt_last_error(ARG(0)); RET(1, 0); }
API(GetCurrentThreadId) { RET(0, c->thread_id); }
API(GetCurrentProcessId) { RET(0, 0x42); }
API(GetCurrentProcess) { RET(0, 0xFFFFFFFFu); }
API(GetCurrentThread) { RET(0, 0xFFFFFFFEu); }
void (*rt_exit_hook)(int code);
API(ExitProcess) {
    rt_log("ExitProcess(%u)", ARG(0));
    if (rt_exit_hook) rt_exit_hook((int)ARG(0));
    exit((int)ARG(0));
}
API(OutputDebugStringA) { rt_log("[debug] %s", gstr(ARG(0))); RET(1, 0); }
API(DebugBreak) { rt_fatal(c, "DebugBreak"); }
API(GetWindowsDirectoryA) {
    const char *s = "C:\\WINDOWS";
    uint32_t n = (uint32_t)strlen(s);
    if (ARG(1) > n) memcpy(X86_PTR(ARG(0)), s, n + 1);
    RET(2, n);
}

/* ---- thread-local storage (kept in the guest TIB, like Windows) ------------------- */
#define TLS_OFF 0xE10u
static uint32_t g_tls_used = 1;
API(TlsAlloc) {
    uint32_t i;
    for (i = 0; i < 32; i++)
        if (!(g_tls_used & (1u << i))) { g_tls_used |= 1u << i; RET(0, i); }
    RET(0, INVALID);
}
API(TlsFree) { g_tls_used &= ~(1u << (ARG(0) & 31)); RET(1, 1); }
API(TlsGetValue) { uint32_t i = ARG(0); rt_last_error(0); RET(1, i < 64 ? LD32(c->fs_base + TLS_OFF + 4 * i) : 0); }
API(TlsSetValue) { uint32_t i = ARG(0); if (i < 64) ST32(c->fs_base + TLS_OFF + 4 * i, ARG(1)); RET(2, 1); }

/* ---- memory ----------------------------------------------------------------------- */
API(GetProcessHeap) { RET(0, 0x00010000u); }
API(HeapAlloc) { uint32_t p = galloc(ARG(2)); if (!p) rt_log("HeapAlloc(%u) failed", ARG(2)); RET(3, p); }
API(HeapFree) { gfree(ARG(2)); RET(3, 1); }
API(HeapReAlloc) { RET(4, grealloc(ARG(2), ARG(3))); }
API(HeapSize) { RET(3, gsize(ARG(2))); }
API(VirtualAlloc) {
    uint32_t addr = ARG(0), size = ARG(1), type = ARG(2);
    uint32_t r;
    if (addr) r = addr & ~0xFFFu;                      /* commit inside an earlier reservation */
    else r = galloc_aligned((size + 0xFFFu) & ~0xFFFu, 0x10000);
    API_TRACE("VirtualAlloc(%08x, %u, %x) -> %08x", addr, size, type, r);
    RET(4, r);
}
API(VirtualFree) {
    uint32_t addr = ARG(0), size = ARG(1), type = ARG(2);
    if (type & 0x8000) gfree(addr);
    else if (type & 0x4000) memset(X86_PTR(addr), 0, size);
    RET(3, 1);
}
API(VirtualQuery) {
    uint32_t addr = ARG(0) & ~0xFFFu, p = ARG(1);
    ST32(p, addr); ST32(p + 4, addr & ~0xFFFFu); ST32(p + 8, 4);
    ST32(p + 12, g_arena_size - addr); ST32(p + 16, 0x1000); ST32(p + 20, 4); ST32(p + 24, 0x20000);
    RET(3, 28);
}
API(GlobalMemoryStatus) {
    uint32_t p = ARG(0);
    ST32(p, 32); ST32(p + 4, 50);
    ST32(p + 8, 256u << 20); ST32(p + 12, 128u << 20);
    ST32(p + 16, 512u << 20); ST32(p + 20, 256u << 20);
    ST32(p + 24, 0x7FFE0000u); ST32(p + 28, 0x60000000u);
    RET(1, 0);
}
API(GetSystemInfo) {
    uint32_t p = ARG(0);
    memset(X86_PTR(p), 0, 36);
    ST32(p + 4, 4096); ST32(p + 8, 0x10000); ST32(p + 12, 0x7FFEFFFFu);
    ST32(p + 16, 1); ST32(p + 20, 1); ST32(p + 24, 586); ST32(p + 28, 0x10000);
    ST16(p + 32, 6);
    RET(1, 0);
}

/* ---- time ------------------------------------------------------------------------- */
API(GetTickCount) { rt_yield(c); RET(0, rt_guest_ms()); }   /* see timeGetTime */
API(GetLocalTime) {
    uint32_t p = ARG(0);
    time_t t = x86_det ? (time_t)946728000 : time(NULL);    /* det mode: a fixed date */
    struct tm *tm = x86_det ? gmtime(&t) : localtime(&t);
    ST16(p, (uint16_t)(tm->tm_year + 1900)); ST16(p + 2, (uint16_t)(tm->tm_mon + 1));
    ST16(p + 4, (uint16_t)tm->tm_wday); ST16(p + 6, (uint16_t)tm->tm_mday);
    ST16(p + 8, (uint16_t)tm->tm_hour); ST16(p + 10, (uint16_t)tm->tm_min);
    ST16(p + 12, (uint16_t)tm->tm_sec); ST16(p + 14, 0);
    RET(1, 0);
}
API(GetTimeZoneInformation) { memset(X86_PTR(ARG(0)), 0, 172); RET(1, 0); }

/* ---- files ------------------------------------------------------------------------ */
API(CreateFileA) {
    const char *name = gstr(ARG(0));
    uint32_t access = ARG(1), disp = ARG(4);
    char host[1200];
    FILE *f = NULL;
    uint32_t h;
    if (ieq(name, "nul")) { h = handle_new(H_FILE, NULL); RET(7, h); }
    /* a file opened for writing as well as reading, though only read, also moves to the user folder */
    if (!((access & 0x40000000u) || disp != 3 ? rt_host_path_w(name, host, sizeof host, disp == 3 || disp == 4)
                                              : rt_host_path(name, host, sizeof host))) {
        API_TRACE("CreateFileA(%s): outside the game tree", name);
        rt_last_error(3); RET(7, INVALID);
    }
    switch (disp) {
    case 1: f = fopen(host, "rb"); if (f) { fclose(f); f = NULL; rt_last_error(80); } else f = fopen(host, "w+b"); break;
    case 2: f = fopen(host, "w+b"); break;
    case 3: f = fopen(host, (access & 0x40000000u) ? "r+b" : "rb"); break;
    case 4: f = fopen(host, "r+b"); if (!f) f = fopen(host, "w+b"); break;
    case 5: f = fopen(host, "rb"); if (f) { fclose(f); f = fopen(host, "w+b"); } break;
    }
    API_TRACE("CreateFileA(%s, access=%x, disp=%u) -> %s", name, access, disp, f ? "ok" : "FAILED");
    if (!f) { rt_last_error(2); RET(7, INVALID); }
    h = handle_new(H_FILE, f);
    RET(7, h);
}
API(ReadFile) {
    uint32_t h = ARG(0), buf = ARG(1), n = ARG(2), pread = ARG(3);
    Handle *x = handle_get(h, H_FILE);
    size_t got = 0;
    if (!x) { if (pread) ST32(pread, 0); rt_last_error(6); RET(5, 0); }
    if (x->p) got = fread(X86_PTR(buf), 1, n, (FILE *)x->p);
    {   /* NFS5_SLOW_READ=ms[,after]: ms per 64 KB read, from `after` seconds on. A test aid that loads
         * like a slow console, for network start-up timing. */
        static int slow = -1; static uint32_t after;
        if (slow < 0) {
            const char *e = getenv("NFS5_SLOW_READ"), *k = e ? strchr(e, ',') : NULL;
            slow = e ? atoi(e) : 0;
            after = k ? plat_ticks_ms() + (uint32_t)atoi(k + 1) * 1000u : 0;
        }
        if (slow && got && (int32_t)(plat_ticks_ms() - after) >= 0)
            plat_sleep_ms((uint32_t)(((uint64_t)got * slow + 65535) >> 16));
    }
    if (pread) ST32(pread, (uint32_t)got);
    API_TRACE("ReadFile(%x, %u bytes at %x) -> %u", h, n, buf, (unsigned)got);
    RET(5, 1);
}
API(WriteFile) {
    uint32_t h = ARG(0), buf = ARG(1), n = ARG(2), pw = ARG(3);
    Handle *x = handle_get(h, H_FILE);
    size_t put = n;
    if (h >= 0x10 && h < 0x14) { fwrite(X86_PTR(buf), 1, n, stderr); fflush(stderr); }
    else if (!x) { if (pw) ST32(pw, 0); rt_last_error(6); RET(5, 0); }
    else if (x->p) put = fwrite(X86_PTR(buf), 1, n, (FILE *)x->p);
    if (x) API_TRACE("WriteFile(%x, %u bytes at %x) -> %u", h, n, buf, (unsigned)put);
    if (pw) ST32(pw, (uint32_t)put);
    RET(5, 1);
}
API(SetFilePointer) {
    Handle *x = handle_get(ARG(0), H_FILE);
    int32_t dist = (int32_t)ARG(1);
    uint32_t method = ARG(3);
    if (!x) { rt_last_error(6); RET(4, INVALID); }
    if (!x->p) RET(4, 0);
    fseek((FILE *)x->p, dist, method == 0 ? SEEK_SET : method == 1 ? SEEK_CUR : SEEK_END);
    API_TRACE("SetFilePointer(%x, %d, %u) -> %ld", ARG(0), dist, method, ftell((FILE *)x->p));
    RET(4, (uint32_t)ftell((FILE *)x->p));
}
API(GetFileSize) {
    Handle *x = handle_get(ARG(0), H_FILE);
    long pos, len;
    if (!x) { rt_last_error(6); RET(2, INVALID); }
    if (ARG(1)) ST32(ARG(1), 0);
    if (!x->p) RET(2, 0);
    pos = ftell((FILE *)x->p);
    fseek((FILE *)x->p, 0, SEEK_END);
    len = ftell((FILE *)x->p);
    fseek((FILE *)x->p, pos, SEEK_SET);
    RET(2, (uint32_t)len);
}
API(FlushFileBuffers) { Handle *x = handle_get(ARG(0), H_FILE); if (x && x->p) fflush((FILE *)x->p); RET(1, 1); }
API(SetEndOfFile) { RET(1, 1); }
API(CloseHandle) {
    uint32_t h = ARG(0);
    Handle *x = handle_get(h, 0);
    if (x) {
        if (x->kind == H_FILE && x->p) fclose((FILE *)x->p);
        handle_free(h);
    }
    RET(1, 1);
}
API(DeleteFileA) {
    char host[1200];
    int ok = rt_host_path_w(gstr(ARG(0)), host, sizeof host, 0) && remove(host) == 0;
    RET(1, ok);
}
API(MoveFileA) {
    char a[1200], b[1200];
    int ok = rt_host_path_w(gstr(ARG(0)), a, sizeof a, 1) && rt_host_path_w(gstr(ARG(1)), b, sizeof b, 0) && rename(a, b) == 0;
    RET(2, ok);
}
API(CreateDirectoryA) {
    char host[1200];
    int ok = rt_host_path(gstr(ARG(0)), host, sizeof host) && plat_is_dir(host) < 0 &&
             rt_host_path_w(gstr(ARG(0)), host, sizeof host, 0) && plat_mkdir(host) == 0;
    API_TRACE("CreateDirectoryA(%s) -> %d", ARG(0) ? gstr(ARG(0)) : "(null)", ok);
    if (!ok) rt_last_error(183);
    RET(2, ok);
}
API(RemoveDirectoryA) {
    char host[1200];
    int ok = rt_host_path_w(gstr(ARG(0)), host, sizeof host, 0) && plat_rmdir(host) == 0;
    RET(1, ok);
}
static int native_drv_file(const char *path);
API(GetFileAttributesA) {
    char host[1200];
    int d;
    if (!rt_host_path(gstr(ARG(0)), host, sizeof host)) { rt_last_error(3); RET(1, INVALID); }
    d = plat_is_dir(host);
    if (d < 0 && native_drv_file(gstr(ARG(0)))) d = 0;     /* the native driver entry (see ini_fixed) */
    API_TRACE("GetFileAttributesA(%s) -> %d", gstr(ARG(0)), d);
    if (d < 0) { rt_last_error(2); RET(1, INVALID); }
    RET(1, d ? 0x10 : 0x80);
}
API(SetFileAttributesA) { RET(2, 1); }
API(GetCurrentDirectoryA) {
    uint32_t n = (uint32_t)strlen(g_guest_cwd);
    if (ARG(0) > n) memcpy(X86_PTR(ARG(1)), g_guest_cwd, n + 1);
    RET(2, n);
}
API(SetCurrentDirectoryA) {
    char full[600];
    guest_full(gstr(ARG(0)), full, sizeof full);
    API_TRACE("SetCurrentDirectoryA(%s)", full);
    snprintf(g_guest_cwd, sizeof g_guest_cwd, "%s", full);
    RET(1, 1);
}
API(GetFullPathNameA) {
    char full[600];
    uint32_t size = ARG(1), buf = ARG(2), pfile = ARG(3), n;
    guest_full(gstr(ARG(0)), full, sizeof full);
    n = (uint32_t)strlen(full);
    if (n + 1 > size) RET(4, n + 1);
    memcpy(X86_PTR(buf), full, n + 1);
    if (pfile) { const char *s = strrchr(full, '\\'); ST32(pfile, s ? buf + (uint32_t)(s - full) + 1 : buf); }
    RET(4, n);
}
API(GetDiskFreeSpaceA) {
    if (ARG(1)) ST32(ARG(1), 8);
    if (ARG(2)) ST32(ARG(2), 512);
    if (ARG(3)) ST32(ARG(3), 0x40000);
    if (ARG(4)) ST32(ARG(4), 0x80000);
    RET(5, 1);
}

/* find files */
typedef struct Find {
    PlatDir *d;                     /* the folder being read: the user folder's, then the game's */
    int in_game;                    /* d is the game's */
    char pattern[260], user[1200], game[1200];
} Find;

static int wild(const char *p, const char *s) {
    for (; *p; p++, s++) {
        if (*p == '*') {
            if (!strcmp(p, "*") || !strcmp(p, "*.*")) return 1;
            for (;; s++) { if (wild(p + 1, s)) return 1; if (!*s) return 0; }
        }
        if (!*s) return 0;
        if (*p != '?' && tolower((unsigned char)*p) != tolower((unsigned char)*s)) return 0;
    }
    return !*s;
}

static int find_next(Find *f, uint32_t out) {
    char name[260];
    uint32_t size;
    int is_dir;
    for (;;) {
        if (!f->d || !plat_readdir(f->d, name, sizeof name, &size, &is_dir)) {
            if (f->d) plat_closedir(f->d);
            f->d = f->game[0] ? plat_opendir(f->game) : NULL;
            f->game[0] = 0;
            f->in_game = 1;
            if (!f->d) return 0;
            continue;
        }
        if (!wild(f->pattern, name)) continue;
        if (f->in_game && f->user[0]) {                /* seen in the user folder already? */
            char seen[1500];
            size_t n = strlen(f->user);
            snprintf(seen, sizeof seen, "%s/%s", f->user, name);
            fix_case(seen, n);
            if (plat_is_dir(seen) >= 0) continue;
        }
        memset(X86_PTR(out), 0, 320);
        ST32(out, is_dir ? 0x10 : 0x80);
        ST32(out + 32, size);
        snprintf((char *)X86_PTR(out + 44), 260, "%s", name);
        return 1;
    }
}

API(FindFirstFileA) {
    const char *spec = gstr(ARG(0));
    char dir[600], rel[600];
    const char *slash = strrchr(spec, '\\');
    Find *f;
    uint32_t h;
    if (!slash) slash = strrchr(spec, '/');
    if (slash) { snprintf(dir, sizeof dir, "%.*s", (int)(slash - spec), spec); } else snprintf(dir, sizeof dir, ".");
    {   /* the game's own ".\gamedata\track\\*.crp" leaves a separator at the end, which the PS3's
         * file system refuses in a directory name */
        size_t n = strlen(dir);
        while (n > 1 && (dir[n - 1] == '\\' || dir[n - 1] == '/')) dir[--n] = 0;
    }
    f = (Find *)calloc(1, sizeof *f);
    snprintf(f->pattern, sizeof f->pattern, "%s", slash ? slash + 1 : spec);
    if (guest_rel(dir, rel, sizeof rel)) {
        host_join(g_host_root, rel, f->game, sizeof f->game);
        if (plat_is_dir(f->game) != 1) f->game[0] = 0;
        if (g_user_root[0]) host_join(g_user_root, rel, f->user, sizeof f->user);
        if (!f->user[0] || !(f->d = plat_opendir(f->user))) f->user[0] = 0;
    }
    if (!f->d && !f->game[0]) {
        API_TRACE("FindFirstFileA(%s) -> no directory", spec);
        free(f); rt_last_error(3); RET(2, INVALID);
    }
    if (!find_next(f, ARG(1))) {
        API_TRACE("FindFirstFileA(%s) -> none", spec);
        free(f); rt_last_error(2); RET(2, INVALID);
    }
    API_TRACE("FindFirstFileA(%s) -> %s", spec, gstr(ARG(1) + 44));
    h = handle_new(H_FIND, f);
    RET(2, h);
}
API(FindNextFileA) {
    Handle *x = handle_get(ARG(0), H_FIND);
    if (!x || !find_next((Find *)x->p, ARG(1))) { rt_last_error(18); RET(2, 0); }
    RET(2, 1);
}
API(FindClose) {
    Handle *x = handle_get(ARG(0), H_FIND);
    if (x) { if (((Find *)x->p)->d) plat_closedir(((Find *)x->p)->d); free(x->p); handle_free(ARG(0)); }
    RET(1, 1);
}

/* ---- file mappings: a view is a copy of the file in guest memory ------------------- */
typedef struct Mapping { uint32_t file, size, mem; } Mapping;   /* mem: a memory-only mapping's one copy */
#define MAX_VIEWS 64
static uint32_t g_views[MAX_VIEWS];

API(CreateFileMappingA) {
    uint32_t hf = ARG(0), size = ARG(4);
    const char *name = ARG(5) ? gstr(ARG(5)) : NULL;
    Mapping *m = (Mapping *)named_find(H_MAPPING, name);
    Handle *f = handle_get(hf, H_FILE);
    if (m) {                             /* the same name: the same memory */
        API_TRACE("CreateFileMappingA(%s): exists", name);
        rt_last_error(183);              /* ERROR_ALREADY_EXISTS */
        RET(6, handle_new(H_MAPPING, m));
    }
    m = (Mapping *)calloc(1, sizeof *m);
    m->file = f ? hf : 0;
    if (f && f->p && !size) {
        long pos = ftell((FILE *)f->p);
        fseek((FILE *)f->p, 0, SEEK_END);
        size = (uint32_t)ftell((FILE *)f->p);
        fseek((FILE *)f->p, pos, SEEK_SET);
    }
    m->size = size;
    API_TRACE("CreateFileMappingA(%x, %u bytes, %s)", hf, size, ARG(5) ? gstr(ARG(5)) : "");
    if (!f) named_add(H_MAPPING, name, m);
    rt_last_error(0);
    RET(6, handle_new(H_MAPPING, m));
}
API(MapViewOfFile) {
    Handle *x = handle_get(ARG(0), H_MAPPING);
    Mapping *m = x ? (Mapping *)x->p : NULL;
    uint32_t off = ARG(3), n = ARG(4), v;
    int i;
    if (!m) { rt_last_error(6); RET(5, 0); }
    if (!n || n > m->size - off) n = m->size - off;
    if (!m->file) {                      /* memory only: every view shares one copy, kept for good */
        if (!m->mem) {                   /* new pagefile memory reads as zeros */
            if (!(m->mem = galloc(m->size ? m->size : 1))) { rt_last_error(8); RET(5, 0); }
            memset(X86_PTR(m->mem), 0, m->size);
        }
        API_TRACE("MapViewOfFile(%x, shared memory) -> %08x", ARG(0), m->mem + off);
        RET(5, m->mem + off);
    }
    v = galloc(n ? n : 1);
    if (!v) { rt_last_error(8); RET(5, 0); }
    if (m->file) {
        Handle *f = handle_get(m->file, H_FILE);
        if (f && f->p) {
            long pos = ftell((FILE *)f->p);
            fseek((FILE *)f->p, (long)off, SEEK_SET);
            if (fread(X86_PTR(v), 1, n, (FILE *)f->p) != n) API_TRACE("MapViewOfFile: short read");
            fseek((FILE *)f->p, pos, SEEK_SET);
        }
    }
    for (i = 0; i < MAX_VIEWS && g_views[i]; i++) {}
    if (i < MAX_VIEWS) g_views[i] = v;
    API_TRACE("MapViewOfFile(%x, offset %u, %u bytes) -> %08x", ARG(0), off, n, v);
    RET(5, v);
}
API(UnmapViewOfFile) {
    uint32_t v = ARG(0);
    int i;
    for (i = 0; i < MAX_VIEWS; i++)
        if (v && g_views[i] == v) { gfree(v); g_views[i] = 0; RET(1, 1); }
    RET(1, 0);
}

/* ---- ini files -------------------------------------------------------------------- */
static int ini_get(const char *file, const char *section, const char *key, char *out, size_t outsz) {
    char host[1200], line[512], cur[128] = "";
    FILE *f;
    int found = 0;
    if (!rt_host_path(file, host, sizeof host) || !(f = fopen(host, "r"))) return 0;
    while (!found && fgets(line, sizeof line, f)) {
        char *s = line, *e, *eq;
        while (*s == ' ' || *s == '\t') s++;
        e = s + strlen(s);
        while (e > s && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
        if (*s == '[') { char *r = strchr(s, ']'); if (r) { *r = 0; snprintf(cur, sizeof cur, "%s", s + 1); } continue; }
        if (*s == ';' || !ieq(cur, section)) continue;
        eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        e = eq;
        while (e > s && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
        if (!ieq(s, key)) continue;
        s = eq + 1;
        while (*s == ' ' || *s == '\t') s++;
        snprintf(out, outsz, "%s", s);
        found = 1;
    }
    fclose(f);
    return found;
}
/* Settings of Verok's patch (nfs5.ini, [NFS5]) that are always the same here, whatever the file says */
static const struct { const char *key, *value; } g_ini_fixed[] = {
    {"NoErrorReporting", "1"}, {"SingleProcAffinity", "0"}, {"CpuLimit", "0"},
};
/* The renderer is always the port's native driver, so any game folder works: a disc import or a PC
 * install with Verok's patch, whatever renderer its nfs5.ini names. The driver entry
 * drivers\native (thrash.ini, nativea.dll) answers here when the folder does not have it. */
static const struct { const char *key, *value; } g_thrash_fixed[] = {
    {"File", "nativea.dll"}, {"Type", "d3d"}, {"FogSupport", "1"},
};
static int ends_with_i(const char *s, const char *tail) {
    size_t n = strlen(s), m = strlen(tail);
    return n >= m && ieq(s + n - m, tail) && (n == m || s[n - m - 1] == '\\' || s[n - m - 1] == '/');
}
static int native_drv_file(const char *path) {
    return path && (ends_with_i(path, "drivers\\native\\thrash.ini") || ends_with_i(path, "drivers\\native\\nativea.dll"));
}
static int ini_fixed(const char *file, const char *section, const char *key, char *out, size_t outsz) {
    const char *base = file, *path = file;
    size_t i;
    if (!file || !section || !key) return 0;
    for (; *file; file++) if (*file == '\\' || *file == '/') base = file + 1;
    if (ieq(base, "thrash.ini") && native_drv_file(path) && ieq(section, "THRASH")) {
        for (i = 0; i < sizeof g_thrash_fixed / sizeof g_thrash_fixed[0]; i++)
            if (ieq(key, g_thrash_fixed[i].key)) { snprintf(out, outsz, "%s", g_thrash_fixed[i].value); return 1; }
        return 0;
    }
    if (!ieq(base, "nfs5.ini") || !ieq(section, "NFS5")) return 0;
    if (ieq(key, "ThrashDriver")) { snprintf(out, outsz, "native"); return 1; }
    if (ieq(key, "Language")) {     /* port.txt language: one of the game's, else nfs5.ini's own */
        static const char *const langs[] = {"english", "german", "french", "spanish", "italian", "swedish", "dutch", "portuguese", "polish"};
        const char *want = rt_cfg_str("language", "game");
        for (i = 0; i < sizeof langs / sizeof langs[0]; i++)
            if (ieq(want, langs[i])) { snprintf(out, outsz, "%s", langs[i]); return 1; }
        return 0;
    }
    for (i = 0; i < sizeof g_ini_fixed / sizeof g_ini_fixed[0]; i++)
        if (ieq(key, g_ini_fixed[i].key)) { snprintf(out, outsz, "%s", g_ini_fixed[i].value); return 1; }
    return 0;
}

/* Settings that nfs5.dll would answer by changing the program's code: the program tests a switch for each
 * instead (tools/bake_patch.py, BRANCHES) */
#define PATCH_SWITCHES 0x006D6FF0u
void rt_patch_options(void) {
    static const char *const keys[] = {"NoMovies", "CarControl"};
    char v[128];
    uint32_t i;
    for (i = 0; i < sizeof keys / sizeof keys[0]; i++)
        ST32(PATCH_SWITCHES + 4 * i, ini_get("C:\\NFS5\\nfs5.ini", "NFS5", keys[i], v, sizeof v) && strtol(v, NULL, 10) != 0);
}

API(GetPrivateProfileIntA) {
    char v[128];
    int ok = ini_fixed(gstr(ARG(3)), gstr(ARG(0)), gstr(ARG(1)), v, sizeof v) || ini_get(gstr(ARG(3)), gstr(ARG(0)), gstr(ARG(1)), v, sizeof v);
    uint32_t r = ok ? (uint32_t)strtol(v, NULL, 10) : ARG(2);
    API_TRACE("GetPrivateProfileIntA([%s] %s) -> %u%s", gstr(ARG(0)), gstr(ARG(1)), r, ok ? "" : " (default)");
    RET(4, r);
}
API(GetPrivateProfileStringA) {
    char v[256];
    uint32_t buf = ARG(3), size = ARG(4), n;
    int ok = ARG(0) && ARG(1) && (ini_fixed(gstr(ARG(5)), gstr(ARG(0)), gstr(ARG(1)), v, sizeof v) ||
                                  ini_get(gstr(ARG(5)), gstr(ARG(0)), gstr(ARG(1)), v, sizeof v));
    if (!ok) snprintf(v, sizeof v, "%s", ARG(2) ? gstr(ARG(2)) : "");
    API_TRACE("GetPrivateProfileStringA(%s, [%s] %s) -> '%s'%s", gstr(ARG(5)), ARG(0) ? gstr(ARG(0)) : "", ARG(1) ? gstr(ARG(1)) : "", v, ok ? "" : " (default)");
    n = (uint32_t)strlen(v);
    if (!size) RET(6, 0);
    if (n >= size) n = size - 1;
    memcpy(X86_PTR(buf), v, n);
    ST8(buf + n, 0);
    RET(6, n);
}
API(GetPrivateProfileSectionA) {
    /* returns "key=value\0key=value\0\0" */
    char host[1200], line[512], cur[128] = "";
    uint32_t buf = ARG(1), size = ARG(2), n = 0;
    FILE *f;
    if (size >= 2) { ST8(buf, 0); ST8(buf + 1, 0); }
    if (!rt_host_path(gstr(ARG(3)), host, sizeof host) || !(f = fopen(host, "r"))) RET(4, 0);
    while (fgets(line, sizeof line, f)) {
        char *s = line, *e;
        uint32_t l;
        while (*s == ' ' || *s == '\t') s++;
        e = s + strlen(s);
        while (e > s && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
        if (*s == '[') { char *r = strchr(s, ']'); if (r) { *r = 0; snprintf(cur, sizeof cur, "%s", s + 1); } continue; }
        if (!*s || *s == ';' || !ieq(cur, gstr(ARG(0)))) continue;
        l = (uint32_t)strlen(s);
        if (n + l + 2 > size) break;
        memcpy(X86_PTR(buf + n), s, l + 1);
        n += l + 1;
    }
    fclose(f);
    if (n + 1 <= size) ST8(buf + n, 0);
    API_TRACE("GetPrivateProfileSectionA([%s]) -> %u bytes", gstr(ARG(0)), n);
    RET(4, n);
}

/* ---- serial ports, resources: not present ----------------------------------------- */
API(fail1) { RET(1, 0); }
API(fail2) { RET(2, 0); }
API(fail3) { RET(3, 0); }

const HleEntry hle_kernel32[] = {
#define K(n) {"KERNEL32", #n, k_##n}
    K(GetVersion), K(GetCommandLineA), K(GetCommandLineW), K(GetModuleFileNameA), K(GetModuleFileNameW),
    K(GetEnvironmentStrings), K(FreeEnvironmentStringsA), K(SetEnvironmentVariableA),
    K(SetEnvironmentVariableW), K(GetStdHandle), K(SetStdHandle), K(GetFileType), K(GetConsoleMode),
    K(SetConsoleMode), K(SetConsoleCtrlHandler), K(PeekConsoleInputA), K(ReadConsoleInputA), K(WriteConsoleA),
    K(GetACP), K(GetOEMCP), K(GetCPInfo), K(MultiByteToWideChar), K(WideCharToMultiByte),
    K(SetUnhandledExceptionFilter), K(UnhandledExceptionFilter), K(SetErrorMode), K(GetLastError), K(SetLastError),
    K(GetCurrentThreadId), K(GetCurrentProcessId), K(GetCurrentProcess), K(GetCurrentThread), K(ExitProcess),
    K(OutputDebugStringA), K(DebugBreak), K(GetWindowsDirectoryA),
    K(TlsAlloc), K(TlsFree), K(TlsGetValue), K(TlsSetValue),
    K(GetProcessHeap), K(HeapAlloc), K(HeapFree), K(HeapReAlloc), K(HeapSize),
    K(VirtualAlloc), K(VirtualFree), K(VirtualQuery), K(GlobalMemoryStatus), K(GetSystemInfo),
    K(GetTickCount), K(GetLocalTime), K(GetTimeZoneInformation),
    K(CreateFileA), K(ReadFile), K(WriteFile), K(SetFilePointer), K(GetFileSize), K(FlushFileBuffers),
    K(SetEndOfFile), K(CloseHandle), K(DeleteFileA), K(MoveFileA), K(CreateDirectoryA), K(RemoveDirectoryA),
    K(GetFileAttributesA), K(SetFileAttributesA), K(GetCurrentDirectoryA), K(SetCurrentDirectoryA),
    K(GetFullPathNameA), K(GetDiskFreeSpaceA), K(FindFirstFileA), K(FindNextFileA), K(FindClose),
    K(GetPrivateProfileIntA), K(GetPrivateProfileStringA), K(GetPrivateProfileSectionA),
    K(CreateFileMappingA), K(MapViewOfFile), K(UnmapViewOfFile),
    {"KERNEL32", "FindResourceA", k_fail3}, {"KERNEL32", "LoadResource", k_fail2},
    {"KERNEL32", "LockResource", k_fail1}, {"KERNEL32", "SizeofResource", k_fail2},
    {"KERNEL32", "PurgeComm", k_fail2}, {"KERNEL32", "GetCommState", k_fail2},
    {"KERNEL32", "SetCommState", k_fail2}, {"KERNEL32", "SetCommTimeouts", k_fail2},
    {"KERNEL32", "EscapeCommFunction", k_fail2}, {"KERNEL32", "GetCommModemStatus", k_fail2},
    {"KERNEL32", "GetCommProperties", k_fail2},
    {NULL, NULL, NULL}
};
