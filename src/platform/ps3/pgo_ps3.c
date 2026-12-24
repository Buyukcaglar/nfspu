/* The profile of a profile-guided build (tools/ps3/build_ps3.py --hot-gcc --pgo gen): compiled only there, with the
 * newer ppu-gcc (from the NFS4 port), as the files it instruments. rt_frame_dump (core.c, USER/benchframes) calls ps3_pgo_dump, which
 * writes each instrumented object's counters to USER/pgo/<object name>.gcda, as GCC's freestanding way does
 * (the process never exits normally). tools/ps3/pgo.py runs the race and fetches them. */
#include <stdio.h>
#include <stdlib.h>
#define DIR "/dev_hdd0/game/NFSPU0001/USRDIR/USER/pgo"
struct gcov_info;
void __gcov_info_to_gcda(const struct gcov_info *, void (*)(const char *, void *), void (*)(const void *, unsigned, void *),
                         void *(*)(unsigned, void *), void *);
extern const struct gcov_info *const __start_gcov_info[], *const __stop_gcov_info[];
void rt_log(const char *fmt, ...);
int mkdir(const char *path, unsigned mode);
static FILE *f;
static void name(const char *n, void *arg) {
    const char *b = n, *p;
    char path[256];
    (void)arg;
    for (p = n; *p; p++) if (*p == '/' || *p == '#') b = p + 1;
    snprintf(path, sizeof path, DIR "/%s", b);
    f = fopen(path, "wb");
    if (!f) rt_log("pgo: cannot write %s", path);
}
static void put(const void *d, unsigned n, void *arg) { (void)arg; if (f) fwrite(d, 1, n, f); }
static void *mem(unsigned n, void *arg) { (void)arg; return malloc(n); }
void ps3_pgo_dump(void) {
    const struct gcov_info *const *p;
    unsigned n = 0;
    mkdir(DIR, 0777);
    for (p = __start_gcov_info; p < __stop_gcov_info; p++) {
        __gcov_info_to_gcda(*p, name, put, mem, NULL);
        if (f) { fclose(f); f = NULL; n++; }
    }
    rt_log("pgo: %u profiles written", n);
}
