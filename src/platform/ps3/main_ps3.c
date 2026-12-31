/* PS3 entry point. Game files live in USRDIR/GAME, the log and saves in USRDIR/USER. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/process.h>
#include <sys/stat.h>
#include <sysutil/sysutil.h>
#include <unistd.h>

#include "audio.h"
#include "gfx.h"
#include "input.h"
#include "plat.h"

#include "rt.h"
#include "thrash_vjob.h"

#define APP_DIR "/dev_hdd0/game/NFSPU0001/USRDIR"

SYS_PROCESS_PARAM(1001, 0x10000)        /* the primary thread only polls the system (main) */

extern const X86Module nfs5_module;
void thrash_register(void);

/* The system's "Quit Game" (PS button menu) arrives as a sysutil event, delivered only through
 * sysUtilCheckCallback. The game's threads block in guest waits for long stretches (the main
 * thread too), so the primary thread stays a host loop that polls it, as in the NFSSE port, and
 * the game runs on a host thread of its own. */
static volatile int exit_requested;
void input_osk_event(u64 status);       /* input_ps3.c */
void wheel_stop(void);                  /* wheel_ps3.c */

static void on_sysutil(u64 status, u64 param, void *user) {
    (void)param; (void)user;
    if (status == SYSUTIL_EXIT_GAME) exit_requested = 1;
    else if (status == SYSUTIL_MENU_OPEN) rt_log("system menu open");
    else if (status == SYSUTIL_MENU_CLOSE) rt_log("system menu closed");
    else if (status >= SYSUTIL_OSK_LOADED && status <= SYSUTIL_OSK_INPUT_CANCELED) input_osk_event(status);
}

void gfx_park(void);                    /* gfx_ps3.c */

/* The game's own exit (Quit to System): the main loop below shuts down as for the system's Quit
 * Game; this thread leaves the RSX idle and parks. Calling exit here skipped all that. */
static void game_exit(int code) {
    (void)code;
    exit_requested = 1;
    gfx_park();
}

static void game_thread(void *arg) {
    (void)arg;
    rt_exit_hook = game_exit;
    thrash_register();
    rt_start(&nfs5_module, APP_DIR "/GAME");
    exit(0);
}

int main(void) {
    mkdir(APP_DIR "/USER", 0777);
    rt_log_open(APP_DIR "/USER/nfspu.log");
    rt_log("nfspu v%s (PS3)", NFSPU_VERSION);
    {   /* API tracing only when asked for: USER/trace exists */
        struct stat st;
        g_log_api = stat(APP_DIR "/USER/trace", &st) == 0;
        g_log_net = stat(APP_DIR "/USER/nettrace", &st) == 0;
        if (stat(APP_DIR "/USER/prof", &st) == 0) { sysLv2FsUnlink(APP_DIR "/USER/prof"); rt_prof_start(); }
        { extern int rt_pcs_on; if (stat(APP_DIR "/USER/pcs", &st) == 0) { sysLv2FsUnlink(APP_DIR "/USER/pcs"); rt_pcs_on = 1; }
          if (stat(APP_DIR "/USER/pcsmenu", &st) == 0) { sysLv2FsUnlink(APP_DIR "/USER/pcsmenu"); rt_pcs_on = 2; } }
        if (stat(APP_DIR "/USER/smt_burn", &st) == 0) { extern int gfx_smt_burn; sysLv2FsUnlink(APP_DIR "/USER/smt_burn"); gfx_smt_burn = 1; }   /* gfx_ps3.c */
        if (stat(APP_DIR "/USER/carlog", &st) == 0) {   /* autopilot.h, one-shot; a number in the file: the long frame's ms */
            extern int autopilot_carlog_on; extern uint32_t autopilot_hitch_ms;
            FILE *f = fopen(APP_DIR "/USER/carlog", "r");
            unsigned ms = 0;
            if (f) { if (fscanf(f, "%u", &ms) == 1 && ms >= 100u && ms <= 10000u) autopilot_hitch_ms = ms; fclose(f); }
            sysLv2FsUnlink(APP_DIR "/USER/carlog"); autopilot_carlog_on = 1;
        }
        if (stat(APP_DIR "/USER/fixclock", &st) == 0) {   /* frame-locked game clock (core.c), one-shot; a number in the file: its frame rate */
            FILE *f = fopen(APP_DIR "/USER/fixclock", "r");
            int fps = 0;
            if (f) { if (fscanf(f, "%d", &fps) == 1 && fps >= 10) rt_fixclock_fps = fps; fclose(f); }
            sysLv2FsUnlink(APP_DIR "/USER/fixclock"); rt_fixclock = 1;
        }
        if (stat(APP_DIR "/USER/det", &st) == 0) {   /* deterministic mode (core.c), one-shot: every run the same frames;
                                                      * the file may give how often guest memory is hashed (frames) */
            FILE *f = fopen(APP_DIR "/USER/det", "r");
            int every = 0;
            if (f) {
                char w[8] = "";
                extern int rt_det_by_frame;
                if (fscanf(f, "%d %7s", &every, w) < 1) every = 0;
                rt_det_by_frame = !strcmp(w, "frames");
                fclose(f);
            }
            sysLv2FsUnlink(APP_DIR "/USER/det");
            rt_det_hash_every = every > 0 ? (uint32_t)every : 60u;
            rt_det_start();
        }
        {   /* USER/worker: the driver worker thread (thrash.c), one-shot */
            extern int thrash_worker_on;
            if (stat(APP_DIR "/USER/worker", &st) == 0) { sysLv2FsUnlink(APP_DIR "/USER/worker"); thrash_worker_on = 1; }
            {   /* USER/mixgap: log each pause of the sound mixing of at least that many ms (150 if empty; one-shot) */
                extern int dsound_gaplog;
                FILE *f = fopen(APP_DIR "/USER/mixgap", "r");
                if (f) { char b[16] = ""; size_t n = fread(b, 1, sizeof b - 1, f); b[n] = 0; fclose(f); sysLv2FsUnlink(APP_DIR "/USER/mixgap"); dsound_gaplog = atoi(b) > 0 ? atoi(b) : 150; }
            }
            {   /* USER/drawlog: log texture uploads from that many seconds on (one-shot) */
                extern int thrash_drawlog_s;
                FILE *f = fopen(APP_DIR "/USER/drawlog", "r");
                if (f) { char b[16] = ""; size_t n = fread(b, 1, sizeof b - 1, f); b[n] = 0; fclose(f); sysLv2FsUnlink(APP_DIR "/USER/drawlog"); thrash_drawlog_s = atoi(b); }
            }
        }
        { extern int rt_no_mix; if (stat(APP_DIR "/USER/nomix", &st) == 0) { sysLv2FsUnlink(APP_DIR "/USER/nomix"); rt_no_mix = 1; } }   /* one-shot: native.c */
        { extern int gfx_gpu_hold; if (stat(APP_DIR "/USER/gpuhold", &st) == 0) { sysLv2FsUnlink(APP_DIR "/USER/gpuhold"); gfx_gpu_hold = 1; } }   /* one-shot: gfx_ps3.c */
        {   /* USER/vjob: the driver's vertex jobs on the SPUs (spu_vjob.c), one-shot while measured */
            extern int ps3_vjob_start(void);
            if (stat(APP_DIR "/USER/vjob", &st) == 0) { sysLv2FsUnlink(APP_DIR "/USER/vjob"); ps3_vjob_start(); }
        }
        {   /* USER/time: exact timers for the functions listed in it (one-shot, like USER/prof) */
            FILE *f = fopen(APP_DIR "/USER/time", "r");
            if (f) { char b[256] = ""; size_t n = fread(b, 1, sizeof b - 1, f); b[n] = 0; fclose(f); sysLv2FsUnlink(APP_DIR "/USER/time"); rt_prof_timers(b); }
        }
        {   /* USER/ab: native addresses for the A/B test (core.c), one-shot */
            FILE *f = fopen(APP_DIR "/USER/ab", "r");
            if (f) {
                extern uint32_t rt_nat_ab[16];
                char b[256] = "", *e = b;
                size_t n = fread(b, 1, sizeof b - 1, f);
                int i = 0;
                b[n] = 0; fclose(f); sysLv2FsUnlink(APP_DIR "/USER/ab");
                while (*e && i < 16) { char *end; uint32_t v = (uint32_t)strtoul(e, &end, 16); if (end == e) break; if (v) rt_nat_ab[i++] = v; e = *end ? end + 1 : end; }
            }
        }
    }
    {
        extern uint32_t rt_nat_ab[16];
        extern int thrash_worker_on, gfx_smt_burn, thrash_screen_shapes;
        thrash_screen_shapes = !x86_det;    /* the screen size menu: 16:9 or 4:3 (thrash.c, #8) */
        {   /* USER/benchframes: kept until removed */
        FILE *bf = fopen(APP_DIR "/USER/benchframes", "r");
        if (bf) { unsigned v = 0; if (fscanf(bf, "%u", &v) == 1 && v <= 16384u) rt_bench_frames = v; fclose(bf); }
    }
    rt_log("switches: fixclock %d, det %d, prof %d, timers %d, worker %d, SPU vertex jobs %d, native A/B %d, smt_burn %d, API trace %d",
               rt_fixclock, x86_det, rt_prof_on(), rt_prof_timers_on(), thrash_worker_on, thrash_vjob != NULL, rt_nat_ab[0] != 0, gfx_smt_burn, g_log_api);
    }
    g_arena_size = 112u * 1024u * 1024u;
    snprintf(g_user_root, sizeof g_user_root, "%s", APP_DIR "/USER");   /* saves survive a reinstall */
    rt_par_sound = rt_cfg_int("parsound", 1) != 0;      /* the sound mixer beside the game thread (native.c, sched.c) */
    rt_log("sound mixed beside the game: %s", rt_par_sound ? "on" : "off");
    { int us = rt_cfg_int("slice_us", 4000); if (us >= 500 && us <= 10000) rt_slice_us = (uint32_t)us; }     /* a guest thread's turn (sched.c); 4 ms measured 0.4 fps faster than 1 ms */
    rt_log("a thread's turn: %u us", (unsigned)rt_slice_us);
    sysUtilRegisterCallback(0, on_sysutil, NULL);
#ifndef X86_PROF_BUILD
    { void plat_pacer_start(void); plat_pacer_start(); }
#endif
    if (plat_thread_start(game_thread, NULL, 0x200000)) {   /* lifted calls nest on the host stack */
        rt_log("cannot start the game thread");
        return 1;
    }
    {   /* watchdog: no frame for 8 s once the display is up, the guest threads' state to the log, once
         * (a hang the system's quit may not end cleanly leaves its cause in the log) */
        extern volatile uint32_t gfx_frames_presented;          /* gfx_ps3.c */
        uint32_t last = 0, since = plat_ticks_ms();
        int dumped = 0;
        while (!exit_requested) {
            sysUtilCheckCallback();
            usleep(20 * 1000);
            if (gfx_frames_presented != last) { last = gfx_frames_presented; since = plat_ticks_ms(); dumped = 0; }
            else if (!dumped && plat_ticks_ms() - since > 8000u && plat_ticks_ms() > 20000u) {
                dumped = 1;
                rt_log("watchdog: no frame for 8 s (%u presented); the game's threads:", (unsigned)last);
                rt_sched_dump();
                rt_dump(NULL);
                { void gfx_ps3_waiting(void); gfx_ps3_waiting(); }
            }
        }
    }
    /* The game keeps nothing that needs saving here; stop the motors and leave. */
    rt_log("leaving; where the game's threads are:");
    rt_sched_dump();                    /* where the guest threads wait, for a hang the quit ended */
    rt_dump(NULL);
    x86_det = 0;                        /* deterministic mode: the waits below time out on the real clock */
    input_rumble(0, 0);
    wheel_stop();                       /* no force, the wheel's own centring back */
    audio_close();
    if (!gfx_stop(1500)) rt_log("no frame within 1.5 s; leaving with the RSX possibly busy");
    exit(0);
}
