/* PC reference build entry point.
 * Usage: nfspu [--trace-api] [--trace-net] [--prof] [--user DIR] <game directory>
 *   --user DIR   keep the game's saves, settings and log in DIR (default: USER beside this program)
 * The game directory may be left out once one has worked: it is remembered in gamefolder.txt in USER.
 * Without one, the program's own folder or the one above it is used when it holds the game (#21).
 * The game directory holds the game with Verok's patch v1.0.6 (nfs5.exe, nfs5.dll, fedata, gamedata),
 * or is the one tools/assemble_game.py makes (nfs5_baked.exe instead of the two).
 * Exit codes: 1 no usable game directory, 3 a fatal error in the game (see the log). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>

#include "host_win.h"
#include "thrash_vjob.h"
#include "plat.h"
#include "rt.h"

extern const X86Module nfs5_module;
void thrash_register(void);

/* NFS5_STALL_DUMP=s (debug aid): from a host thread, log the recent guest functions every s seconds,
 * which shows where the game sits when its own threads are stuck in a loop */
static int stall_dump(void *arg) {
    int s = atoi((const char *)arg);
    for (;;) { SDL_Delay((uint32_t)s * 1000u); rt_log("stall dump:"); rt_dump(NULL); rt_sched_dump(); }
    return 0;
}

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
/* a host crash (a bad pointer in the translated program or in the port): where, then the guest's state */
static LONG WINAPI on_crash(EXCEPTION_POINTERS *e) {
    uint8_t *at = (uint8_t *)e->ExceptionRecord->ExceptionAddress, *base = (uint8_t *)GetModuleHandleA(NULL);
    rt_log("CRASH: exception %08lx at nfspu.exe+%llx (link address %llx), data address %llx (guest %llx)", e->ExceptionRecord->ExceptionCode,
           (unsigned long long)(at - base), (unsigned long long)(at - base) + 0x140000000ull,
           (unsigned long long)e->ExceptionRecord->ExceptionInformation[1],
           (unsigned long long)(e->ExceptionRecord->ExceptionInformation[1] - (uintptr_t)x86_mem));
    rt_dump(rt_running_cpu());
    rt_sched_dump();
    _exit(4);
    return 0;
}
#endif

static void host_error(const char *msg) {
#ifdef _WIN32
    host_message(msg);
#else
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, HOST_TITLE, msg, NULL);
#endif
}
#ifdef NFS5_GUI
static void on_fatal(const char *why) {           /* no console: say why the program ends */
    char msg[1400];
    snprintf(msg, sizeof msg, "The game had to stop:\n\n%s\n\nThe details are in %s/nfspu.log.", why, g_user_root);
    host_error(msg);
}
#endif

/* the game folder: fedata, gamedata and the program image (read as data): Verok's nfs5.exe (with
 * nfs5.dll), or nfs5_baked.exe */
static int game_dir_ok(const char *root) {
    static const char *const need[] = {"fedata", "gamedata"};
    char p[1200], q[1200];
    size_t i;
    for (i = 0; i < sizeof need / sizeof need[0]; i++) {
        snprintf(p, sizeof p, "%s/%s", root, need[i]);
        if (plat_is_dir(p) < 0) return 0;
    }
    snprintf(p, sizeof p, "%s/nfs5.exe", root);
    snprintf(q, sizeof q, "%s/nfs5_baked.exe", root);
    return plat_is_dir(p) >= 0 || plat_is_dir(q) >= 0;
}

/* the last game folder that worked, so that the program can be started with a double-click (#11) */
static void folder_file(char *out, size_t size) {
    char *base = g_user_root[0] ? NULL : SDL_GetBasePath();
    if (g_user_root[0]) snprintf(out, size, "%s/gamefolder.txt", g_user_root);
    else snprintf(out, size, "%sUSER/gamefolder.txt", base ? base : "./");
    SDL_free(base);
}
static const char *folder_recall(void) {
    static char dir[1024];
    char name[1200];
    FILE *f;
    folder_file(name, sizeof name);
    if (!(f = fopen(name, "r"))) return NULL;
    if (!fgets(dir, sizeof dir, f)) dir[0] = 0;
    fclose(f);
    dir[strcspn(dir, "\r\n")] = 0;
    return dir[0] ? dir : NULL;
}
static void folder_remember(const char *root) {
    char name[1200], full[1024];
    const char *was = folder_recall();
    FILE *f;
    if (!_fullpath(full, root, sizeof full) || (was && !strcmp(was, full))) return;
    folder_file(name, sizeof name);
    if (!(f = fopen(name, "w"))) return;
    fprintf(f, "%s\n", full);
    fclose(f);
}

/* With no folder given or remembered: the folder this program is in, or the one above it, when it
 * holds the game with Verok's patch (#21 of the NFS3 port): the release's folder unpacked into the
 * game folder starts with a double-click. */
static const char *folder_near(void) {
    static char dir[1100];
    static const char *const up[] = {"", ".."};
    char *base = SDL_GetBasePath();
    size_t i;
    if (!base) return NULL;
    for (i = 0; i < 2; i++) {
        snprintf(dir, sizeof dir, "%s%s", base, up[i]);
        if (!i && dir[0] && (dir[strlen(dir) - 1] == '/' || dir[strlen(dir) - 1] == '\\')) dir[strlen(dir) - 1] = 0;
        if (game_dir_ok(dir) && rt_guest_exe_check(dir) == 0) { SDL_free(base); return dir; }
    }
    SDL_free(base);
    return NULL;
}

int main(int argc, char **argv) {
    const char *root = NULL;
    int i;
#ifdef _WIN32
    host_theme_init();
#endif
#ifdef NFS5_GUI
    rt_fatal_hook = on_fatal;
#endif
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--trace-api")) g_log_api = 1;
        if (!strcmp(argv[i], "--trace-net")) g_log_net = 1;
        else if (!strcmp(argv[i], "--prof")) rt_prof_start();
        else if (!strcmp(argv[i], "--user") && i + 1 < argc) snprintf(g_user_root, sizeof g_user_root, "%s", argv[++i]);
        else root = argv[i];
    }
    if (!root) root = folder_recall();
    if (!root || !game_dir_ok(root)) { const char *n = folder_near(); if (n) root = n; }
    if (getenv("NFS5_TIME")) rt_prof_timers(getenv("NFS5_TIME"));
    {                                                  /* debug aids */
        if (getenv("NFS5_BENCH_FRAMES")) rt_bench_frames = (uint32_t)atoi(getenv("NFS5_BENCH_FRAMES"));   /* core.c: records after N race frames */
        if (getenv("NFS5_FIXCLOCK")) { rt_fixclock = 1; if (atoi(getenv("NFS5_FIXCLOCK")) >= 10) rt_fixclock_fps = atoi(getenv("NFS5_FIXCLOCK")); }   /* frame-locked game clock (core.c); a number: its frame rate */
        { extern int thrash_screen_shapes, gfx_tv43; thrash_screen_shapes = getenv("NFS5_SHAPES") != NULL; gfx_tv43 = getenv("NFS5_TV43") != NULL; }    /* test aid: the PS3's 16:9 / 4:3 option */
        { extern int thrash_worker_on; if (getenv("NFS5_WORKER")) thrash_worker_on = atoi(getenv("NFS5_WORKER")) != 0; }   /* driver worker (thrash.c) */
        if (getenv("NFS5_PAR_SOUND")) rt_par_sound = atoi(getenv("NFS5_PAR_SOUND")) != 0;   /* sound mixer beside the game thread (sched.c) */
        if (getenv("NFS5_VJOB") && atoi(getenv("NFS5_VJOB"))) thrash_vjob = &thrash_vjob_cpu;   /* vertex jobs, run at once (testing the PS3's SPU path) */
    }
    { extern int autopilot_carlog_on; extern uint32_t autopilot_hitch_ms; const char *e = getenv("NFS5_CARLOG"); if (e) { autopilot_carlog_on = 1; if (atoi(e) >= 100) autopilot_hitch_ms = (uint32_t)atoi(e); } }   /* autopilot.h, debug aid; a number: the long frame */
    if (getenv("NFS5_DET")) rt_det_start();        /* deterministic mode (core.c) */   /* exact timers (hex addresses) */
    if (root && game_dir_ok(root)) {                 /* the right program image */
        if (rt_guest_exe_check(root) > 0) {
            const char *msg = "The nfs5.exe and nfs5.dll in the game folder are not those of Verok's patch v1.0.6, which "
                              "this program needs: unpack the patch into the game folder again. See README.txt.";
            fprintf(stderr, "%s\n", msg);
            host_error(msg);
            return 1;
        }
    }
    if (!root || !game_dir_ok(root)) {
        const char *msg = !root
            ? "Start this program once with your game folder as its argument:\n\n  nfspu.exe \"C:\\Games\\Porsche Unleashed\"\n\n"
              "or drag the folder onto nfspu.exe. It is remembered: after that a double-click is enough. See README.txt."
            : "The game folder does not hold Need for Speed: Porsche Unleashed with Verok's patch v1.0.6 as this "
              "program needs it (fedata, gamedata and nfs5.exe were not all found). See README.txt.";
        fprintf(stderr, "%s\n", msg);
        host_error(msg);
        return 1;
    }
    if (!g_user_root[0]) {                             /* USER beside the program, with the log in it */
        char *base = SDL_GetBasePath();
        char log[1100];
        snprintf(g_user_root, sizeof g_user_root, "%sUSER", base ? base : "./");
        SDL_free(base);
        plat_mkdir(g_user_root);
        snprintf(log, sizeof log, "%s/nfspu.log", g_user_root);
        rt_log_open(log);
    }
    plat_mkdir(g_user_root);
    rt_log("nfspu v%s", NFSPU_VERSION);
    folder_remember(root);
    /* the window takes the exe's icon (resource 1, CMakeLists.txt) when the build has one */
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
    if (getenv("NFS5_STALL_DUMP")) SDL_CreateThread(stall_dump, "stall", (void *)getenv("NFS5_STALL_DUMP"));
#ifdef _WIN32
    SetUnhandledExceptionFilter(on_crash);
#endif
    thrash_register();
    rt_start(&nfs5_module, root);
    return 0;
}
